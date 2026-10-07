// Port of AOSP frameworks/base/libs/androidfw/AssetManager.cpp.
//
// Provide access to read-only assets. Logic translated verbatim from the AOSP
// legacy AssetManager file half; the table half is AssetManager2 (see header);
// adaptations (all internal) called out inline:
//   - SharedZip/ZipSet/ZipFileRO -> RETIRED with the AM2 switch: the file half
//     delegates to each path's ApkAssets AssetsProvider (the engine's
//     ZeroCopyZip) — STORED entries hand out a zero-copy mmap window,
//     DEFLATED an owned inflate buffer (the android-36 open → AM2::Open →
//     AssetsProvider layering).
//   - idmap/RRO/overlay   -> trimmed (stubs return false).
//   - Mutex/AutoMutex     -> dropped (single-threaded UI resource access).

#define LOG_TAG "asset"

#include <content/assetmanager.h>
#include <content/androidfw/resourcetypes.h>   // pakPathCandidates (res/-prefix bridging)
#include <text/textutils.h>                    // utf16_utf8 (getResourceName)

#include <porting/cdlog.h>

#include <algorithm>
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <memory>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

using namespace cdroid;

static const bool kIsDebug = false;

static const char* kAssetsRoot = "assets";
static const char* kSystemAssets = "framework/framework-res.apk";

static int32_t gAmCount = 0;

const char* AssetManager::RESOURCES_FILENAME = "resources.arsc";
const char* AssetManager::IDMAP_BIN = "/system/bin/idmap";
const char* AssetManager::VENDOR_OVERLAY_DIR = "/vendor/overlay";
const char* AssetManager::SYSTEM_RESOURCES_PATH = "framework/framework-res.apk";

// ===========================================================================
// asset_path
// ===========================================================================
// Plain value type (see the header note): the libzip handle cache below owns
// the handles, so copies of an asset_path share nothing dangling.

// ===========================================================================
// AssetManager
// ===========================================================================

// static
int32_t AssetManager::getGlobalCount() {
    return gAmCount;
}

AssetManager::AssetManager() {
    gAmCount++;
    mAm2.reset(new AssetManager2());
    LOGI_IF(kIsDebug, "Creating AssetManager %p #%d", this, gAmCount);
}

AssetManager::~AssetManager() {
    gAmCount--;
    LOGI_IF(kIsDebug, "Destroying AssetManager %p #%d", this, gAmCount);

    for (size_t i = 0; i < mAssetPaths.size(); i++) {
        if (mAssetPaths[i].rawFd >= 0) {
            // getZipFile opens by path and never adopts this fd (the old
            // zip == nullptr guard mirrored AOSP's SharedZip(fd) takeover,
            // which this port never does), so it always stays ours to close.
            close(mAssetPaths[i].rawFd);
        }
    }
}

bool AssetManager::addAssetPath(const std::string& path, int32_t* cookie,
                                bool appAsLib, bool isSystemAsset) {
    asset_path ap;

    std::string realPath(path);
    ap.type = ::getFileType(realPath.c_str());
    if (ap.type == ::kFileTypeRegular) {
        ap.path = realPath;
    } else {
        ap.path = path;
        ap.type = ::getFileType(path.c_str());
        if (ap.type != ::kFileTypeDirectory && ap.type != ::kFileTypeRegular) {
            LOGW("Asset path %s is neither a directory nor file (type=%d).", path.c_str(), (int)ap.type);
            return false;
        }
    }

    // Skip if we already have it.
    for (size_t i = 0; i < mAssetPaths.size(); i++) {
        if (mAssetPaths[i].path == ap.path) {
            if (cookie) *cookie = mAssetPaths[i].cookie;
            return true;
        }
    }

    LOGV("In %p Asset %s path: %s", this,
          ap.type == ::kFileTypeDirectory ? "dir" : "zip", ap.path.c_str());

    ap.isSystemAsset = isSystemAsset;
    ap.modWhen = getFileModDate(ap.path.c_str());
    ap.cookie = (int32_t)(mAssetPaths.size() + 1);   // 1-based index
    mAssetPaths.push_back(ap);

    if (cookie) *cookie = mAssetPaths.back().cookie;

    // AM2: one immutable ApkAssets per pak path; the whole set commits
    // atomically, LAZILY, on the first table access (AOSP Java collects the
    // apkAssets list and calls nativeSetApkAssets once — per-add commits made
    // startup O(N²), every SetApkAssets rebuilding package groups and
    // flushing the bag caches).
    if (ap.type == ::kFileTypeRegular) {
        package_property_t flags = 0U;
        if (isSystemAsset) flags |= PROPERTY_SYSTEM;
        if (appAsLib) flags |= PROPERTY_DYNAMIC;   // LoadAsSharedLibrary semantics
        std::unique_ptr<ApkAssets> loaded = ApkAssets::Load(ap.path, flags);
        if (loaded != nullptr) {
            mApkAssets.push_back(std::move(loaded));
            mAssetPaths.back().apkAssets = mApkAssets.back().get();   // borrow (replaces AOSP asset_path::zip)
            mApkAssetsPending = true;
        } else {
            LOGW("addAssetPath: ApkAssets::Load(%s) failed (no table from this path)",
                 ap.path.c_str());
        }
    }
    return true;
}

