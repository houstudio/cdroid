#!/usr/bin/env python3
# ---------------------------------------------------------------------------
# pakbuilder.py — resource compiler behind CreatePAK: binary AXML (aapt2) +
# resources.arsc + verbatim binaries per .pak zip; R.h via aapt2_gen_rh.py
# (real arsc ids; idgen retired). lxml+Pillow are HARD deps (9-patch needs PIL,
# no correct fallback). Text-XML mode RETIRED: aapt2 + framework jar required
# (no arsc => no ids at runtime).
#
# aapt2 intermediates live in <pak_dir>/<ns>_pakbuild/ (wiped each rebuild,
# kept after for inspection). CLI mirrors CreatePAK args; extra cmake args are
# ignored. --overlay (repeatable, later wins): AOSP static device-overlay
# semantics — see _apply_overlays.
import re
import os
import sys
import io
import json
import shutil
import struct
import zlib
import zipfile
import difflib
import subprocess
import time
import xml.etree.ElementTree as ET
try:
    import fcntl            # advisory scratch-dir lock (POSIX; see _ScratchLock)
except ImportError:         # pragma: no cover - non-POSIX host keeps old behaviour
    fcntl = None

try:
    from lxml import etree
except ImportError as e:
    sys.stderr.write("pakbuilder requires lxml: %s\n" % e)
    sys.exit(1)

# ----------------------------------------------------------------------------
# Binary asset extensions stored verbatim (PNGs are already compressed -> ZIP_STORED).
# Audio feeds the ringtone stack (raw/*.ogg open through Resources::openRawResource);
# without the extension the file is dropped from the pak while the arsc still
# names it — openRawResource returns null at runtime.
BIN_EXTS = (".png", ".jpg", ".jpeg", ".gif", ".apng", ".webp", ".ttf", ".otf", ".ttc", ".dat", ".hyb",
            ".ogg", ".oga", ".mp3", ".wav", ".flac", ".m4a", ".opus")

# ----------------------------------------------------------------------------
# Shared constants & small helpers (single home for things that used to be
# re-derived at every call site).
# ----------------------------------------------------------------------------
SCRIPTS_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_DIR = os.path.dirname(SCRIPTS_DIR)
_GEN_RH = os.path.join(SCRIPTS_DIR, "aapt2_gen_rh.py")

# uses-sdk floor for every manifest aapt2 links (synthesized or injected).
# Without it aapt2 assumes minSdk=1 and synthesizes -v1/-v17 copies of layouts
# using newer attrs; the runtime best-match then selects a variant that never
# made it into the pak -> every layout inflates empty (a black window).
_USES_SDK = '<uses-sdk android:minSdkVersion="28" android:targetSdkVersion="36"/>'

# The one usage line (main form); slot 5 is android.jar for the framework -x
# build and framework.apk for app builds (historical overload, kept).
_USAGE = ("pakbuilder.py <namespace> <resdir> <pakpath> <rhpath> <aapt2>"
          " <android.jar|framework.apk> [sdk_res] [filter.json]"
          " [--widgetex-apk <apk>] [--framework-apk-out <apk>]"
          " [--filter <json>] [--overlay <dir>]...")

class _ScratchLock(object):
    """Advisory exclusive lock serializing pakbuilder runs that share one
    scratch dir.

    The generators emit a pak rule once now, but a duplicate rule (old
    Makefile trees), a re-run during a CMake restart or two builds of the same
    out tree can still overlap. The old failure mode was the second instance
    rmtree-ing the first's <ns>_pakbuild/ staging copy mid-copy and dying with
    [Errno 17] File exists. The lock file sits beside the scratch dir (the dir
    itself is wiped on entry) and is held until the process exits; hosts
    without fcntl keep the previous behaviour."""

    def __init__(self, workdir):
        self._path = workdir.rstrip(os.sep) + ".lock"
        self._fh = None

    def acquire(self):
        if fcntl is None:
            return
        parent = os.path.dirname(self._path)
        if parent:
            os.makedirs(parent, exist_ok=True)
        self._fh = open(self._path, "a+")
        fcntl.flock(self._fh.fileno(), fcntl.LOCK_EX)

    def release(self):
        if self._fh is None:
            return
        try:
            fcntl.flock(self._fh.fileno(), fcntl.LOCK_UN)
        finally:
            self._fh.close()
            self._fh = None


def _retry(fn, what, attempts=3):
    """Run fn(), retrying the transient failures a concurrently touched build
    tree produces: aapt2 "resource not found" after the staging res/ was torn
    out from under the link, Errno 17 from a half-removed scratch dir. The
    callee re-creates its scratch on entry, so a retry re-stages from source
    and normally wins. The first fresh build must not die on a race that a
    second attempt would clear."""
    for attempt in range(1, attempts + 1):
        try:
            return fn()
        except (Aapt2Error, OSError, shutil.Error) as exc:
            if attempt == attempts:
                raise
            sys.stderr.write("pakbuilder: %s attempt %d/%d failed (%s); "
                             "re-staging and retrying\n"
                             % (what, attempt, attempts, exc))
            time.sleep(0.5 * attempt)


def _synth_manifest_text(package, trailing_nl=False, versioned=False):
    """Byte-exact synthesized <manifest>: aapt2 bakes the source manifest's
    whitespace into the compiled entry, so the per-site layout variants
    (versioned=widgetex, trailing_nl=plugin) must not be unified."""
    if versioned:
        return ('<?xml version="1.0" encoding="utf-8"?>\n'
                '<manifest xmlns:android="http://schemas.android.com/apk/res/android"\n'
                '    package="%s" android:versionCode="1" android:versionName="1.0">\n'
                '    %s\n'
                '</manifest>\n' % (package, _USES_SDK))
    return ('<?xml version="1.0" encoding="utf-8"?>\n'
            '<manifest xmlns:android="http://schemas.android.com/apk/res/android"'
            ' package="%s">%s</manifest>%s'
            % (package, _USES_SDK, "\n" if trailing_nl else ""))

class Aapt2Error(SystemExit):
    """aapt2 failure: stage + no-fallback reason + aapt2's own diagnostics
    (+hint). Subclasses SystemExit: exit-code contract unchanged."""
    def __init__(self, stage, rationale, proc):
        err = (proc.stderr or b"").decode("utf-8", "replace").strip()
        out = (proc.stdout or b"").decode("utf-8", "replace").strip()
        hints = "\n".join("HINT: " + h for rx, h in _AAPT2_HINTS
                          if rx.search(err or out or ""))
        SystemExit.__init__(self,
                            "pakbuilder: aapt2 %s failed (rc=%d) — %s\n%s\n%s%s"
                            % (stage, proc.returncode, rationale, err, out,
                               ("\n" + hints) if hints else ""))

def _run_aapt2(aapt2, args, stage, rationale):
    """Run aapt2; fail loud with diagnostics (rationale = no-fallback reason)."""
    proc = subprocess.run([aapt2] + list(args), capture_output=True)
    if proc.returncode != 0:
        raise Aapt2Error(stage, rationale, proc)
    return proc


# --- 9-patch: aapt2 output ships VERBATIM -------------------------------------
# The whole 9-patch post-processing family is retired: normalize/splice/
# lift helpers and the Pillow compile fallback. aapt2's compiled .9.png
# (border stripped, npTc/npLb/npOl sibling chunks) is the single producer;
# the bin walk embeds the apk's bytes unchanged under the aapt-style
# <name>.png arc name. Retired-with-prejudice notes:
#  * _nptc_normalize_be swapped the three offset words (xDivs/yDivs/colors)
#    of the npTc blob to big-endian — cosmetic only: the runtime's
#    deserialize() never reads the file's offset words (fill9patchOffsets
#    recomputes them). This tree's aapt2 emits those words host-LE while
#    the rest of the struct is big-endian (audited over the 2220-source
#    tree; divs/padding 100% identical) — harmless under the current
#    reader, but if deserialize is ever reworked to AOSP's dtohl-trusting
#    form the swap must move to the read side.
#  * _png_splice_cdnP packed the three chunks into the CDROID-only "cdNp"
#    envelope; the runtime now consumes the native sibling chunks directly
#    (PNGDecoder captures npTc/npLb/npOl; NinePatch::Create takes the trio).
#  * ninepatch.py (the Pillow port) is out of the pipeline entirely; the
#    audit script keeps its own vendored copy for A/B evidence.
def _nine_entries_from_apk(apk_files):
    """{res/<q>[-v4]/name.9.png: bytes} -> {<q>/name.9.png: verbatim bytes}.
    Entries missing from the link output are simply absent — surfaced as a
    build error by the caller (verbatim is the only producer now)."""
    entries = {}
    for name, data in apk_files.items():
        if not (name.startswith("res/") and name.endswith(".9.png")):
            continue
        rel = name[4:]
        head, sep, tail = rel.partition("/")
        if sep and "-v" in head:
            rel = head.split("-v")[0] + "/" + tail
        entries[rel] = data
    return entries


def _gen_rh(apk, aapt2, namespace, out, extra_args=(), what="R.h"):
    """One aapt2_gen_rh.py run; logs rc like the former inline blocks."""
    cmd = [sys.executable, _GEN_RH, apk, "--aapt2", aapt2,
           "--namespace", namespace, "-o", out] + list(extra_args)
    r = subprocess.run(cmd, capture_output=True, text=True)
    sys.stderr.write("aapt2_gen_rh %s: rc=%d %s\n"
                     % (what, r.returncode, (r.stderr or r.stdout)[:200]))
    return r

def _atomic_replace(tmp, final):
    """rename(2) publish. NOT optional: running apps hold paks MAP_SHARED;
    ZipFile(path,'w') truncates in place -> SIGBUS/garbage for readers inside
    the rewrite window. rename swaps the inode atomically."""
    os.replace(tmp, final)

def _atomic_copy(src, final):
    """Atomic copy (tmp + rename) — same MAP_SHARED rationale."""
    tmp = final + ".tmp"
    shutil.copyfile(src, tmp)
    os.replace(tmp, final)

# ---------------------------------------------------------------------------
# Diagnostics: skip manifest + aapt2 hints. Every drop/skip/rename/warn
# becomes a SkipLog event rendered at build end — a packer that silently
# swallows user files is the worst failure mode here.
# ---------------------------------------------------------------------------
class SkipLog(object):
    """Deduped (category, action, rel, detail) events + aggregate counters;
    rendered sorted at build end. Counters absorb framework-scale skips so
    the manifest stays about USER files."""

    def __init__(self):
        self.events = []            # (category, action, rel, detail)
        self._seen = set()
        self.counters = []          # (category, count, detail)

    def record(self, category, action, rel, detail):
        key = (category, action, rel)
        if key in self._seen:
            return
        self._seen.add(key)
        self.events.append((category, action, rel, detail))

    def count(self, category, number, detail):
        entry = (category, number, detail)
        if entry not in self.counters:
            self.counters.append(entry)

    def render(self, header, stream=None):
        stream = stream or sys.stderr
        if not self.events and not self.counters:
            return
        stream.write("==== pakbuilder skip manifest: %d event(s), %d aggregate(s)"
                     " ====\n  %s\n" % (len(self.events), len(self.counters), header))
        for category, action, rel, detail in sorted(self.events):
            stream.write("  [%s] %-5s %-42s %s\n" % (category, action, rel, detail))
        for category, number, detail in sorted(self.counters):
            stream.write("  [%s] %d x %s\n" % (category, number, detail))

# aapt2 failure signatures -> hint appended to Aapt2Error (each bit this
# codebase at least once).
_AAPT2_HINTS = (
    (re.compile(r"attribute (\S+) \(aka \S+:auto:\S+\) not found"),
     "the attribute is bound to .../apk/res-auto with a name this repo never"
     " declares. Check the xmlns URI spelling (res-auto, WITH hyphen) and that"
     " the app does not re-declare widgetEx attr names in its own attrs.xml"
     " (app-package-wins silently skips the res-auto rewrite)."),
    (re.compile(r"attribute (\S+) not found"),
     "undeclared attribute: declare it in the app's values/attrs.xml, or use"
     " the cdroid.widgetex namespace (NOT res-auto) for widgetEx attrs."),
    (re.compile(r"invalid file path '.*[/](strings|src|apps)/"),
     "aapt2 only compiles files under recognized res/ type dirs; this legacy"
     " dir is skipped and its runtime consumer is retired — move the files to"
     " values*/ (strings) or res/raw/ (verbatim payload)."),
    (re.compile(r"invalid config '(\d+)'"),
     "numeric dpi belongs in the filter json as a bare number (->"
     " --preferred-density); aapt2 -c rejects it as a config name."),
    (re.compile(r"can't assign ID|package already has ID"),
     "package-id collision: an app pak was built in SDK -x mode or two shared"
     " libs claim the same id (framework 0x01 / widgetex 0x02 / plugins 0x03+)."),
    (re.compile(r"resource (\S+) not found"),
     "dangling @ref: the referenced resource is filtered out or missing from"
     " this tree."),
)

