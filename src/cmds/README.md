# src/cmds — device-side package tools (the `frameworks/base/cmds` role)

`pm` and `am` turn a CDROID target into something `adb install`-able: paks
carry the app binary (`bin/<exe>` slot), `pm` installs/registers them, `am`
launches them.

## Bundle build

CreatePAK no longer embeds executables (the EMBED_EXE option was removed —
it rewrote the pak on every relink, and desktop builds never shipped the
bundle). Assemble the installable bundle by appending the exe to the
resource pak; `pm` reads the same `bin/<exe>` slot as before:

```sh
cd <out>/apps/myapp
mkdir -p bin && cp myapp bin/
zip myapp.pak bin/myapp
```

The distributable single file is `<out>/apps/myapp/myapp.pak`.

## pm

```
pm install [-r] <app.pak>            # -r = replace/upgrade (versionCode guard)
pm install-create [-r] ...           # staged session (modern adb install)
pm install-write <id> <name> (-|f)   # stream the pak into the session
pm install-commit <id>               # apply; install-abandon <id> drops it
pm uninstall <package>
pm list packages [-f]                # AOSP output format
pm path <package>
```

Data root: `$CDROID_DATA_DIR` (default `/data`); registry at
`<root>/system/packages.xml`, installs at `<root>/app/<pkg>-<serial>/`
holding `<exe>` + `<exe>.pak` side by side — exactly what `App` probes in its
own directory, so installed apps run with zero runtime changes.

## am

```
am start [-n] <pkg>[/.Activity]      # fork + detach (adb shell friendly)
am start --exec <pkg>                # replace THIS process with the app
am force-stop <pkg>
am broadcast [-n <cmp>] [-a <act>] [--es k v]
                                     # reports AOSP completion; no receiver
                                     # runtime exists (ARTEMIS token push)
```

`pm install` also accepts APK-shaped payloads with no `bin/` entry (real
Android APKs such as ARTEMIS's accessibility helper): the artifact stages as
`base.apk` and the registry entry carries no exe — bookkeeping for
`dumpsys package`, launchable by nobody.

## The ARTEMIS liars: settings / svc / wm / dumpsys / getprop

[ARTEMIS](https://github.com/google/artemis) drives Android devices over
plain adb shell commands, so a CDROID target answers the same commands with
the same output shapes and the agent works unmodified:

| tool | role | notes |
|---|---|---|
| `settings` | `android.provider.Settings` CLI | store: `<root>/system/settings.conf` (header-only `cmds/settingsstore.h`, shared with svc) |
| `svc` | power/usb policy | `svc power stayon` lands in the store; everything else no-ops |
| `wm` | window manager | `size` reads /dev/fb0 → `$SCREEN_SIZE`; `dismiss-keyguard` = instant success (no keyguard exists) |
| `dumpsys` | service dumper | `trust` → `deviceLocked=false`; `package` → registry (grep `versionCode=`); `power` → `mStayOn=`; `window`/`activity activities` → foreground resolved by /proc scan (am's own cmdline match) |
| `getprop` | property service | Android-coherent ro.* (SDK 28, matching `Build::VERSION::SDK_INT`); `sys.boot_completed=1` |

The heavy half of the ARTEMIS integration — the a11y helper protocol
(HTTP on 127.0.0.1:18888 behind `adb forward`, `/snapshot` + `/action`) —
lives in-process in the GUI app (see `src/gui/app/`), not here: the semantic
tree and gesture dispatch only exist inside the process that owns the View
hierarchy.

## screencap / input — the argv fallback pair

Parallel doors onto the same data the helper serves, but **app-independent**
(a diagnostic screencap is most useful exactly when the app is hung):

```
screencap [-p] [file.png]
```
Capture order: `/dev/fb0` present → **cdgraph** (`GFXInit` +
`GFXCreateSurface(dispid 0, hw)` + `GFXLockSurface`, linked against the same
tvhal the app builds with — the fb-family production path); else **DRM** KMS
plane walk + dumb-buffer mmap of the scanout (backends where a second
process cannot see the app's memory through cdgraph); else **$DISPLAY**
root-window XGetImage (dev hosts). PNG via cairo's C API.

```
input tap <x> <y> | swipe <x1> <y1> <x2> <y2> [ms] | keyevent <code|NAME> | text <s>
```
Injection rides the kernel/device path the app already watches: **uinput**
on boards (root) — the framework's own `VirtualTouchscreen`/`VirtualKeyboard`
(AOSP keycode table + MT protocol compiled in; InputEventSource's inotify
watch picks the new device up live) — or **XTEST** on `$DISPLAY` (the xlib
backend translates X events into the same in-process inject pipe; one Xvfb
per app gives multi-app isolation for free via `DISPLAY`).

## Boot / auto-start recipes

CDROID is a single-foreground-GUI-process model (one process holds the drm
master + evdev), so "launch supervision" is serial scheduling, and the system
init already ships a supervisor. Prefer borrowing it over running a new daemon:

**busybox init (buildroot)** — `/etc/inittab`:

```
::sysinit:/usr/bin/pm install -r /usr/share/cdroid/apps/mypkg.pak
::respawn:/usr/bin/am start --exec cdroid.myapp
```

The respawn line gives persistent-app restart (crash → relaunch) and
Home-return (exit → relaunch) in one line; `--exec` makes the app BE the
respawned process (no fork, exit status propagates).

**systemd** — `/etc/systemd/system/cdroid-app.service`:

```
[Unit]
Description=CDROID foreground app
After=systemd-modules-load.service

[Service]
ExecStart=/usr/bin/am start --exec cdroid.myapp
Restart=always
RestartSec=1

[Install]
WantedBy=multi-user.target
```

## adb

TCP adbd comes from the buildroot package (Target packages → Development
tools → `android-tools`, enable `adbd`); without a USB transport it falls
back to listening on :5555. Then from the host:

```
adb connect <device-ip>:5555
adb install myapp.pak          # goes through pm install-create/-write/-commit
adb shell am start cdroid.myapp
```

`touch /var/usb-debugging-enabled` if your adbd build checks the flag.