// RRO overlays are not supported in CDROID; faithful stub.
bool AssetManager::addOverlayPath(const std::string& /*packagePath*/, int32_t* /*cookie*/) {
    return false;
}

// fd-based asset sources are not wired in CDROID; faithful stub.
bool AssetManager::addAssetFd(int /*fd*/, const std::string& /*debugPathName*/,
                              int32_t* /*cookie*/, bool /*appAsLib*/, bool /*assume_ownership*/) {
    return false;
}

bool AssetManager::addDefaultAssets() {
    const char* root = getenv("ANDROID_ROOT");
    if (root == nullptr) return false;   // CDROID has no ANDROID_ROOT; graceful no-op
    std::string path(root);
    path += "/";
    path += kSystemAssets;
    return addAssetPath(path, nullptr, false /* appAsLib */, true /* isSystemAsset */);
}

int32_t AssetManager::nextAssetPath(int32_t cookie) const {
    const size_t next = (size_t)cookie + 1;
    return next > mAssetPaths.size() ? -1 : (int32_t)next;
}

std::string AssetManager::getAssetPath(int32_t cookie) const {
    const size_t which = (size_t)cookie - 1;
    if (which < mAssetPaths.size()) return mAssetPaths[which].path;
    return std::string();
}

void AssetManager::setConfiguration(const ResTable_config& config, const char* locale) {
    // AOSP native setConfiguration: copy the config, then pack the optional
    // bcp47 locale string into it (setBcp47Locale) and push it to the table.
    mConfig = config;
    if (locale != nullptr) {
        mConfig.setBcp47Locale(locale);
    }
    updateResourceParams();
}

void AssetManager::getConfiguration(ResTable_config* outConfig) const {
    *outConfig = mConfig;
}

Asset* AssetManager::open(const char* fileName, AccessMode mode) {
    LOGI_IF(kIsDebug, "open(%s)", fileName);
    FATAL_IF(mAssetPaths.empty(), "No assets added to AssetManager");

    std::string assetName(kAssetsRoot);
    assetName += "/";
    assetName += fileName;

    // Search paths in reverse (later-added = lower priority, matches AOSP).
    for (size_t i = mAssetPaths.size(); i > 0; ) {
        --i;
        Asset* pAsset = openNonAssetInPath(assetName.c_str(), mode, mAssetPaths[i]);
        if (pAsset != nullptr) return pAsset;
    }
    return nullptr;
}

Asset* AssetManager::openNonAsset(const char* fileName, AccessMode mode, int32_t* outCookie) {
    FATAL_IF(mAssetPaths.empty(), "No assets added to AssetManager");

    for (size_t i = mAssetPaths.size(); i > 0; ) {
        --i;
        Asset* pAsset = openNonAssetInPath(fileName, mode, mAssetPaths[i]);
        if (pAsset != nullptr) {
            if (outCookie != nullptr) *outCookie = mAssetPaths[i].cookie;
            return pAsset;
        }
    }
    return nullptr;
}

Asset* AssetManager::openNonAsset(int32_t cookie, const char* fileName, AccessMode mode) {
    const size_t which = (size_t)cookie - 1;
    FATAL_IF(mAssetPaths.empty(), "No assets added to AssetManager");
    if (which < mAssetPaths.size()) {
        return openNonAssetInPath(fileName, mode, mAssetPaths[which]);
    }
    return nullptr;
}