# Build inputs stashed in the walked res tree (in-tree android.jar): dropped
# silently — a bin_exts suggestion here would pack a multi-MB jar into the pak.
_BUILD_INPUT_EXEMPT = frozenset(("android.jar",))

def _is_nonascii(name):
    return any(ord(c) > 0x7f for c in name)

def _legacy_strings_convention(rel, path):
    """Pre-AOSP multi-language conventions whose runtime consumer was removed
    (7dce6148c), three variants: strings/ dir, values/strings-* with root
    <resources lang=...> (yale) or android=... (yilang). Returns the warning
    text or None; one 400-byte sniff per name-matched candidate."""
    parts = rel.split("/")
    candidate = ((parts[0] == "strings" and rel.endswith(".xml"))
                 or (parts[0].split("-")[0] == "values"
                     and parts[-1].startswith("strings-")
                     and rel.endswith(".xml")))
    if not candidate:
        return None
    try:
        with open(path, "rb") as fh:
            head = fh.read(400).decode("utf-8", "replace")
    except OSError:
        return None
    if "<resources" in head and ("lang=" in head or 'android="' in head):
        return ("legacy multi-language strings convention (<resources lang=...>"
                " / android=...) — aapt2 does not compile it and the runtime"
                " text consumer is retired (7dce6148c); migrate to"
                " res/values-<locale>/strings.xml")
    return None

_AAPT2_VERSION_CACHE = {}

def _aapt2_version(aapt2):
    """One `aapt2 version` probe per process (for the manifest header)."""
    if aapt2 not in _AAPT2_VERSION_CACHE:
        try:
            r = subprocess.run([aapt2, "version"], capture_output=True)
            _AAPT2_VERSION_CACHE[aapt2] = \
                r.stdout.decode("utf-8", "replace").strip().splitlines()[-1] \
                if r.returncode == 0 and r.stdout else None
        except OSError:
            _AAPT2_VERSION_CACHE[aapt2] = None
    return _AAPT2_VERSION_CACHE[aapt2]

# Stem stripping: _RES_EXTS (6) vs _BIN_RES_EXTS (4) are load-bearing
# DIFFERENT — merging them changes the walk's dead-weight skip (.xml/.9.webp).
_RES_EXTS = (".9.png", ".9.webp", ".xml", ".png", ".webp", ".jpg")
_BIN_RES_EXTS = (".9.png", ".png", ".webp", ".jpg")

def _res_stem(fname, exts):
    """fname minus its first matching extension from `exts`."""
    for ext in exts:
        if fname.endswith(ext):
            return fname[:-len(ext)]
    return fname

def _widgetex_res_trees():
    """(label, res_tree) of widgetEx components + legacy widgetEx/res +
    navigation/res (attrs share the 0x02 lib). Single collector: the merge
    and the res-auto rewrite must walk the SAME tree set."""
    trees = []
    wroot = os.path.join(REPO_DIR, "src", "gui", "widgetEx")
    if os.path.isdir(wroot):
        for name in sorted(os.listdir(wroot)):
            comp_res = os.path.join(wroot, name, "res")
            if name != "res" and os.path.isdir(comp_res):
                trees.append((name, comp_res))
        legacy = os.path.join(wroot, "res")
        if os.path.isdir(legacy):
            trees.append(("widgetex", legacy))
    navres = os.path.join(REPO_DIR, "src", "gui", "navigation", "res")
    if os.path.isdir(navres):
        trees.append(("navigation", navres))
    return trees