::FileType AssetManager::getFileType(const char* fileName) {
    Asset* pAsset = open(fileName, Asset::ACCESS_STREAMING);
    bool exists = (pAsset != nullptr);
    delete pAsset;
    return exists ? ::kFileTypeRegular : ::kFileTypeNonexistent;
}

// Table half is AssetManager2 now (see header). The arsc is read through each
// path's ApkAssets (mmap'd; STORED entries are zero-copy) — there is no
// ResTable to append into and no borrowed-table injection seam.

void AssetManager::updateResourceParams() const {
    commitApkAssets();
    mAm2->SetConfiguration(mConfig);
}

// One atomic commit of the pending ApkAssets batch (see header): SetApkAssets
// rebuilds package groups, so the configuration is re-pushed after it.
void AssetManager::commitApkAssets() const {
    if (!mApkAssetsPending) return;
    std::vector<const ApkAssets*> commit;
    commit.reserve(mApkAssets.size());
    for (const auto& a : mApkAssets) commit.push_back(a.get());
    mAm2->SetApkAssets(std::move(commit));
    mAm2->SetConfiguration(mConfig);
    mPackageNames.clear();   // package set changed
    mApkAssetsPending = false;
}

// getIdentifier ladder (see header): the legacy ResTable face the resource
// layers were written against. GetResourceId's own fallbacks only fill empty
// parts of the name string, so the package retry sequence is explicit here.
int AssetManager::getIdentifier(const std::string& name, const std::string& type,
                                const std::string& package) const {
    commitApkAssets();
    // AOSP accepts the fully-qualified "package:type/name" in `name`; the
    // embedded segments WIN over the defType/defPackage arguments.
    std::string namePkg, nameType = type, rest = name;
    const size_t colon = rest.find(':');
    if (colon != std::string::npos) {
        namePkg = rest.substr(0, colon);
        rest = rest.substr(colon + 1);
    }
    // Strip a type prefix carried inside the name ("attr/foo" → "foo"): the
    // callers pass type separately (bind, don't copy, the common no-slash case).
    const size_t slash = rest.find('/');
    if (slash != std::string::npos) {
        const std::string embedded = rest.substr(0, slash);
        if (!embedded.empty()) nameType = embedded;   // "type/entry" name form
        rest = rest.substr(slash + 1);
    }
    const std::string& cleanName = rest;
    if (cleanName.empty()) return 0;
    if (!namePkg.empty()) {
        // The embedded package: try it directly (and its cdroid.-qualified
        // form), no other fallbacks — an explicit package pins the lookup.
        auto direct = mAm2->GetResourceId(namePkg + ":" + nameType + "/" + cleanName);
        if (direct.has_value()) return (int)*direct;
        direct = mAm2->GetResourceId("cdroid." + namePkg + ":" + nameType + "/" + cleanName);
        if (direct.has_value()) return (int)*direct;
        return 0;
    }
    const std::string& pkg = namePkg.empty() ? package : namePkg;

    if (!pkg.empty()) {
        auto id = mAm2->GetResourceId(pkg + ":" + nameType + "/" + cleanName);
        if (id.has_value()) return (int)*id;
        id = mAm2->GetResourceId("cdroid." + pkg + ":" + nameType + "/" + cleanName);
        if (id.has_value()) return (int)*id;
    }
    auto id = mAm2->GetResourceId("android:" + nameType + "/" + cleanName);
    if (id.has_value()) return (int)*id;

    // Any registered package (the legacy getIdentifier(name, type, "") tail).
    // Failed probes above are pure table lookups — re-running them against a
    // matching package name returns the same nullopt, so no skip bookkeeping.
    // mPackageNames caches the set (cleared on every ApkAssets commit).
    if (mPackageNames.empty()) {
        mAm2->ForEachPackage([&](const std::string& pname, uint8_t) {
            mPackageNames.push_back(pname);
            return true;
        });
    }
    for (const auto& p : mPackageNames) {
        auto anyId = mAm2->GetResourceId(p + ":" + nameType + "/" + cleanName);
        if (anyId.has_value()) return (int)*anyId;
    }
    return 0;
}

bool AssetManager::getResourceName(uint32_t id, std::string* pkg, std::string* type,
                                   std::string* key) const {
    commitApkAssets();
    auto name = mAm2->GetResourceName(id);
    if (!name.has_value()) return false;
    // Utf8 faces preferred; the pak pools are UTF-16, so the u16 variants are
    // the usual ones.
    if (pkg != nullptr) {
        if (name->package != nullptr) pkg->assign(name->package, name->package_len);
        else pkg->clear();
    }
    auto flatten = [](const char* s8, const char16_t* s16, size_t len, std::string* out) {
        if (s8 != nullptr) { out->assign(s8, len); return true; }
        if (s16 != nullptr) { *out = TextUtils::utf16_utf8((const uint16_t*)s16, len); return true; }
        return false;
    };
    std::string typeStr, keyStr;
    const bool haveType = flatten(name->type, name->type16, name->type_len, &typeStr);
    const bool haveKey = flatten(name->entry, name->entry16, name->entry_len, &keyStr);
    if (!haveType || !haveKey) return false;
    if (type != nullptr) *type = typeStr;
    if (key != nullptr) *key = keyStr;
    return true;
}

std::vector<std::string> AssetManager::getLocales() const
{
    commitApkAssets();
    // AOSP AssetManager.getLocales → AssetManager2::GetResourceLocales: the
    // distinct "xx-YY" configs across every registered asset path's arsc.
    const std::set<std::string> locs = mAm2->GetResourceLocales();
    return std::vector<std::string>(locs.begin(), locs.end());
}

// AOSP AssetManager.getNonSystemLocales (AssetManager.java:1543): the app-only
// subset, enumerated directly by the engine (the framework pak registers with
// PROPERTY_SYSTEM via App::addResource, so LoadedPackage::IsSystem() is the
// single definition of "system").
std::vector<std::string> AssetManager::getNonSystemLocales() const
{
    commitApkAssets();
    const std::set<std::string> locs =
            mAm2->GetResourceLocales(AssetManager2::LocaleSet::kNonSystemOnly);
    return std::vector<std::string>(locs.begin(), locs.end());
}

// CDROID extension (see header): the locales the SYSTEM packages carry,
// enumerated directly (AssetManager2::LocaleSet::kSystemOnly). The former
// all-minus-nonSystem set difference lost every locale that both a system and
// a non-system package ship — the shared widgetex.pak legitimately carries
// zh-rCN alongside the framework since the upstream-locale-res drop
// (ASSETS.locales regression, 2026-10-07).
std::vector<std::string> AssetManager::getSystemLocales() const
{
    commitApkAssets();
    const std::set<std::string> locs =
            mAm2->GetResourceLocales(AssetManager2::LocaleSet::kSystemOnly);
    return std::vector<std::string>(locs.begin(), locs.end());
}

bool AssetManager::isUpToDate() {
    for (const auto& ap : mAssetPaths) {
        if (ap.type != ::kFileTypeRegular) continue;
        // The provider tracks its pak's mtime (AOSP ApkAssets::IsUpToDate).
        if (ap.apkAssets == nullptr || !ap.apkAssets->IsUpToDate()) {
            return false;
        }
    }
    return true;
}

// Open a file by name within one asset path (directory or zip). Faithful to
// AOSP openNonAssetInPathLocked, minus the kExcludedAsset/.EXCLUDE sentinel.
Asset* AssetManager::openNonAssetInPath(const char* fileName, AccessMode mode, asset_path& ap) {
    LOGV("openNonAssetInPath: name=%s type=%d", fileName, (int)ap.type);

    if (ap.type == ::kFileTypeDirectory) {
        std::string path(ap.path);
        path += "/";
        path += fileName;

        Asset* pAsset = openAssetFromFile(path, mode);
        if (pAsset == nullptr) {
            path += ".gz";           // try again with ".gz"
            pAsset = openAssetFromFile(path, mode);
        }
        if (pAsset != nullptr) {
            LOGV("FOUND NA '%s' on disk", fileName);
            pAsset->setAssetSource(path);
        }
        return pAsset;
    }

    // Look inside the zip archive — through this path's ApkAssets provider
    // (the engine's own zip backend; the android-36 open → AM2::Open →
    // AssetsProvider layering).
    if (ap.apkAssets == nullptr) return nullptr;
    const AssetsProvider* provider = ap.apkAssets->GetAssetsProvider();

    std::unique_ptr<Asset> pAsset = provider->Open(fileName, mode);
    if (pAsset == nullptr) {
        // Unified res mode: pak entries carry the apk's "res/" prefix (older
        // paks don't) and AssetManager callers spell either form — probe the
        // path-candidate variants instead of failing the exact lookup, the
        // same bridging ResourcesImpl::openPakPath applies to arsc paths.
        std::vector<std::string> cands;
        pakPathCandidates(fileName, cands);
        for (const std::string& c : cands) {
            if (c == fileName) continue;
            pAsset = provider->Open(c, mode);
            if (pAsset != nullptr) break;
        }
        if (pAsset == nullptr) return nullptr;
    }

    LOGV("FOUND NA in Zip file for %s", fileName);
    pAsset->setAssetSource(createZipSourceName(ap.path, std::string(), std::string(fileName)));
    return pAsset.release();
}