class PakBuilder:
    """One-shot resource compiler: builds the .pak zip (binary AXML via aapt2 +
    resources.arsc + verbatim binaries). R.h comes from aapt2_gen_rh (arsc dump),
    not idgen (retired). When aapt2_path + android_jar are provided, layout/drawable
    XML is compiled to binary AXML via aapt2."""

    def __init__(self, namespace, res_dir, pak_path, rh_path,
                 aapt2_path=None, android_jar=None, sdk_res=None, sdk_filter=None,
                 widgetex_apk=None, framework_apk_out=None, overlay_dirs=None,
                 extra_bin_exts=None, shared_res_mode="link",
                 emit_shared_apk=False, auto_locales=False,
                 auto_locales_from=None):
        # --auto-locales: the locales keep-list is DERIVED from values-<locale>
        # dirs (the tree is the statement of which languages it ships) instead
        # of the filter json's "locales". Densities/orientations still follow
        # the json when one is passed. Used for apps with no private
        # res_filter.json so the app's own pak never loses translations it
        # ships, and the private framework cdroid.pak trims to exactly the
        # app's language set.
        # --auto-locales-from <dir>: derive that keep-list from ANOTHER tree
        # than the one being packed. The private framework pak is packed from
        # the full SDK res tree — deriving from it would "keep" all ~149
        # framework locales and trim nothing; the requesting APP's res dir is
        # the set that should trim it. Bare --auto-locales (dir=None) keeps
        # the own-tree behavior for an app packing its own pak.
        self.auto_locales = auto_locales
        self.auto_locales_from = auto_locales_from
        self.namespace = namespace
        self.res_dir = res_dir
        self.pak_path = pak_path
        self.rh_path = rh_path
        self.aapt2_path = aapt2_path
        self.android_jar = android_jar
        if not (aapt2_path and android_jar):
            # Text-XML mode RETIRED: CreatePAK always injects aapt2 in-tree,
            # and the runtime text consumers are gone (7dce6148c).
            raise SystemExit(
                "pakbuilder: aapt2 + framework jar are required (text-XML mode"
                " is retired — a pak without an arsc resolves no ids at runtime)"
                "\nUsage: " + _USAGE)
        self.use_sdk = bool(sdk_res and aapt2_path)
        self.sdk_res = sdk_res if self.use_sdk else None
        self.sdk_filter = sdk_filter  # path to JSON with densities/locales whitelist
        self.emit_shared_apk = emit_shared_apk  # keep apk beside the pak (shared build only)
        # widgetex.apk (fixed-id 0x02 shared lib). When present, app aapt2 link -I's
        # it so widgetEx attrs resolve to 0x02 (matching the runtime styleable)
        # instead of being re-declared at 0x7f in the app's own arsc.
        self.widgetex_apk = widgetex_apk
        # When set (cdroid SDK-mode build), the built framework.apk is ALSO copied
        # here so app paks can aapt2 link -I CDROID's own framework — the public
        # attr table incl. the 0x010d CDROID extensions (pattern/frameDuration/
        # wheelItemCount/...) that a stock android.jar doesn't expose.
        self.framework_apk_out = framework_apk_out
        # Build-time res overlay dirs (AOSP static device-overlay semantics),
        # applied in order onto the staged res copy — a later dir wins. See
        # _apply_overlays for the merge rules.
        self.overlay_dirs = list(overlay_dirs) if overlay_dirs else []
        # Late-bound during build(); declared here so readers never need getattr.
        self._sdk_staged_res = None    # set by _compile_sdk_res: walk target in SDK mode
        self._app_manifest_bin = None  # set by _compile_aapt2: compiled manifest entry
        self._filter_cache = None      # parsed (densities, locales, orientations) triple
        self._bin_exts_cache = None    # BIN_EXTS + json bin_exts + --bin-exts
        self.skip = SkipLog()          # drop/skip/rename/warn events (rendered in build)
        self._json_bin_exts = ()       # "bin_exts" from the filter json (parsed once)
        for e in (extra_bin_exts or []):
            if not e.startswith("."):
                raise SystemExit("pakbuilder: --bin-exts entries must look like"
                                 " '.riv', got %r" % e)
        self._extra_bin_exts = tuple(extra_bin_exts or [])
        # R2: how shared resource libraries (widgetEx 0x02 today) reach the
        # app pak — see the mode comment in _compile_aapt2.
        if shared_res_mode not in ("link", "merge"):
            raise SystemExit("pakbuilder: --shared-res-mode must be 'link' or"
                             " 'merge', got %r" % shared_res_mode)
        self.shared_res_mode = shared_res_mode

    def _workdir(self):
        """Deterministic aapt2 work dir next to the pak (in the out tree):
        <pak_dir>/<namespace>_pakbuild/ — e.g. outXXX/apps/aaa/aaa_pakbuild/.
        Replaces tempfile.mkdtemp in /tmp: random names there are unattributable
        to a subproject and the dirs are deleted even on failure, so nothing is
        left to inspect. Wiped fresh at each real rebuild (the up-to-date skip
        happens before this), kept after the build for inspection (res copy,
        compiled.zip, out.apk/framework.apk, synthesized manifest)."""
        d = os.path.join(os.path.dirname(os.path.abspath(self.pak_path)),
                         "%s_pakbuild" % self.namespace)
        # Serialize on the scratch dir BEFORE wiping it: an overlapping run
        # (duplicate rule / re-run during a CMake restart / two builds of one
        # out tree) would otherwise rmtree the staging copy under the first
        # instance - the [Errno 17] File exists family. Held for the process
        # lifetime: one builder instance builds one pak. A retry re-enters
        # here, so drop the previous hold first (flock on a second fd would
        # block against ourselves).
        if getattr(self, "_scratch_lock", None) is not None:
            self._scratch_lock.release()
            self._scratch_lock = None
        self._scratch_lock = _ScratchLock(d)
        self._scratch_lock.acquire()
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d, exist_ok=True)
        return d

    # ----- Build-time res overlay (AOSP static device-overlay semantics) -----
    # values*/ -> ENTRY-level merge per (type,name) within the same qualifier
    # dir (values/ and values-zh/ never mix); everything else whole-file by
    # relative path; later dirs win. ID-space tags (attr/public/symbols/...) are
    # rejected — overlay only changes values so pinned ids never move.
    _OVERLAY_FORBIDDEN_TAGS = frozenset((
        "attr", "declare-styleable", "public", "public-final",
        "public-staging", "symbols", "overlayable", "eat-comment"))

    @staticmethod
    def _value_entry_key(el):
        """(type, name) key for a values entry. Type comes from the tag, or
        from the type= attribute for <item> (e.g. <item type="dimen"
        format="float">). None for entries without a name (malformed)."""
        name = el.get("name")
        rtype = el.get("type") if el.tag == "item" else el.tag
        if name is None or rtype is None:
            return None
        return (rtype, name)

    def _apply_overlays(self, staged_res):
        """Apply self.overlay_dirs onto the staged res copy, in order (a later
        dir wins). Runs after the base scrubs, before aapt2 compile. aapt2
        rejects duplicate type+name within one compile unit, so a shadowed base
        entry is REMOVED, not coexisted."""
        if not self.overlay_dirs:
            return
        for odir in self.overlay_dirs:
            if not os.path.isdir(odir):
                raise SystemExit("pakbuilder: overlay dir not found: %s" % odir)
            plain_files, value_files = [], []
            for root, _dirs, files in os.walk(odir):
                for f in files:
                    p = os.path.join(root, f)
                    rel = os.path.relpath(p, odir).replace(os.sep, "/")
                    top = rel.split("/", 1)[0]
                    if top == "values" or top.startswith("values-"):
                        value_files.append((rel, p))
                    else:
                        plain_files.append((rel, p))
            # 1) whole-file shadow outside values dirs
            for rel, p in plain_files:
                dst = os.path.join(staged_res, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copyfile(p, dst)
            # 2) entry-level values merge, one qualifier dir at a time
            parser = etree.XMLParser(remove_comments=True)
            by_qual = {}
            for rel, p in value_files:
                by_qual.setdefault(rel.split("/", 1)[0], []).append((rel, p))
            overridden = added = 0
            for qual, ofiles in sorted(by_qual.items()):
                # Parse overlay files; validate entries; reject intra-dir dups.
                ofile_entries = {}  # file rel -> [kept elements]
                okeys = {}          # (type, name) -> file rel (for error text)
                for rel, p in ofiles:
                    root = etree.parse(p, parser).getroot()
                    if root.tag != "resources":
                        raise SystemExit("pakbuilder: overlay %s: root is <%s>, expected <resources>"
                                         % (p, root.tag))
                    kept = []
                    for el in root:
                        if not isinstance(el.tag, str):
                            continue  # comment / processing instruction
                        if el.tag in self._OVERLAY_FORBIDDEN_TAGS:
                            sys.stderr.write("overlay: ignoring forbidden entry <%s name=%r> in %s "
                                             "(ID space is pinned; overlay may only change values)\n"
                                             % (el.tag, el.get("name"), rel))
                            continue
                        key = self._value_entry_key(el)
                        if key is None:
                            raise SystemExit("pakbuilder: overlay entry without name/type in %s: <%s>"
                                             % (rel, el.tag))
                        if key in okeys:
                            raise SystemExit("pakbuilder: overlay defines %s/%s twice (%s and %s)"
                                             % (key[0], key[1], okeys[key], rel))
                        okeys[key] = rel
                        kept.append(el)
                    ofile_entries[rel] = kept
                # Remove shadowed base entries from the staged qualifier dir.
                # Only files we actually touch are rewritten; a file left with
                # no resource children is deleted.
                staged_qual = os.path.join(staged_res, qual)
                hit = set()
                if os.path.isdir(staged_qual):
                    for vf in sorted(os.listdir(staged_qual)):
                        if not vf.endswith(".xml"):
                            continue
                        vpath = os.path.join(staged_qual, vf)
                        try:
                            vtree = etree.parse(vpath)
                        except etree.XMLSyntaxError as e:
                            raise SystemExit("pakbuilder: cannot parse %s: %s" % (vpath, e))
                        vroot = vtree.getroot()
                        changed = False
                        for el in list(vroot):
                            if not isinstance(el.tag, str):
                                continue
                            key = self._value_entry_key(el)
                            if key in okeys:
                                vroot.remove(el)
                                hit.add(key)
                                changed = True
                        if changed:
                            if not [e for e in vroot if isinstance(e.tag, str)]:
                                os.remove(vpath)
                            else:
                                vtree.write(vpath, encoding="UTF-8", xml_declaration=True)
                overridden += len(hit)
                added += len(okeys) - len(hit)
                # Land the overlay entries: append into the staged file of the
                # same rel (base duplicates already removed above), or write a
                # fresh file with only the kept entries.
                for rel, kept in ofile_entries.items():
                    dst = os.path.join(staged_res, rel)
                    # an overlay may introduce a qualifier dir the base tree
                    # lacks (e.g. values-land) — create it, or the write below
                    # dies with a bare '[Errno 2]' naming nothing.
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    if os.path.exists(dst):
                        dtree = etree.parse(dst)
                        for el in kept:
                            dtree.getroot().append(el)
                        dtree.write(dst, encoding="UTF-8", xml_declaration=True)
                    elif kept:
                        nroot = etree.Element("resources")
                        for el in kept:
                            nroot.append(el)
                        etree.ElementTree(nroot).write(dst, encoding="UTF-8",
                                                        xml_declaration=True)
            sys.stderr.write("overlay %s: %d file(s) shadowed, %d values overridden, %d added\n"
                             % (odir, len(plain_files), overridden, added))

    # ----- Product res filter: densities/locales/orientations keep-list -----
    # One json per product (default scripts/sdk_res_filter.json; -D switch or
    # CreatePAK RES_FILTER), applied to EVERY pak of that build:
    #   densities    -> aapt2 --preferred-density (closest match survives; -c
    #                   does NOT trim density in -x, kept as belt-and-suspenders)
    #   locales      -> staged values-<lang>* dir + hyph-*.hyb deletion BEFORE
    #                   compile; locales NEVER go into -c (-x ignores -c for
    #                   values configs and -c matching is exact-tag)
    #   orientations -> staged land/port dir deletion (aapt2 has no flag)
    _DENSITY_QUALS = frozenset((
        "ldpi", "mdpi", "hdpi", "tvdpi", "xhdpi", "xxhdpi", "xxxhdpi"))
    _ORIENTATION_VALUES = frozenset(("land", "port", "none"))

    @staticmethod
    def _suggest(typo, candidates):
        """Closest known token for an error message ('orientation' ->
        'orientations', 'mdppi' -> 'mdpi') so a typo'd filter json points the
        user straight at the fix."""
        m = difflib.get_close_matches(str(typo).lower(), sorted(candidates), 1, 0.6)
        return " (did you mean '%s'?)" % m[0] if m else ""

    @staticmethod
    def _norm_locale(tag):
        """Normalize a user-written locale tag to the res-dir qualifier form:
        'zh_CN' / 'zh-CN' / 'zh-rCN' -> 'zh-rcn'; 'en' -> 'en';
        'b+es+419' passes through (already the dir form). Accepts the AOSP mk
        underscore habit and the BCP47 dash form — without this both silently
        match NOTHING and the filter deletes the locales it was told to keep."""
        t = str(tag).strip().replace("_", "-").lower()
        parts = t.split("-")
        lang = parts[0]
        if lang.startswith("b+"):
            return t
        if len(parts) > 1 and parts[1]:
            region = parts[1]
            if len(region) == 3 and region.isdigit():
                return lang + "-" + region          # zh-419 numeric region
            if len(region) == 3 and region.startswith("r"):
                return lang + "-" + region          # zh-rCN: already dir form
            return lang + "-r" + region             # zh-CN / zh-rcn -> zh-rcn
        return lang

    def _bin_exts(self):
        """Verbatim STORED extension tuple: builtin BIN_EXTS + the filter
        json's bin_exts + --bin-exts (additive union, deduped, cached)."""
        if self._bin_exts_cache is None:
            seen, out = set(), []
            for e in (BIN_EXTS + self._json_bin_exts + self._extra_bin_exts):
                if e not in seen:
                    seen.add(e); out.append(e)
            self._bin_exts_cache = tuple(out)
        return self._bin_exts_cache

    def _filter_keep(self):
        """(densities, locales, orientations) keep-lists from the filter json;
        ([], [], []) keeps everything. EVERY spelling mistake a user can make
        — a filter path that does not exist, invalid JSON, an unknown key, a
        bad density token, a malformed locale tag, an invalid orientation —
        fails the build with an explicit message naming the bad token and
        suggesting the closest known one: a silently-ignored typo would
        quietly ship an untrimmed (or wrongly-trimmed) pak.
        Parsed once and cached: one filtered build used to re-read and
        re-validate the json ~11 times (each dropper re-asking)."""
        if self._filter_cache is not None:
            return self._filter_cache
        if not self.sdk_filter:
            if self.auto_locales:
                derived = self._own_locale_dirs()
                if derived:
                    sys.stderr.write("auto-locales: keeping the %d locale(s)"
                                     " this tree ships: %s\n"
                                     % (len(derived), ", ".join(derived)))
                self._filter_cache = ([], derived, [])
                return self._filter_cache
            return [], [], []
        if not os.path.exists(self.sdk_filter):
            sys.exit("res filter %s does not exist" % self.sdk_filter)
        try:
            with open(self.sdk_filter) as f:
                cfg = json.load(f)
        except ValueError as e:
            sys.exit("res filter %s is not valid JSON: %s" % (self.sdk_filter, e))
        known = ("densities", "locales", "orientations", "bin_exts")
        unknown = sorted(k for k in cfg if not k.startswith("_") and k not in known)
        if unknown:
            hints = ", ".join("'%s'%s" % (k, self._suggest(k, known))
                              for k in unknown)
            sys.exit("res filter %s: unknown keys %s (known: %s;"
                     " '_' prefixed keys are comments)"
                     % (self.sdk_filter, hints, ", ".join(known)))
        # bin_exts: extra verbatim (STORED) extensions for THIS product —
        # files aapt2 never references but the app opens by name. Additive
        # with BIN_EXTS and --bin-exts; matching stays case-sensitive.
        for e in cfg.get("bin_exts", []):
            if not isinstance(e, str) or not e.startswith("."):
                sys.exit("res filter %s: bin_exts entries must look like"
                         " '.riv', got %r" % (self.sdk_filter, e))
        self._json_bin_exts = tuple(cfg.get("bin_exts", []))
        densities = [str(d).lower() for d in cfg.get("densities", [])]
        for d in densities:
            if d not in self._DENSITY_QUALS and not d.isdigit():
                sys.exit("res filter %s: invalid density '%s'%s"
                         " (known: %s, or a raw dpi number like '280')"
                         % (self.sdk_filter, d, self._suggest(d, self._DENSITY_QUALS),
                            ", ".join(sorted(self._DENSITY_QUALS))))
        orientations = [str(o).lower() for o in cfg.get("orientations", [])]
        for o in orientations:
            if o not in self._ORIENTATION_VALUES or (o == "none" and len(orientations) > 1):
                sys.exit("res filter %s: invalid orientations %s"
                         " ('land'/'port', or ['none'] alone to drop both)%s"
                         % (self.sdk_filter, orientations,
                            self._suggest(o, self._ORIENTATION_VALUES - {"none"})))
        locales = cfg.get("locales", [])
        for l in locales:
            t = str(l).strip()
            if not re.match(r"^[a-zA-Z]{2,3}([-_](r?[a-zA-Z]{2}|\d{3}))?$", t) \
                    and not t.lower().startswith("b+"):
                sys.exit("res filter %s: malformed locale '%s'"
                         " (expect a language code like 'zh' or 'en',"
                         " optionally with a region: 'zh-rCN' / 'zh-CN' /"
                         " 'zh_CN' all work)" % (self.sdk_filter, l))
        self._filter_cache = (densities, locales, orientations)
        if self.auto_locales:
            derived = self._own_locale_dirs()
            if derived:
                sys.stderr.write(
                    "auto-locales: keeping the %d locale(s) this tree ships:"
                    " %s%s\n"
                    % (len(derived), ", ".join(derived),
                       " (json locales overridden)" if locales else ""))
            self._filter_cache = (densities, derived, orientations)
        return self._filter_cache

    def _own_locale_dirs(self):
        """values-<locale> qualifiers the auto-locales source tree ships (dir
        names, -vNN stripped, non-language qualifiers excluded — same
        recognizer as _drop_unkept_locale_dirs). Sorted; [] when the tree is
        mono-locale. Normally the tree being packed (self.res_dir);
        --auto-locales-from points it at the requesting app's res dir when
        trimming a private framework pak."""
        quals = set()
        root = self.auto_locales_from or self.res_dir
        res = root if os.path.isdir(os.path.join(root, "values")) \
              else os.path.join(root, "res")
        if not os.path.isdir(res):
            return []
        for entry in os.listdir(res):
            if not entry.startswith("values-"):
                continue
            path = os.path.join(res, entry)
            if not os.path.isdir(path):
                continue
            qual = entry[len("values-"):].lower()
            lang_seg = qual.split("-")[0]
            if (lang_seg in ("car", "tv", "ltr", "vr")
                    or not (lang_seg.isalpha() and 2 <= len(lang_seg) <= 3)):
                continue
            quals.add(qual.split("-v")[0])
        return sorted(quals)

    def _preferred_density(self):
        """The density for aapt2 --preferred-density — single-valued, like
        PRODUCT_AAPT_PREF_CONFIG. A numeric dpi entry maps to the '<n>dpi'
        form aapt2 accepts. Fails loud on more than one symbolic entry: the
        json list shape invites a 'keep both' reading that would silently
        ship exactly one density."""
        dens = [str(d).lower() for d in self._filter_keep()[0]]
        symbolic = [d for d in dens if d in self._DENSITY_QUALS]
        if len(symbolic) > 1:
            sys.exit("res filter %s: densities lists %s — aapt2"
                     " --preferred-density is single-valued (like"
                     " PRODUCT_AAPT_PREF_CONFIG); keep ONE symbolic entry"
                     " (a raw dpi number may replace it)"
                     % (self.sdk_filter, symbolic))
        for d in dens:
            if d in self._DENSITY_QUALS:
                return d
            if d.isdigit():
                return d + "dpi"
        return None

    @staticmethod
    def _locale_lang(tag):
        """Language subtag of a locale qualifier: 'zh-rCN'/'zh'/'en-rGB-v21'
        -> 'zh'/'zh'/'en'."""
        return tag.split("-")[0].split("+")[0].lower()

    def _drop_unkept_locale_dirs(self, tmpres, app=False):
        """Delete staged values-* dirs and root hyph-*.hyb files for locales
        not in the keep list. Matching is two-level so every spelling habit
        lands on the right side of the line:
          bare-language dirs (values-fr)   survive when ANY entry lists that
                                           language ('fr', 'fr_FR', 'fr-rFR'
                                           all cover it — PRODUCT_LOCALES
                                           habit tags carry no resource dirs)
          region dirs (values-zh-rCN)      survive on an EXACT tag match
                                           ('zh-rCN'; -vNN suffixes strip
                                           first) or a language-only entry
                                           ('zh' keeps zh-rCN AND zh-rTW)
        hyph files are language-granular ('.hyb' suffix stripped: 'en' keeps
        hyph-en-us + hyph-en-gb; 'fr' keeps hyph-fr.hyb); 'und' data always
        survives (script fallback, e.g. hyph-und-ethi)."""
        locales = self._filter_keep()[1]
        if not locales:
            return
        # User tags normalized to dir-qualifier form first (zh_CN/zh-CN ->
        # zh-rcn) — see _norm_locale; matching against raw user text would
        # silently drop the locales the filter was told to keep.
        norm = [self._norm_locale(l) for l in locales]
        keep_exact = set(norm)
        listed_langs = set(t.split("-")[0] for t in norm)
        lang_only_tags = set(t for t in norm if "-" not in t)
        keep_hyph_langs = listed_langs | {"und"}
        removed = 0
        locale_dirs_seen = 0
        kept_locale_matched = False
        dropped_translated = []
        for entry in sorted(os.listdir(tmpres)):
            path = os.path.join(tmpres, entry)
            if entry.startswith("values-"):
                if not os.path.isdir(path):
                    continue   # a qualifier-shaped FILE: never a locale dir
                qual = entry[len("values-"):].lower()
                # Only LOCALE dirs are trimmable: the first qualifier segment
                # must be a 2-3 letter language code (land/v21/w820dp survive
                # any filter; car/tv/ltr/vr exempted as non-language tokens).
                lang_seg = qual.split("-")[0]
                if (lang_seg in ("car", "tv", "ltr", "vr")
                        or not (lang_seg.isalpha() and 2 <= len(lang_seg) <= 3)):
                    continue
                locale_dirs_seen += 1
                # Strip any -vNN version suffix before matching: an exact
                # 'zh-rCN' entry keeps values-zh-rCN-v21 overrides too.
                base_qual = qual.split("-v")[0]
                if "-" in base_qual:
                    # region dir: exact tag, or a language-only entry covers it
                    keep = (base_qual in keep_exact
                            or self._locale_lang(base_qual) in lang_only_tags)
                else:
                    # bare-language dir: ANY entry listing the language covers
                    # it (fr_FR / ko_KR / en_US habits have no resource dirs)
                    keep = base_qual in listed_langs
                if not keep:
                    # An APP tree shipping translations the filter cuts is
                    # almost always an oversight (preferencedemo shipped six
                    # languages while its filter kept two: ja fell back to
                    # English, zh-TW to Simplified). Framework trimming is a
                    # product decision — warn on the app path only.
                    if app and os.path.isfile(os.path.join(path, "strings.xml")):
                        dropped_translated.append(base_qual)
                    shutil.rmtree(path, ignore_errors=True)
                    removed += 1
                else:
                    kept_locale_matched = True
            elif (entry.startswith("hyph-") and entry.endswith(".hyb")
                    and os.path.isfile(path)):
                # strip the '.hyb' exactly like the walk-time guard — with
                # the suffix left on, 'fr.hyb' never matched 'fr' and the
                # KEPT language's hyphenation data was deleted from staging.
                if self._locale_lang(entry[len("hyph-"):-len(".hyb")]) \
                        not in keep_hyph_langs:
                    os.remove(path)
                    removed += 1
        if removed:
            self.skip.count("filter", removed,
                            "unkept locale dir(s)/hyb file(s) removed (locales=%s)"
                            % locales)
        if dropped_translated:
            uniq = sorted(set(dropped_translated))
            shown = ", ".join(uniq[:6])
            if len(uniq) > 6:
                shown += ", … +%d more" % (len(uniq) - 6)
            self.skip.record("filter", "WARN", "locales",
                             "app res_filter drops %d locale dir(s) that carry"
                             " strings.xml: %s — these languages fall back at"
                             " runtime (default or a sibling locale); extend"
                             " res_filter.json's locales if the app should"
                             " render them"
                             % (len(uniq), shown))
        # Zero-hit signal: every listed locale is well-formed but matched no
        # dir in this tree (e.g. a region typo 'zh-rZN'). Not fatal — an app
        # tree may legitimately lack a kept language — but the framework tree
        # carries all 15, so on it this almost certainly means a typo.
        if locale_dirs_seen and not kept_locale_matched:
            self.skip.record("filter", "WARN", "locales",
                             "keep-list %s matched no values-<locale> dir in this"
                             " tree — check the spelling (kept nothing would mean"
                             " default-config only at runtime)" % list(locales))

    @staticmethod
    def _tzdata_columns(locales):
        """res-filter locale tags -> tzdata locale-column tags. Shared
        mapping: tzbuilder.columns_for_locales (paktrim's offline trim
        uses the same one, so build-time and offline --locales answer
        'what does this keep-list mean for tzdata' identically)."""
        import tzbuilder
        return tzbuilder.columns_for_locales(locales)

    def _trim_tzdata(self, tmpres, locales):
        """Trim raw/tzdata.dat's locale columns under the SAME locales
        keep-list that trims values-*/ -- one control parameter (the res
        filter) for both. No filter / no locales entry -> the mother blob
        ships full, matching the no-filter-ships-full values semantic."""
        path = os.path.join(tmpres, 'raw', 'tzdata.dat')
        if not os.path.exists(path):
            return
        import tzbuilder   # sibling script; trim is a pure restructure
        cols = self._tzdata_columns(locales)
        kept, missing = tzbuilder.trim(path, path, cols)
        if missing:
            sys.stderr.write('tzdata: no column for %s (runtime falls back'
                             ' to %s for them)\n' % (', '.join(missing), kept[0]))
        sys.stderr.write('tzdata: keeping locale columns %s\n' % ', '.join(kept))

    def _drop_unkept_orientation_dirs(self, tmpres):
        """Delete staged res dirs whose qualifiers include an unkept screen
        orientation (land/port) — fixed-screen products declare the one they
        ship and drop the other's layout-*/drawable-land-hdpi/values-land/...
        variants entirely. ["none"] drops BOTH orientations' variants (only
        default-variant resources survive; a resource that exists ONLY as a
        land/port variant disappears — the product owns that choice). The
        orientation token is unambiguous among res qualifiers (nothing else
        is named land/port), so membership on the qualifier segments is
        exact. Note values-land: the locale dropper never touches it (it is
        not a language); THIS dropper does, by explicit product request."""
        orientations = self._filter_keep()[2]   # already validated in _filter_keep
        if not orientations:
            return
        keep = set(o.lower() for o in orientations)
        drop = []
        for entry in sorted(os.listdir(tmpres)):
            path = os.path.join(tmpres, entry)
            if not os.path.isdir(path) or "-" not in entry:
                continue
            quals = entry.split("-")[1:]
            if any(q in ("land", "port") and q not in keep for q in quals):
                drop.append(entry)
        if not drop:
            return
        # Id-stability guard: a file that is a resource ONLY variant (or
        # carries @+id no surviving file declares) is rescued into the
        # default-config dir — deleting it would renumber internal ids and
        # desync a private pak from libcdroid pinned ids. values-* exempt.
        def _stem(fname):
            return _res_stem(fname, _RES_EXTS)
        surviving = set()
        surviving_decls = set()
        for entry in os.listdir(tmpres):
            dpath = os.path.join(tmpres, entry)
            if entry in drop or not os.path.isdir(dpath):
                continue
            for f in os.listdir(dpath):
                surviving.add((entry.split("-")[0], _stem(f)))
                if f.endswith(".xml"):
                    try:
                        with open(os.path.join(dpath, f), encoding="utf-8",
                                  errors="replace") as fh:
                            surviving_decls.update(
                                re.findall(r'@\+id/([A-Za-z0-9_]+)', fh.read()))
                    except OSError:
                        pass
        def _own_decls(path):
            try:
                with open(path, encoding="utf-8", errors="replace") as fh:
                    return set(re.findall(r'@\+id/([A-Za-z0-9_]+)', fh.read()))
            except OSError:
                return set()
        rescued = 0
        leftover = 0
        for entry in drop:
            dpath = os.path.join(tmpres, entry)
            base_dir = entry.split("-")[0]
            for f in sorted(os.listdir(dpath)) if os.path.isdir(dpath) else []:
                src = os.path.join(dpath, f)
                if base_dir == "values":
                    continue   # XML-internal entries; see the guard note above
                if (base_dir, _stem(f)) in surviving:
                    if not f.endswith(".xml") or _own_decls(src) <= surviving_decls:
                        os.remove(src)   # another variant exists: plain drop
                        continue
                    # A same-named default variant exists, but THIS copy alone
                    # declares some @+id — deleting it removes the id resource
                    # and renumbers internal_R.h. Fall through to the rescue
                    # path (kept-in-place on a name clash).
                target = os.path.join(tmpres, base_dir, f)
                if os.path.exists(target):
                    # Same-named variant already rescued — moving this one on
                    # top would overwrite it and could drop @+id declarations
                    # only this copy carries (file-level rescue can't see
                    # XML-internal ids). Keep the file in place: its config
                    # survives, ids stay pinned.
                    leftover += 1
                    self.skip.record("filter", "KEEP", "%s/%s" % (entry, f),
                                     "name clash on rescue — id declarations"
                                     " preserved in place")
                    continue
                os.makedirs(os.path.join(tmpres, base_dir), exist_ok=True)
                shutil.move(src, target)
                rescued += 1
                self.skip.record("filter", "RESCUE", "%s/%s" % (entry, f),
                                 "only variant — moved to %s/ for id stability"
                                 % base_dir)
            if os.path.isdir(dpath) and not os.listdir(dpath):
                os.rmdir(dpath)
        self.skip.count("filter", len(drop),
                        "orientation dir(s) dropped (orientations=%s),"
                        " %d rescued, %d kept-in-place"
                        % (orientations, rescued, leftover))

    # ----- SDK framework build: compile SDK data/res/ via aapt2 -x (framework mode) -----
    def _compile_sdk_res(self):
        """Build framework.apk from SDK data/res/ via aapt2 -x. Returns {rel_path: bytes}
        with binary AXML layouts + resources.arsc + drawables (all with 'res/' prefix
        stripped to match pak naming convention)."""
        tmpdir = self._workdir()   # out tree; kept after the build (inspectable)
        try:
            tmpres = os.path.join(tmpdir, "res")
            shutil.copytree(self.sdk_res, tmpres)
            # build()'s final zip walk reads the staged copy (not the source
            # sdk_res) so overlay changes to text entries (color/*.xml) ship.
            self._sdk_staged_res = tmpres
            # remove symbols.xml / public-staging.xml: these are full-framework symbol
            # tables declaring ids that the slim res subset doesn't define → dangling
            # symbol link errors. framework -x locks IDs via public.xml, not symbols.
            for _sf in ("values/symbols.xml", "values/public-staging.xml"):
                _p = os.path.join(tmpres, _sf)
                if os.path.exists(_p):
                    os.remove(_p)
            # Strip <staging-public-group-final> blocks from public-final.xml: they
            # hold staging-group symbol ranges (0x01fe/0x01ff...) that only newer
            # aapt2 understands — Ubuntu's aapt2 2.19 rejects them as an unknown
            # resource type. They carry no ID pinning (the <public> entries do), so
            # dropping them is safe for the framework -x link.
            _pf = os.path.join(tmpres, "values", "public-final.xml")
            if os.path.exists(_pf):
                with open(_pf, encoding="utf-8") as _fh:
                    _txt = _fh.read()
                _txt = re.sub(r'<staging-public-group-final\b.*?</staging-public-group-final>\s*',
                              '', _txt, flags=re.S)
                with open(_pf, "w", encoding="utf-8") as _fh:
                    _fh.write(_txt)

            # Fix 1: strip android:featureFlag lines from dimens.xml.
            dimens = os.path.join(tmpres, "values", "dimens.xml")
            if os.path.exists(dimens):
                with open(dimens) as f: lines = f.readlines()
                with open(dimens, "w") as f:
                    f.writelines(l for l in lines if "android:featureFlag" not in l)
            # Fix 2: stub widget radii ONLY if not already defined. SDK data/res
            # needs the stub (Fix1 stripped its featureFlag'd originals); a slim
            # base like src/gui/assets may already define them (would conflict).
            dimens_path = os.path.join(tmpres, "values", "dimens.xml")
            dimens_text = open(dimens_path).read() if os.path.exists(dimens_path) else ""
            if "system_app_widget_background_radius" not in dimens_text:
                with open(os.path.join(tmpres, "values", "_sdk_fixes.xml"), "w") as f:
                    f.write('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n'
                            '  <dimen name="system_app_widget_background_radius">0dp</dimen>\n'
                            '  <dimen name="system_app_widget_inner_radius">0dp</dimen>\n'
                            '</resources>\n')
                pf = os.path.join(tmpres, "values", "public-final.xml")
                if os.path.exists(pf):
                    with open(pf) as f: lines = f.readlines()
                    with open(pf, "w") as f:
                        f.writelines(l for l in lines
                                     if "system_app_widget_background_radius" not in l
                                     and "system_app_widget_inner_radius" not in l)
            # Overlays land AFTER the scrubs/fixes above: what they change is
            # what aapt2 sees, and they can never reintroduce a scrubbed file
            # (symbols.xml entries are forbidden tags in overlays anyway).
            self._apply_overlays(tmpres)
            # Filter AFTER the overlay (same order as the framework build): the
            # filter is the shipping contract, so qualifier variants an overlay
            # reintroduces must be trimmed here too.
            densities, locales, orientations = self._filter_keep()
            if locales:
                self._drop_unkept_locale_dirs(tmpres)
                self._trim_tzdata(tmpres, locales)
            if orientations:
                self._drop_unkept_orientation_dirs(tmpres)
            # numeric dpi tokens are for --preferred-density only — aapt2's
            # -c rejects them as config names ('invalid config '280'').
            configs = sorted(set(d for d in densities if not d.isdigit())
                             | {"nodpi", "anydpi"}) if densities else []
            # Synthesize manifest (framework: package=android).
            manifest = _synth_manifest_text("android")
            mpath = os.path.join(tmpdir, "AndroidManifest.xml")
            with open(mpath, "w") as f: f.write(manifest)
            compiled = os.path.join(tmpdir, "compiled.zip")
            out_apk = os.path.join(tmpdir, "framework.apk")
            sys.stderr.write("SDK res: compiling %s via aapt2 -x...\n" % self.sdk_res)
            _run_aapt2(self.aapt2_path, ["compile", "--dir", tmpres, "-o", compiled],
                       "compile",
                       "refusing to fall back (a partial framework pak breaks"
                       " the runtime attr tables).")
            link_cmd = [self.aapt2_path, "link", "-x", "--manifest", mpath,
                        "-o", out_apk]
            if configs:
                link_cmd += ["-c", ",".join(configs)]
                sys.stderr.write("SDK res: trimming to configs %s\n" % ",".join(configs))
            # --preferred-density strips non-matching density entries (aapt2 keeps
            # the closest match for density-only resources, so no dangling symbols —
            # unlike dir-level deletion which breaks link via public-final.xml).
            # -c does NOT trim density for framework -x; --preferred-density does.
            pref_dens = self._preferred_density()
            if pref_dens:
                link_cmd += ["--preferred-density", pref_dens]
                sys.stderr.write("SDK res: preferred density %s (strips others)\n" % pref_dens)
            link_cmd += [compiled]
            _run_aapt2(self.aapt2_path, link_cmd[1:], "link -x",
                       "refusing to fall back (a partial framework pak breaks"
                       " the runtime attr tables).")
            # Extract everything, KEEPING the apk's 'res/' layout (AOSP apk form):
            # the arsc's TYPE_STRING paths are res/-prefixed, so pak entries now
            # match them byte-for-byte (openPakPath's first candidate hits; the
            # res/-stripped candidates remain for text-mode/no-res app paks).
            # (The old strip dated from the string-key era, retired 00d199ad2.)
            result = {}
            with zipfile.ZipFile(out_apk) as zf:
                for name in zf.namelist():
                    if name.endswith("/"): continue
                    result[name] = zf.read(name)
            sys.stderr.write("SDK res: %d entries (binary AXML + arsc + drawables)\n" % len(result))
            # Persist the framework apk for app -I linking (see __init__).
            if self.framework_apk_out:
                shutil.copy(out_apk, self.framework_apk_out)
                sys.stderr.write("framework.apk saved to %s (app -I framework)\n"
                                 % self.framework_apk_out)
            # idgen retirement: R.h from aapt2 dump of framework.apk (real arsc IDs,
            # not idgen sequential ints). aapt2 dump needs the apk (has manifest),
            # NOT cdroid.pak (no manifest → "could not identify format").
            if self.rh_path:
                # Framework: generate TWO R headers (AOSP android.R / internal.R split):
                #   R.h           = public only (cdroid::R)         — app-facing
                #   internal_R.h  = ALL resources (cdroid::internal::R) — framework-internal
                # internal_R.h's path is DERIVED (dirname of rh_path) — a
                # aapt2_gen_rh interface contract, not a free choice.
                _gen_rh(out_apk, self.aapt2_path, self.namespace, self.rh_path,
                        extra_args=["--only-public", "true"], what="R.h")
                _internal_rh = os.path.join(
                    os.path.dirname(os.path.abspath(self.rh_path)), 'internal_R.h')
                _gen_rh(out_apk, self.aapt2_path,
                        self.namespace + '::internal', _internal_rh,
                        what="internal_R.h")
            return result
        except Exception as e:
            if isinstance(e, SystemExit):
                raise          # Aapt2Error / explicit exits carry their own message
            raise SystemExit("pakbuilder: SDK-res compile failed — no fallback. %s" % e)
        # No cleanup: the work dir stays in the out tree for inspection.

    # ----- aapt2 compile: compile res/ to binary AXML, return {rel_path: bytes} -----
    def _merge_widgetex_attrs(self, tmpres):
        """Merge each widgetEx component's res/ tree (src/gui/widgetEx/<comp>/res/)
        into the app's temp res/. Every app pak (non-sdk mode) gets
        widgetEx resources this way so ConstraintLayout/Flexbox/TabLayout/...
        app:xxx attrs link and resolve at runtime. widgetEx attrs aren't declared
        in the app's own res, so aapt2 link would fail "attribute not found";
        declaring them fixes link. (Only used when widgetex.apk is NOT -I-linked;
        with -I the attrs resolve from the shared lib instead.) Each component's
        res/values/public.xml pins its attrs at stable 0x02 ids, but for app paks
        that public.xml is irrelevant — the runtime resolves widgetEx attrs via
        widgetex.pak at package-id 0x02.

        Per-component layout: each widgetEx/<comp>/res/ tree is walked; its
        values/* files are copied to tmpres/values/<comp>_<basename> (aapt2 merges
        all values/*.xml by resource name, so renaming avoids clobbering the app's
        own values/attrs.xml/dimens.xml/...). Non-values files keep their relative
        path. A residual shared src/gui/widgetEx/res/ tree (legacy) is merged with
        the 'widgetex' component label if present."""
        values = os.path.join(tmpres, "values")
        os.makedirs(values, exist_ok=True)
        for comp, tree in _widgetex_res_trees():
            for root, dirs, files in os.walk(tree):
                dirs.sort(); files.sort()
                for f in files:
                    src = os.path.join(root, f)
                    rel = os.path.relpath(src, tree).replace(os.sep, "/")
                    head = rel.split("/", 1)
                    if len(head) == 2 and head[0] == "values":
                        # values/<file> -> values/<comp>_<file> (aapt2 merges; no clobber)
                        dst = os.path.join(values, "%s_%s" % (comp, head[1]))
                    elif len(head) == 2 and head[0].startswith("values-"):
                        # Locale/qualifier dirs get the SAME component prefix:
                        # wear/res/values-fr/strings.xml and navigation/res/
                        # values-fr/strings.xml would otherwise copy onto the
                        # same tmpres/values-fr/strings.xml (last tree wins).
                        dst = os.path.join(tmpres, head[0], "%s_%s" % (comp, head[1]))
                    else:
                        dst = os.path.join(tmpres, rel)
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    shutil.copyfile(src, dst)
        # NOTE: NO public.xml ID pinning for app paks — the widgetEx attr IDs in
        # the app arsc are auto-assigned by aapt2 and UNUSED at runtime (the
        # runtime resolves widgetEx attrs via widgetex.pak at package-id 0x02).
        # The public.xml pinning (0x0201xxxx) is done ONLY in _compile_shared_lib
        # for widgetex.pak. Pinning 0x02 IDs in a 0x7f app pak would fail aapt2.

    _RES_AUTO_URI = "http://schemas.android.com/apk/res-auto"
    _WIDGETEX_URI = "http://schemas.android.com/apk/res/cdroid.widgetex"
    _ANDROID_URI = "http://schemas.android.com/apk/res/android"

    def _widgetex_attr_names(self):
        """All attr names declared by the widgetEx components (values*/attrs*.xml
        under src/gui/widgetEx/<comp>/res/, legacy widgetEx/res/, and
        src/gui/navigation/res/ — the same trees _merge_widgetex_attrs walks)."""
        names = set()
        for _label, tree_path in _widgetex_res_trees():
            for root, dirs, files in os.walk(tree_path):
                dirs.sort(); files.sort()
                if not os.path.basename(root).startswith("values"):
                    continue  # attr names live in values*/attrs*.xml only
                for f in files:
                    if f.startswith("attrs") and f.endswith(".xml"):
                        try:
                            for el in ET.parse(os.path.join(root, f)).getroot().iter():
                                if el.tag.split("}")[-1] == "attr" and el.get("name"):
                                    names.add(el.get("name"))
                        except Exception:
                            pass
        return names

    def _rewrite_res_auto_widgetex_attrs(self, tmpres):
        """In the staged res tree, move attrs bound to ...res-auto whose local
        name is a widgetEx attr onto the cdroid.widgetex namespace so aapt2
        resolves them via -I widgetex.apk (0x02 ids). Source files are never
        touched — only the build's temp copy. Names the app declares in its own
        values/attrs.xml stay on res-auto (app package wins, Android order)."""
        ET.register_namespace("android", self._ANDROID_URI)
        ET.register_namespace("app", self._RES_AUTO_URI)
        ET.register_namespace("widgetex", self._WIDGETEX_URI)
        ET.register_namespace("tools", "http://schemas.android.com/tools")
        widgetex_names = self._widgetex_attr_names()
        if not widgetex_names:
            return
        app_names = set()  # attrs the app declares itself — res-auto keeps them
        values_dir = os.path.join(tmpres, "values")
        if os.path.isdir(values_dir):
            for f in sorted(os.listdir(values_dir)):
                if not f.endswith(".xml"):
                    continue
                try:
                    for el in ET.parse(os.path.join(values_dir, f)).getroot().iter():
                        if el.tag.split("}")[-1] == "attr" and el.get("name"):
                            app_names.add(el.get("name"))
                except Exception:
                    pass
        res_auto = "{" + self._RES_AUTO_URI + "}"
        widgetex = "{" + self._WIDGETEX_URI + "}"
        for root, dirs, files in os.walk(tmpres):
            dirs.sort(); files.sort()
            if os.path.relpath(root, tmpres).split(os.sep)[0] == "values":
                continue  # attr names in values files are not namespaced
            for f in files:
                if not f.endswith(".xml") or f == "AndroidManifest.xml":
                    continue
                path = os.path.join(root, f)
                try:
                    tree = ET.parse(path)
                except Exception as e:
                    sys.stderr.write("res-auto rewrite: skip unparseable %s (%s)\n"
                                     % (os.path.relpath(path, tmpres), e))
                    continue
                moved = 0
                for el in tree.getroot().iter():
                    for k in list(el.attrib.keys()):
                        if k.startswith(res_auto):
                            name = k[len(res_auto):]
                            if name in widgetex_names and name not in app_names:
                                el.attrib[widgetex + name] = el.attrib.pop(k)
                                moved += 1
                if moved:
                    tree.write(path, encoding="utf-8", xml_declaration=True)
                    sys.stderr.write("res-auto rewrite: %s: %d widgetEx attrs -> cdroid.widgetex\n"
                                     % (os.path.relpath(path, tmpres), moved))

    def _compile_shared_lib(self):
        """Build widgetex.pak: a fixed-id 0x02 resource pak (widgetEx attrs +
        compiled res files). Collects the widgetEx component res trees, then
        aapt2 link --package-id 0x02 --allow-reserved-package-id.
        Output: widgetex.pak (arsc + compiled res/) + widgetex.apk (kept for
        app -I linking)."""
        tmpdir = self._workdir()   # out tree; kept after the build (inspectable)
        tmpres = os.path.join(tmpdir, "res")
        os.makedirs(tmpres, exist_ok=True)
        # Collect widgetEx res trees. Each component's res/values/public.xml
        # (src/gui/widgetEx/<comp>/res/values/public.xml — androidx structure) pins
        # that component's attrs at their stable 0x02 ids; _merge_widgetex_attrs copies
        # them into tmpres/values/<comp>_public.xml and aapt2 honors <public id=>.
        self._merge_widgetex_attrs(tmpres)
        # The shared-lib table answers to the SAME res filter as the framework
        # and app paks (locale dirs staged above are pruned before compile;
        # self-guarding no-ops without a filter). Without this the shared
        # widgetex.pak shipped FULL under any product filter.
        self._drop_unkept_locale_dirs(tmpres)
        self._drop_unkept_orientation_dirs(tmpres)
        # aapt2 compile. Fail LOUD on error: build() used to discard this
        # False and exit 0, leaving a broken/missing widgetex.pak behind a
        # green build (every app then links against the stale shared apk).
        compiled = os.path.join(tmpdir, "compiled.zip")
        _run_aapt2(self.aapt2_path, ["compile", "--dir", tmpres, "-o", compiled],
                   "widgetex compile",
                   "refusing to fall back (a broken widgetex.pak breaks every"
                   " app pak that -I links it).")
        # Manifest.
        mpath = os.path.join(tmpdir, "AndroidManifest.xml")
        with open(mpath, "w") as fh:
            fh.write(_synth_manifest_text("cdroid.widgetex", versioned=True))
        # aapt2 link with fixed package-id 0x02.
        out_apk = os.path.join(tmpdir, "widgetex.apk")
        _run_aapt2(self.aapt2_path,
                   ["link", "--package-id", "0x02", "--allow-reserved-package-id",
                    "-I", self.android_jar,
                    "--manifest", mpath, "-o", out_apk, compiled],
                   "widgetex link",
                   "refusing to fall back (a broken widgetex.pak breaks every"
                   " app pak that -I links it).")
        # Extract resources.arsc → widgetex.pak. Compiled res/ files (drawables,
        # color selectors, ...) ride along too: the shared pak is the ONLY place
        # widgetEx file-backed resources live for apps without their own copy of
        # the merged tree, so an arsc-only pak would leave those entries
        # unopenable at runtime (getDrawable → null).
        arsc = None
        res_files = []
        with zipfile.ZipFile(out_apk) as zf:
            arsc = zf.read("resources.arsc") if "resources.arsc" in zf.namelist() else None
            for name in zf.namelist():
                if name.startswith("res/"):
                    res_files.append((name, zf.read(name)))
        if arsc is None:
            # fail loud (was: silent return False -> green build, empty pak)
            raise SystemExit("pakbuilder: widgetex link produced no resources.arsc")
        # Atomic publish — see _atomic_replace for the MAP_SHARED rationale.
        _pak_tmp = self.pak_path + ".tmp"
        with zipfile.ZipFile(_pak_tmp, "w") as zf:
            if arsc:
                # AOSP aapt2 policy: resources.arsc is STORED — the AM2
                # runtime (AssetsProvider zero-copy reader) mmaps it as a
                # base+offset view. Forward-safe: libzip reads STORED fine,
                # the old runtime path is unaffected.
                zf.writestr("resources.arsc", arsc, zipfile.ZIP_STORED)
            for name, data in res_files:
                zf.writestr(name, data, zipfile.ZIP_DEFLATED)
        _atomic_replace(_pak_tmp, self.pak_path)
        # Keep the intermediate widgetex.apk beside the pak ONLY when the
        # caller marks this as THE shared build (--emit-shared-apk): app paks
        # -I that root apk (src/gui POST_BUILD deploys it). Filter presence
        # is NOT the criterion — the shared build carries the SDK filter too,
        # while filtered PRIVATE per-app widgetex paks have no apk consumer
        # and must not litter the app's output dir. (Atomic copy: running
        # processes hold the root apk mapped exactly like the pak.)
        if self.emit_shared_apk:
            _atomic_copy(out_apk,
                         os.path.join(os.path.dirname(self.pak_path), "widgetex.apk"))
        # Write the R.h at the caller-declared rh_path: build()'s up-to-date
        # skip REQUIRES rh_path to exist, and this shared-lib arm never wrote
        # it — the pak rebuilt on every invocation (masked while CMake ran
        # the packer unconditionally; an OUTPUT-based rule exposes it as a
        # permanent-dirty edge).
        _gen_rh(out_apk, self.aapt2_path, self.namespace, self.rh_path,
                what="widgetex R.h")
        sys.stderr.write("widgetex.pak: built (%d bytes arsc)\n" % len(arsc))
        # No cleanup: the work dir stays in the out tree for inspection.


    def _compile_aapt2(self):
        """Run aapt2 compile+link on res/, return (binary_xmls, arsc) where
        binary_xmls maps apk 'res/'-prefixed XML paths (e.g. 'res/layout/main.xml') to their
        binary AXML bytes, and arsc is the app's resources.arsc bytes (or None
        if aapt2 did not produce one). The arsc lets app @string/@color refs
        resolve alongside the framework arsc (multi-package ResTable)."""
        tmpdir = self._workdir()   # out tree; kept after the build (inspectable)
        try:
            # Copy res/ to temp.
            tmpres = os.path.join(tmpdir, "res")
            shutil.copytree(self.res_dir, tmpres)
            # Remove any stale values/ID.xml (checked-in idgen-era artifact in some
            # app assets/ trees); aapt2 rejects its CDROID-specific <id> format.
            _idxml = os.path.join(tmpres, "values", "ID.xml")
            if os.path.exists(_idxml):
                os.remove(_idxml)
            # Same overlay semantics as the framework build, applied to the
            # app's own staged res (rarely used; kept uniform).
            self._apply_overlays(tmpres)
            # Product res filter — the SAME json as the framework build
            # (CreatePAK passes it as --filter): unkept locales/orientations
            # drop from the staged res so the app arsc simply lacks those
            # configs; densities go to link below via --preferred-density.
            if self._filter_keep()[1]:
                self._drop_unkept_locale_dirs(tmpres, app=True)
            if self._filter_keep()[2]:
                self._drop_unkept_orientation_dirs(tmpres)
            # Shared-lib resource wiring — EXPLICIT mode (was an implicit
            # fallback on widgetex.apk existence that silently degraded to
            # merge semantics when the apk was not built: 0x7f attrs broke the
            # 0x02-strict runtime lookups — NavInflater et al).
            #   link (default): -I the shared lib -> stable 0x02 ids + res-auto
            #     rewrite (aapt2 resolves res-auto to the app package only);
            #     fails loud when the apk is missing.
            #   merge: component res trees into the app arsc at 0x7f (single-pak
            #     distribution; NOT for 0x02-strict runtime resolution).
            if not self.use_sdk and self.shared_res_mode == "merge":
                self._merge_widgetex_attrs(tmpres)
            else:
                if not self.use_sdk and not (self.widgetex_apk
                                             and os.path.exists(self.widgetex_apk)):
                    raise SystemExit(
                        "pakbuilder: SHARED_RES_MODE=link but %s does not exist"
                        " — build the widgetex pak first (make widgetex_assets)"
                        " or pass --shared-res-mode merge deliberately"
                        % self.widgetex_apk)
                self._rewrite_res_auto_widgetex_attrs(tmpres)
            # Manifest: use the app's own assets/AndroidManifest.xml when present
            # (the runtime parses it for the application theme/label, per-activity
            # theme + configChanges, and the MAIN/LAUNCHER window); otherwise
            # synthesize a minimal one. aapt2 rejects a non-dotted package name,
            # so qualify the namespace (e.g. "axmlapp" -> "cdroid.axmlapp").
            pkg = self.namespace if "." in self.namespace else "cdroid." + self.namespace
            app_manifest = os.path.join(self.res_dir, "AndroidManifest.xml")
            mpath = os.path.join(tmpdir, "AndroidManifest.xml")
            if os.path.exists(app_manifest):
                shutil.copyfile(app_manifest, mpath)
                # uses-sdk floor: without it aapt2 synthesizes -v1/-v17 copies
                # whose best-match wins at runtime while never making it into
                # the pak -> black window.
                with open(mpath, "r", encoding="utf-8") as fh:
                    mtext = fh.read()
                if "<uses-sdk" not in mtext:
                    mopen = mtext.find(">", mtext.find("<manifest"))
                    if mopen != -1:
                        mtext = (mtext[:mopen + 1] + '\n    ' + _USES_SDK
                                 + mtext[mopen + 1:])
                        with open(mpath, "w", encoding="utf-8") as fh:
                            fh.write(mtext)
                        print("pakbuilder: %s lacks <uses-sdk> — injected min 28 /"
                              " target 36 (v1/v17 synthesis guard)" % app_manifest)
            else:
                manifest = _synth_manifest_text(pkg)
                with open(mpath, "w") as fh:
                    fh.write(manifest)
            compiled = os.path.join(tmpdir, "compiled.zip")
            out_apk = os.path.join(tmpdir, "out.apk")
            _run_aapt2(self.aapt2_path, ["compile", "--dir", tmpres, "-o", compiled],
                       "compile",
                       "refusing to emit a text-XML pak (no arsc => no ids at runtime).")
            link_cmd = [self.aapt2_path, "link", "-I", self.android_jar]
            # -I the widgetex 0x02 shared lib so widgetEx attrs resolve to the ids
            # the runtime styleable expects. Layouts reference them via the
            # xmlns:app=".../apk/res/cdroid.widgetex" namespace (res-auto does NOT
            # reach -I packages).
            if (self.shared_res_mode == "link" and self.widgetex_apk
                    and os.path.exists(self.widgetex_apk)):
                link_cmd += ["-I", self.widgetex_apk]
            # Density leg of the product res filter: aapt2's own closest-match-
            # and-strip lever (same one the framework -x build uses), so the
            # app arsc never references a density the product dropped.
            _pref = self._preferred_density()
            if _pref:
                link_cmd += ["--preferred-density", _pref]
            link_cmd += ["--manifest", mpath, "-o", out_apk, compiled]
            _run_aapt2(self.aapt2_path, link_cmd[1:], "link",
                       "refusing to emit a text-XML pak (no arsc => no ids at runtime).")
            # Extract binary XML (res/layout/*.xml) + the app's resources.arsc.
            result = {}
            arsc = None
            manifest_bin = None
            with zipfile.ZipFile(out_apk) as zf:
                for name in zf.namelist():
                    if name == "resources.arsc":
                        arsc = zf.read(name)
                    elif name == "AndroidManifest.xml":
                        # Compiled binary manifest — stored in the pak next to the
                        # arsc; the runtime parses it at boot (the PackageManager
                        # role: application/activity theme, configChanges, MAIN).
                        manifest_bin = zf.read(name)
                    elif name.startswith("res/") and name.endswith(".xml"):
                        # Unified res mode: keep the apk's res/ layout — the app
                        # arsc's TYPE_STRING paths are res/-prefixed, so entries
                        # match them byte-for-byte.
                        result[name] = zf.read(name)
            # Write app R.h from the app's own arsc (real 0x7f IDs), mirroring
            # _compile_sdk_res. Skip when use_sdk: cdroid's framework R.h is
            # already written by _compile_sdk_res from the full framework apk,
            # and writing here would clobber it with cdroid's slim-subset arsc.
            if (arsc is not None and not self.use_sdk and self.rh_path):
                # When the app declares its own attrs (values/attrs.xml), also emit
                # R::styleable from them: app attrs resolve from the app arsc dump,
                # android:-prefixed attrs from the framework id maps.
                _app_attrs = os.path.join(self.res_dir, 'values', 'attrs.xml')
                _extra = (['--attrs', _app_attrs,
                           '--fw-ids', os.path.join(SCRIPTS_DIR, 'framework_attrids.txt')]
                          if os.path.exists(_app_attrs) else [])
                _gen_rh(out_apk, self.aapt2_path, self.namespace, self.rh_path,
                        extra_args=_extra, what="(app)")
            self._app_manifest_bin = manifest_bin
            # All res/ files of the linked apk (not just the XMLs): the walk's
            # resource-identity dedup needs to see PNG/other variants too —
            # aapt2's version collapsing / density adjudication may satisfy a
            # resource with a different file than the source tree spells.
            apk_res_files = {name for name in
                             zipfile.ZipFile(out_apk).namelist()
                             if name.startswith("res/")}
            # Compiled 9-patch payloads for the walk's shim (bytes, not names).
            _nine_bytes = {name: data for name, data in
                           ((n, zipfile.ZipFile(out_apk).read(n)) for n in apk_res_files
                            if n.endswith(".9.png"))}
            return result, arsc, apk_res_files, _nine_bytes
        except Exception as e:
            if isinstance(e, SystemExit):
                raise          # Aapt2Error / explicit exits carry their own message
            # NO text-XML fallback: a pak without an arsc resolves no ids at
            # runtime (every inflate of a compiled layout dies far from the
            # cause). Fail the build here instead.
            raise SystemExit("pakbuilder: aapt2 compile failed — refusing to emit a "
                             "text-XML pak (no arsc => no ids at runtime). %s" % e)
        # No cleanup: the work dir stays in the out tree for inspection.

    # ----- packaging: one walk, XML deflated / binaries stored -----
    def _newest_input_mtime(self):
        """Newest mtime over every build input: the res tree, the SDK res tree
        (recursive — a directory-level mtime misses in-place content updates,
        which once kept a stale framework arsc while the attr-id tables
        drifted), overlay dirs, and the filter json (same staleness class).
        ~5k stats is tens of milliseconds; correctness is worth it."""
        newest = 0
        for path in ([self.res_dir, self.sdk_res] + list(self.overlay_dirs or [])):
            if path and os.path.isdir(path):
                for root, _dirs, files in os.walk(path):
                    for f in files:
                        m = os.path.getmtime(os.path.join(root, f))
                        if m > newest: newest = m
        if self.sdk_filter and os.path.exists(self.sdk_filter):
            m = os.path.getmtime(self.sdk_filter)
            if m > newest: newest = m
        # Content-determining scripts: the tzdata column trim rides this
        # script + tzbuilder, so a trim/mapping fix must invalidate the
        # up-to-date skip (same staleness class as the filter json).
        import tzbuilder as _tzb
        for script in (os.path.abspath(__file__),
                       os.path.abspath(_tzb.__file__)):
            if os.path.exists(script):
                m = os.path.getmtime(script)
                if m > newest: newest = m
        return newest

    def build(self):
        # Skip rebuild if pak exists and is newer than all inputs. R.h presence
        # is required too: it is produced during a real rebuild.
        if os.path.exists(self.pak_path):
            pak_mtime = os.path.getmtime(self.pak_path)
            newest = self._newest_input_mtime()
            if pak_mtime > newest and os.path.exists(self.rh_path):
                sys.stderr.write("pak up to date, skipping rebuild\n")
                return
        # widgetex shared-lib mode: build widgetex.pak (fixed-id 0x02, attrs only).
        if self.namespace == "widgetex":
            if self.overlay_dirs:
                sys.exit("widgetex.pak (attrs-only shared lib) does not support --overlay")
            _retry(self._compile_shared_lib, "widgetex shared-lib compile")
            return
        # SDK mode: build complete framework from SDK data/res/ via aapt2 -x.
        sdk_data = _retry(self._compile_sdk_res, "SDK-res compile") if self.use_sdk else {}
        # aapt2 renames qualifier-less density dirs with the -v4 suffix
        # (drawable-nodpi/ -> drawable-nodpi-v4/), and the sdk keys carry the
        # apk's 'res/' prefix while the staged walk compares source-tree names
        # (no 'res/'); normalize both away or every such file ships twice
        # (binary + text).
        _sdk_rel_norm = set()
        for _rel in sdk_data:
            _body = _rel[4:] if _rel.startswith("res/") else _rel
            _sdk_rel_norm.add(_body)
            _head, _sep, _tail = _body.partition('/')
            if _sep and '-v' in _head:
                _sdk_rel_norm.add(_head.split('-v')[0] + '/' + _tail)

        # App mode: compile the app own res/ via aapt2. Skip when use_sdk:
        # cdroid.pak res IS the framework res (already built -x; app link on it
        # collides 0x01 vs 0x7f — "package already has ID").
        binary_xmls, app_arsc, app_apk_files, _app_nine = \
            _retry(self._compile_aapt2, "app aapt2 compile") \
            if not self.use_sdk else ({}, None, set(), {})

        # aapt2 9-patch shim: lift the link output's compiled .9 entries
        # (npTc offset-normalized, re-bundled as cdNp). The walk prefers
        # these over the Pillow producer; missing entries fall back.
        _nine_entries = {}
        _nine_entries.update(_nine_entries_from_apk(sdk_data))
        _nine_entries.update(_nine_entries_from_apk(_app_nine))
        if _nine_entries:
            sys.stderr.write("9patch: %d aapt2-compiled entries (verbatim)\n"
                             % len(_nine_entries))

        # App-mode counterpart of _sdk_rel_norm: app BINARIES ship from the
        # source-tree walk (only XML + arsc are taken from the apk), so the
        # walk needs the emitted-path set to tell an adjudicated-away variant
        # (skip it — the arsc points at a different one) from the survivor
        # (must still ship).
        _emitted_norm = set(_sdk_rel_norm)
        for _rel in app_apk_files:
            _body = _rel[4:] if _rel.startswith("res/") else _rel
            _emitted_norm.add(_body)
            _head, _sep, _tail = _body.partition('/')
            if _sep and '-v' in _head:
                _emitted_norm.add(_head.split('-v')[0] + '/' + _tail)

        # Identity set of everything aapt2 emitted: ("drawable", "stem") for
        # ANY variant path — the walk drops text copies aapt2 adjudicated away
        # (minSdk collapse, --preferred-density sibling wins).
        _apk_identity = set()
        for _rel in list(sdk_data) + list(app_apk_files):
            _body = _rel[4:] if _rel.startswith("res/") else _rel
            _head, _sep, _tail = _body.partition('/')
            if not _sep:
                continue
            _stem = _res_stem(_tail, _RES_EXTS)
            _apk_identity.add((_head.split('-')[0], _stem))
        # Index binaries by (base-type, stem, trailing -vN stripped): aapt2
        # emits version-suffixed names (vector -> drawable-v21, -v13/-v4) while
        # the walk probes source names — exact-key probes missed and shipped
        # resources as neither binary nor text (deskclock vector icons).
        _binary_by_id = {}
        for _k in binary_xmls:
            _body = _k[4:] if _k.startswith("res/") else _k   # keys are apk 'res/'-prefixed
            _kh, _ks, _kt = _body.partition('/')
            if not _ks:
                continue
            _kstem = _kt
            if _kstem.endswith(".xml"):
                _kstem = _kstem[:-4]
            # Identity keeps the qualifiers (layout vs layout-w320dp-h320dp are
            # DIFFERENT resources sharing a stem) and strips only the TRAILING
            # version floor aapt2 appended (-v4/-v13/-v21): emitted
            # layout-w320dp-h320dp-v13 maps back to source layout-w320dp-h320dp.
            _khead = re.sub(r'-v\d+$', '', _kh)
            _binary_by_id.setdefault((_khead, _kstem), _k)
        _binary_shipped = set()
        # hyph walk-time keep-set: app-mode walks the SOURCE tree where staged
        # deletion cannot reach — same rule as staging ("und" always kept).
        _hyph_keep = None
        if self._filter_keep()[1]:
            _hyph_keep = set(self._norm_locale(l).split("-")[0]
                             for l in self._filter_keep()[1]) | {"und"}
        # Orientation keep-set, same walk-time story: an app-mode walk reads
        # the SOURCE tree, so staged dir deletion alone would let unkept
        # land/port variants back in as arsc-unreferenced dead entries.
        _orient_keep = None
        _orts = self._filter_keep()[2]
        if _orts:
            _orient_keep = set(o.lower() for o in _orts)

        # Atomic pak publication: write to a sibling temp file and publish via
        # _atomic_replace (see its docstring for the MAP_SHARED/SIGBUS
        # rationale — in-place truncation is NOT an option).
        _pak_tmp = self.pak_path + ".tmp"
        with zipfile.ZipFile(_pak_tmp, "w") as zf:
            # SDK framework: binary AXML + arsc + drawables; values/ skipped
            # (arsc is the truth; duplicate text entries corrupt libzip local-
            # header offsets — e.g. the 47MB arsc).
            for rel, data in sorted(sdk_data.items()):
                if rel.startswith("values/"):
                    continue
                # resources.arsc rides in sdk_data (framework -x output): the
                # AM2 runtime mmaps it — STORED per AOSP aapt2, zero-copy view.
                if rel == "resources.arsc":
                    zf.writestr(rel, data, zipfile.ZIP_STORED)
                    continue
                zf.writestr(rel, data, zipfile.ZIP_DEFLATED)
            # App's own resources.arsc (multi-package: resolved by Assets
            # alongside the framework arsc; lets app @string/@color refs work).
            # STORED per AOSP aapt2 (see the framework arsc note above).
            if app_arsc:
                zf.writestr("resources.arsc", app_arsc, zipfile.ZIP_STORED)
            if self._app_manifest_bin:
                zf.writestr("AndroidManifest.xml", self._app_manifest_bin, zipfile.ZIP_DEFLATED)
            # Walk the res tree for files NOT already provided by SDK. In SDK
            # mode walk the STAGED copy (= sdk_res + scrubs + overlay) so text
            # entries (color/*.xml) reflect the overlay; without one the output
            # is identical (staging is a copytree of the same tree, and the
            # scrubs only touch values/, which is skipped below).
            walk_dir = self.res_dir
            if self.use_sdk and self._sdk_staged_res:
                walk_dir = self._sdk_staged_res
            _n_values = _n_hyph = _n_orient = _n_sdkskip = _n_deadwt = 0
            _bin_exts_all = self._bin_exts()
            for root, dirs, files in os.walk(walk_dir):
                dirs.sort(); files.sort()
                for f in files:
                    p = os.path.join(root, f)
                    rel = os.path.relpath(p, walk_dir).replace(os.sep, "/")
                    if rel in _BUILD_INPUT_EXEMPT:
                        # Build inputs stashed in the res tree (the in-tree
                        # android.jar lives at src/gui/res root); the runtime
                        # never packs or opens them — silence, not an event.
                        continue
                    if _is_nonascii(f):
                        self.skip.record("walk", "WARN", rel,
                                         "non-ASCII resource name — current aapt2"
                                         " accepts it, newer aapt2 versions reject")
                    _legacy = _legacy_strings_convention(rel, p)
                    if _legacy:
                        self.skip.record("staging", "WARN", rel, _legacy)
                    if rel == "AndroidManifest.xml":
                        # The compiled binary manifest is written separately
                        # (from the aapt2 link output); skip the text source.
                        continue
                    # Root hyph-<lang>*.hyb follow the locale filter (see the
                    # _hyph_keep note above — walk-time, both modes).
                    if (_hyph_keep is not None and rel.startswith("hyph-")
                            and rel.endswith(".hyb")
                            and self._locale_lang(rel[len("hyph-"):-len(".hyb")])
                                not in _hyph_keep):
                        _n_hyph += 1
                        continue
                    # land/port variants follow the orientation filter (same
                    # walk-time note; harmless no-op in SDK mode, where the
                    # staged tree was already dropped).
                    if _orient_keep is not None and "/" in rel:
                        _oh = rel.split("/")[0]
                        if "-" in _oh and any(
                                q in ("land", "port") and q not in _orient_keep
                                for q in _oh.split("-")[1:]):
                            _n_orient += 1
                            continue
                    # values/ (dimen/string/style/attrs/...) resolve from the
                    # arsc — skip the text copies (also avoids text parse bugs,
                    # e.g. values-ko XmlPullParser multi-byte errors). Text-XML
                    # mode is retired; every build has an arsc.
                    if rel.startswith("values/") or rel.startswith("values-"):
                        _n_values += 1
                        continue
                    if self.use_sdk and rel in _sdk_rel_norm:
                        # SDK binary replaces layout/drawable/color (inflation
                        # targets; the text-cache loadKeyValues consumer that
                        # needed text color/ files is retired).
                        if not rel.startswith("values/"):
                            _n_sdkskip += 1
                            continue
                    # Adjudicated-away variant: aapt2 shipped a DIFFERENT one
                    # (density/version collapse) and the arsc points there —
                    # this copy is dead weight (once 1.6MB of hdpi PNGs).
                    if _apk_identity and rel not in _emitted_norm:
                        _bh, _bs, _bt = rel.partition('/')
                        _bstem = _res_stem(f, _BIN_RES_EXTS)   # 4-tuple on purpose (see constants)
                        if _bs and (_bh.split('-')[0], _bstem) in _apk_identity:
                            _n_deadwt += 1
                            continue
                    # Unified res mode: subpath entries ship under "res/" (the
                    # apk layout both arscs describe — pakPathCandidates'
                    # re-prefixed variants bridge legacy no-res name-form
                    # callers); root-level files (fonts.xml &c) keep bare names.
                    zname = ("res/" + rel) if "/" in rel else rel
                    if f.endswith(".xml"):
                        if zname in binary_xmls:
                            # The staged res/ tree may carry the very variant an
                            # identity branch already shipped from the source walk.
                            if zname not in _binary_shipped:
                                zf.writestr(zname, binary_xmls[zname], zipfile.ZIP_DEFLATED)
                                _binary_shipped.add(zname)
                            continue
                        _rh, _rs, _rt = rel.partition('/')
                        _stem = f[:-4]
                        if _stem.endswith(".9"):
                            _stem = _stem[:-2]
                        # aapt2 emitted this resource under a VERSION-SUFFIXED
                        # variant (vector -> drawable-v21/, -v13/-v4 floors):
                        # ship the binary under its emitted name — what the arsc
                        # references — once, no matter how many source variants
                        # walk past (the later ones are dead text anyway).
                        _bid = (re.sub(r'-v\d+$', '', _rh), _stem) if _rs else None
                        _emitted = _binary_by_id.get(_bid) if _bid else None
                        if _emitted is not None and _emitted not in _binary_shipped:
                            zf.writestr(_emitted, binary_xmls[_emitted], zipfile.ZIP_DEFLATED)
                            _binary_shipped.add(_emitted)
                            continue
                        # No binary for THIS path — but aapt2 emitted some other
                        # variant of the resource (version collapse, density
                        # adjudication)? The arsc points at that variant, so this
                        # text copy is dead weight; do not ship it.
                        if _rs and _bid in _apk_identity:
                            continue
                        # aapt2 didn't compile this xml (unrecognized dir) and
                        # no binary covers it — text shipping is retired (the
                        # runtime text consumers are gone). Drop with an event.
                        self.skip.record("walk", "DROP", rel,
                                         "not compiled by aapt2 and text-XML"
                                         " shipping is retired")
                    elif f.endswith(".9.png"):               # MUST precede the .png branch
                        arc = zname[:-6] + ".png"            # foo.9.png -> foo.png
                        entry = _nine_entries.get(rel)
                        if entry is None:
                            sys.exit("9patch: %s has no aapt2-compiled entry in"
                                     " the link output (the Pillow producer is"
                                     " retired; every .9 source must compile)"
                                     % rel)
                        zf.writestr(arc, entry, zipfile.ZIP_DEFLATED)
                    elif rel.split("/")[0].split("-")[0] == "raw":
                        # res/raw[-qual]* ships verbatim regardless of extension
                        # (AOSP raw resources are arbitrary files: .txt/.json/...);
                        # the extension walk below would drop them while the arsc
                        # still names them — openRawResource returns null at runtime.
                        zf.writestr(zname, open(p, "rb").read(), zipfile.ZIP_STORED)
                    elif f.endswith(_bin_exts_all):
                        # Already-compressed media (png/jpg/webp/fonts):
                        # DEFLATE wins nothing and costs a full inflate per
                        # open. STORED (the AOSP pre-30 resource profile for
                        # these) lets the zero-copy reader hand decoders a
                        # view straight into the mapped pak.
                        zf.writestr(zname, open(p, "rb").read(), zipfile.ZIP_STORED)
                    else:
                        # unknown extension: NOT shipped (used to be a silent
                        # skip) — manifest event with the remedy.
                        _ext = f[f.rfind("."):] if "." in f else "(no extension)"
                        self.skip.record("walk", "DROP", rel,
                                         "unknown extension %s (not in BIN_EXTS;"
                                         " res/raw[-qual]*/ ships any extension"
                                         " — move it there, or use bin_exts)" % _ext)
            for _cat, _n, _what in (
                    ("values", _n_values, "values*/ text copies skipped (arsc is the truth)"),
                    ("filter", _n_hyph, "unkept hyph-*.hyb dropped at walk time"),
                    ("filter", _n_orient, "unkept land/port variants dropped at walk time"),
                    ("sdk-dup", _n_sdkskip, "source files superseded by the SDK binary"),
                    ("dead-weight", _n_deadwt, "adjudicated-away variants dropped (arsc points at a different one)")):
                if _n:
                    self.skip.count(_cat, _n, _what)
        _atomic_replace(_pak_tmp, self.pak_path)
        _ver = _aapt2_version(self.aapt2_path)
        self.skip.render("namespace=%s  aapt2=%s  filter=%s"
                         % (self.namespace,
                            _ver if _ver else "unknown",
                            self.sdk_filter or "(none)"))


def build_shared_lib_pak(res_dir, pak_path, rh_path, namespace,
                         aapt2_path, framework_apk, package_id="0x03"):
    """Build a plugin shared-library pak at a FIXED package id (the multi-pak
    recipe: framework 0x01 / widgetEx 0x02 / plugins 0x03+ / app 0x7f — the
    runtime ResTable dedups by id, first addPackage wins). Same output shape as
    the widgetex.pak builder plus compiled binary XMLs and an R.h: aapt2
    compile+link --package-id N --allow-reserved-package-id against the -I
    framework apk, then pack res/** + resources.arsc (manifest is build-time
    only). Used by plugin libraries (e.g. app keyboards) via the
    `pakbuilder.py --shared-lib` CLI so no per-app copy of this recipe exists.
    Returns True on success."""
    tmpdir = os.path.join(os.path.dirname(os.path.abspath(pak_path)),
                          os.path.splitext(os.path.basename(pak_path))[0] + "_pakbuild")
    # Same scratch-dir serialization as PakBuilder._workdir: an overlapping
    # plugin-pak run must not wipe this one's staging copy.
    _scratch_lock = _ScratchLock(tmpdir)
    _scratch_lock.acquire()
    if os.path.exists(tmpdir):
        shutil.rmtree(tmpdir)
    os.makedirs(tmpdir)
    tmpres = os.path.join(tmpdir, "res")
    shutil.copytree(res_dir, tmpres)
    # Drop stale idgen-era ID.xml (aapt2 rejects its CDROID-specific <id> format).
    _idxml = os.path.join(tmpres, "values", "ID.xml")
    if os.path.exists(_idxml):
        os.remove(_idxml)

    compiled = os.path.join(tmpdir, "compiled.zip")
    _run_aapt2(aapt2_path, ["compile", "--dir", tmpres, "-o", compiled],
               "shared-lib compile (%s)" % namespace,
               "refusing to fall back (a broken plugin pak breaks its host app).")

    # Synthesized manifest: package name must be dotted (aapt2 rule) and
    # minSdk keeps aapt2 from version-splitting into drawable-v1/ layout-v17/…
    package = namespace if "." in namespace else "cdroid." + namespace
    mpath = os.path.join(tmpdir, "AndroidManifest.xml")
    with open(mpath, "w") as fh:
        fh.write(_synth_manifest_text(package, trailing_nl=True))

    out_apk = os.path.join(tmpdir, "out.apk")
    _run_aapt2(aapt2_path, ["link",
                            "--package-id", package_id, "--allow-reserved-package-id",
                            "-I", framework_apk, "--manifest", mpath,
                            "-o", out_apk, compiled],
               "shared-lib link (%s)" % namespace,
               "refusing to fall back (a broken plugin pak breaks its host app).")

    with zipfile.ZipFile(out_apk) as zf:
        names = zf.namelist()
        if "resources.arsc" not in names:
            raise SystemExit("pakbuilder: shared-lib link produced no"
                             " resources.arsc (%s)" % namespace)
        _pak_tmp = pak_path + ".tmp"   # atomic publish (_atomic_replace rationale)
        with zipfile.ZipFile(_pak_tmp, "w") as out:
            for name in names:
                if name == "resources.arsc" or not name.startswith("res/"):
                    continue
                out.writestr(name[4:], zf.read(name), zipfile.ZIP_DEFLATED)
            # resources.arsc STORED like every other pak (AOSP policy: the AM2
            # runtime mmaps it zero-copy) — was DEFLATED here, the one
            # tolerated inconsistency, unified by explicit decision.
            out.writestr("resources.arsc", zf.read("resources.arsc"), zipfile.ZIP_STORED)
    _atomic_replace(_pak_tmp, pak_path)
    sys.stderr.write("%s: built shared-lib pak at package id %s\n" % (namespace, package_id))

    if rh_path:
        _r = _gen_rh(out_apk, aapt2_path, namespace, rh_path,
                     what="(%s)" % namespace)
        if _r.returncode != 0:
            return False
    return True


def _main_shared_lib(argv):
    """CLI: pakbuilder.py --shared-lib <res_dir> <pak> [<rh>]
    --namespace X [--package-id 0x03] --aapt2 P -I <framework.apk>"""
    positional, opts = [], {"package_id": "0x03", "aapt2": None, "I": None,
                            "namespace": None}
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--namespace":
            opts["namespace"] = argv[i + 1]; i += 2
        elif a == "--package-id":
            opts["package_id"] = argv[i + 1]; i += 2
        elif a == "--aapt2":
            opts["aapt2"] = argv[i + 1]; i += 2
        elif a in ("-I", "--framework-apk"):
            opts["I"] = argv[i + 1]; i += 2
        elif a == "--bin-exts":
            # Recognized so it can't fall into a positional slot, but a no-op
            # here: shared-lib paks ship every res file of the linked apk.
            sys.stderr.write("pakbuilder: note: --bin-exts has no effect on"
                             " --shared-lib paks (all apk res files ship)\n")
            i += 2
        else:
            positional.append(a); i += 1
    if len(positional) < 2 or not opts["namespace"] or not opts["aapt2"] or not opts["I"]:
        sys.exit("usage: pakbuilder.py --shared-lib <res_dir> <pak> [<rh>] "
                 "--namespace X [--package-id 0x03] --aapt2 P -I <framework.apk>")
    ok = build_shared_lib_pak(positional[0], positional[1],
                              positional[2] if len(positional) > 2 else None,
                              opts["namespace"], opts["aapt2"], opts["I"],
                              opts["package_id"])
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--shared-lib":
        _main_shared_lib(sys.argv[2:])
    if len(sys.argv) < 5:
        sys.exit("Usage: " + _USAGE +
                 "\n       (text-XML mode — 4 args only — is retired: aapt2 is required)")
    # Pull --widgetex-apk / --framework-apk-out <path> out of argv first: they are
    # flags so they never collide with the positional sdk_res/filter slots.
    args = sys.argv[1:]
    wxapk = None
    if "--widgetex-apk" in args:
        i = args.index("--widgetex-apk")
        wxapk = args[i + 1] if i + 1 < len(args) else None
        args = args[:i] + args[i + 2:]
    # --emit-shared-apk (flag, no value): this build IS the shared widgetex
    # pak — keep the aapt2 intermediate apk beside the pak for app -I
    # linking. Absent on filtered private per-app copies.
    emit_shared_apk = "--emit-shared-apk" in args
    if emit_shared_apk:
        args = [a for a in args if a != "--emit-shared-apk"]
    fwout = None
    if "--framework-apk-out" in args:
        i = args.index("--framework-apk-out")
        fwout = args[i + 1] if i + 1 < len(args) else None
        args = args[:i] + args[i + 2:]
    # --filter <json>: densities/locales keep-list. Same role as the positional
    # [filter.json] slot, but reachable from app-mode calls whose positional
    # slots are taken by (aapt2, framework.apk). Named wins if both given.
    nflt = None
    if "--filter" in args:
        i = args.index("--filter")
        if i + 1 >= len(args):
            sys.exit("--filter requires a json argument")
        nflt = args[i + 1]
        args = args[:i] + args[i + 2:]
    # --overlay <dir> may repeat; applied in order, later dirs win.
    overlays = []
    while "--overlay" in args:
        i = args.index("--overlay")
        if i + 1 >= len(args):
            sys.exit("--overlay requires a directory argument")
        overlays.append(args[i + 1])
        args = args[:i] + args[i + 2:]
    # --bin-exts <.ext>[,...] may repeat: extra verbatim (STORED) extensions
    # for user-defined resources; additive with BIN_EXTS and the filter
    # json's "bin_exts" key.
    bin_exts = []
    while "--bin-exts" in args:
        i = args.index("--bin-exts")
        if i + 1 >= len(args):
            sys.exit("--bin-exts requires an extension argument (e.g. --bin-exts .riv)")
        bin_exts.extend(e.strip() for e in args[i + 1].split(",") if e.strip())
        args = args[:i] + args[i + 2:]
    # --shared-res-mode link|merge: how shared resource libs reach the app
    # pak (default link; merge = bundle the library trees into the app arsc).
    srm = "link"
    if "--shared-res-mode" in args:
        i = args.index("--shared-res-mode")
        if i + 1 >= len(args):
            sys.exit("--shared-res-mode requires 'link' or 'merge'")
        srm = args[i + 1]
        args = args[:i] + args[i + 2:]
    # --auto-locales: derive the locales keep-list from values-<locale> dirs
    # (see PakBuilder.__init__). Composable with --filter, whose
    # densities/orientations axes still apply. --auto-locales-from <dir>
    # derives from that tree instead (the requesting app's res dir when
    # trimming a private framework pak — implying --auto-locales).
    auto_locales = "--auto-locales" in args
    if auto_locales:
        args = [a for a in args if a != "--auto-locales"]
    auto_locales_from = None
    if "--auto-locales-from" in args:
        i = args.index("--auto-locales-from")
        if i + 1 >= len(args):
            sys.exit("--auto-locales-from requires a res dir argument")
        auto_locales_from = args[i + 1]
        auto_locales = True
        args = args[:i] + args[i + 2:]
    aapt2 = args[4] if len(args) > 4 else None
    if aapt2 and aapt2.endswith(".json"):
        sys.exit("argument 5 (%s) looks like a filter json but sits in the"
                 " aapt2 slot — a filter passed positionally is silently"
                 " ignored there. Use: pakbuilder.py <ns> <res> <pak> <rh>"
                 " <aapt2> ... <sdk_res> <filter.json>, or --filter <json>"
                 % aapt2)
    ajar  = args[5] if len(args) > 5 else None
    sres  = args[6] if len(args) > 6 else None
    sflt  = args[7] if len(args) > 7 else None
    pb = PakBuilder(*args[0:4], aapt2_path=aapt2, android_jar=ajar, sdk_res=sres,
                    sdk_filter=nflt or sflt, widgetex_apk=wxapk, framework_apk_out=fwout,
                    overlay_dirs=overlays, extra_bin_exts=bin_exts,
                    shared_res_mode=srm, emit_shared_apk=emit_shared_apk,
                    auto_locales=auto_locales, auto_locales_from=auto_locales_from)
    pb.build()