std::string AssetManager::createZipSourceName(const std::string& zipFileName,
                                              const std::string& dirName,
                                              const std::string& fileName) {
    std::string sourceName = "zip:";
    sourceName += zipFileName;
    sourceName += ":";
    if (!dirName.empty()) { sourceName += dirName; sourceName += "/"; }
    sourceName += fileName;
    return sourceName;
}

std::string AssetManager::createPathName(const asset_path& ap, const char* rootDir) {
    std::string path(ap.path);
    if (rootDir != nullptr) { path += "/"; path += rootDir; }
    return path;
}

Asset* AssetManager::openAssetFromFile(const std::string& pathName, AccessMode mode) {
    // .gz suffix -> gzip-compressed; otherwise a plain file.
    if (pathName.size() >= 3 &&
        strcasecmp(pathName.c_str() + pathName.size() - 3, ".gz") == 0) {
        return Asset::createFromCompressedFile(pathName.c_str(), mode);
    }
    return Asset::createFromFile(pathName.c_str(), mode);
}

// ===========================================================================
// Directory listing (openDir / openNonAssetDir)
// ===========================================================================

AssetDir* AssetManager::openDir(const char* dirName) {
    FATAL_IF(mAssetPaths.empty(), "No assets added to AssetManager");
    assert(dirName != nullptr);

    AssetDir* pDir = new AssetDir;
    std::vector<AssetDir::FileInfo>* merged = new std::vector<AssetDir::FileInfo>;

    // Reverse priority order, zip archives first then loose files (matches AOSP).
    for (size_t i = mAssetPaths.size(); i > 0; ) {
        --i;
        asset_path& ap = mAssetPaths[i];
        if (ap.type == ::kFileTypeRegular) {
            scanAndMergeZip(merged, ap, kAssetsRoot, dirName);
        } else {
            scanAndMergeDir(merged, ap, kAssetsRoot, dirName);
        }
    }
    std::sort(merged->begin(), merged->end());
    pDir->setFileList(merged);
    return pDir;
}

AssetDir* AssetManager::openNonAssetDir(int32_t cookie, const char* dirName) {
    FATAL_IF(mAssetPaths.empty(), "No assets added to AssetManager");
    assert(dirName != nullptr);

    AssetDir* pDir = new AssetDir;
    std::vector<AssetDir::FileInfo>* merged = new std::vector<AssetDir::FileInfo>;

    const size_t which = (size_t)cookie - 1;
    if (which < mAssetPaths.size()) {
        asset_path& ap = mAssetPaths[which];
        if (ap.type == ::kFileTypeRegular) {
            scanAndMergeZip(merged, ap, nullptr, dirName);
        } else {
            scanAndMergeDir(merged, ap, nullptr, dirName);
        }
    }
    std::sort(merged->begin(), merged->end());
    pDir->setFileList(merged);
    return pDir;
}

bool AssetManager::scanAndMergeDir(std::vector<AssetDir::FileInfo>* merged,
                                   const asset_path& ap, const char* rootDir, const char* dirName) {
    std::string path = createPathName(ap, rootDir);
    if (dirName[0] != '\0') { path += "/"; path += dirName; }

    std::vector<AssetDir::FileInfo> contents;
    if (!scanDirInto(path, &contents)) return false;

    // .EXCLUDE directive processing (trimmed in this port: no kExcludedAsset
    // sentinel). Files keep their names; ".gz" suffixes are stripped.
    mergeInfo(merged, &contents);
    return true;
}

// Scan a filesystem directory into a sorted FileInfo vector. .gz suffix removed.
bool AssetManager::scanDirInto(const std::string& path, std::vector<AssetDir::FileInfo>* out) {
    DIR* dir = opendir(path.c_str());
    if (dir == nullptr) return false;

    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;

        ::FileType fileType;
#ifdef _DIRENT_HAVE_D_TYPE
        if (entry->d_type == DT_REG) fileType = ::kFileTypeRegular;
        else if (entry->d_type == DT_DIR) fileType = ::kFileTypeDirectory;
        else fileType = ::kFileTypeUnknown;
#else
        std::string p = path + "/" + entry->d_name;
        fileType = ::getFileType(p.c_str());
#endif
        if (fileType != ::kFileTypeRegular && fileType != ::kFileTypeDirectory) continue;

        AssetDir::FileInfo info;
        std::string name(entry->d_name);
        if (name.size() >= 3 && strcasecmp(name.c_str() + name.size() - 3, ".gz") == 0) {
            name.erase(name.size() - 3);
        }
        info.set(name, fileType);
        info.setSourceName(path + "/" + name);
        out->push_back(info);
    }
    closedir(dir);
    std::sort(out->begin(), out->end());
    return true;
}

// Scan a zip archive's entries under baseDirName (rootDir prefix), inferring
// subdirectories from path context. Faithful to AOSP scanAndMergeZipLocked;
// libzip iteration replaces ZipFileRO::startIteration/nextEntry.
// Faithful to AOSP scanAndMergeZipLocked's observable result; libzip
// iteration replaced by the provider's ForEachFile (which reports files and
// subdirectories under the prefix in one pass).
bool AssetManager::scanAndMergeZip(std::vector<AssetDir::FileInfo>* merged,
                                   const asset_path& ap, const char* rootDir, const char* baseDirName) {
    if (ap.apkAssets == nullptr) {
        LOGW("Failure opening zip %s", ap.path.c_str());
        return false;
    }

    std::string dirName;
    if (rootDir != nullptr) dirName = rootDir;
    if (baseDirName[0] != '\0') {
        if (!dirName.empty()) dirName += "/";
        dirName += baseDirName;
    }
    const std::string zipName = ap.path;

    std::vector<AssetDir::FileInfo> contents;
    const bool ok = ap.apkAssets->GetAssetsProvider()->ForEachFile(dirName,
        [&](const std::string& name, ::FileType type) {
            std::string clean = name;
            if (clean.size() >= 3 &&
                strcasecmp(clean.c_str() + clean.size() - 3, ".gz") == 0) {
                clean.erase(clean.size() - 3);
            }
            AssetDir::FileInfo info;
            info.set(clean, type);
            info.setSourceName(createZipSourceName(zipName, dirName, clean));
            contents.push_back(info);
        });
    if (!ok) return false;

    // mergeInfo merges two sorted runs; ForEachFile order is stable but not
    // sorted, so sort first (the old libzip walk happened to be zip order).
    std::sort(contents.begin(), contents.end());
    mergeInfo(merged, &contents);
    return true;
}

// Merge a sorted `contents` vector into the sorted `merged` vector; on equal
// names the contents (newer) entry wins. Faithful to AOSP mergeInfoLocked.
void AssetManager::mergeInfo(std::vector<AssetDir::FileInfo>* merged,
                             const std::vector<AssetDir::FileInfo>* contents) {
    std::vector<AssetDir::FileInfo> result;
    size_t mergeIdx = 0, contIdx = 0;
    const size_t mergeMax = merged->size();
    const size_t contMax = contents->size();

    while (mergeIdx < mergeMax || contIdx < contMax) {
        if (mergeIdx == mergeMax) {
            result.push_back(contents->at(contIdx++));
        } else if (contIdx == contMax) {
            result.push_back(merged->at(mergeIdx++));
        } else if (merged->at(mergeIdx) == contents->at(contIdx)) {
            result.push_back(contents->at(contIdx++));   // identical: newer wins
            mergeIdx++;
        } else if (merged->at(mergeIdx) < contents->at(contIdx)) {
            result.push_back(merged->at(mergeIdx++));
        } else {
            result.push_back(contents->at(contIdx++));
        }
    }
    merged->swap(result);
}
