/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <climits>
#include <algorithm>   // sort/binary_search (isSupportedAxes cache)
#include <memory>
#include <list>
#include <set>
#include <unordered_set>
#include <regex>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <unistd.h>
#include <sys/stat.h>
#include <cdlog.h>
#include <core/app.h>
#include <content/asset.h>
#include <content/assetmanager.h>
#include <core/memorytag.h>   // memlimiter layer-3: font:blob residency accounting
#include <core/lrucache.h>    // AssetTypefaceLru — the AOSP sDynamicTypefaceCache port
#include <core/cachetrimregistry.h>  // CacheTrimRegistry/CacheRegistry — the pressure-loop wiring
#include <core/typeface.h>
#include <core/fontlistparser.h>
#include <functional>
#include <text/textutils.h>
#include <text/minikin/include/minikin/Layout.h>   // purgeCaches (~Typeface death chain)
#include <content/LocaleList.h>
#include <minikin/LocaleList.h>
#include <cairomm/matrix.h>
#include <core/context.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include <freetype/freetype.h>
#include <freetype/ftmm.h>          // FT_Get_MM_Var / Set_Var_Design_Coordinates
#include <hb.h>
#include <hb-ft.h>
#include <minikin/GraphemeBreak.h>
#include <minikin/LocaleList.h>
#include <minikin/Measurement.h>
#include <minikin/MeasuredText.h>
#include <minikin/SystemFonts.h>
#include <core/canvas.h>
#include <unordered_map>
#include <cstdlib>
namespace cdroid {

// ---------------------------------------------------------------------------
// FontData — the AOSP Font.createBuffer analog: the font bytes as a read-only
// mapping held for the lifetime of every face reading them.
//   - pak fonts: the opened Asset IS the mapping. STORED entries hand
//     getBuffer() a view straight into the archive window (the fc.map
//     success path); a compressed entry keeps its one-time inflated copy
//     inside the Asset (the stream-read ByteBuffer fallback).
//   - file fonts (fonts.xml): a whole-file mmap window (AOSP Builder(File)).
// getBuffer(false) everywhere: FreeType's memory-face reads are byte-wise, so
// _MappedAsset's 4-byte-aligned heap-copy fallback is never taken.
// The bytes back FT_New_Memory_Face faces, which read LAZILY during
// rasterization. Retention used to be a process-lifetime pin vector
// (keepAlive()); the refcount migration moved each C edge onto its own
// reference instead (see attachFontDataToFace / FullMinikinFont::mFontData /
// ResourceFamilyState::Entry), so the blob now dies with its last reader:
//   - the cairo font face carries a FontData user_data slot (the cairo
//     document's own ownership recipe for from-ft faces), so every scaled
//     font — in the port LRU or cairo's internal caches — keeps the blob
//     mapped while the face lives;
//   - FullMinikinFont (minikin::Font::ExternalRefs co-residency) holds the
//     shared_ptr<FontData> beside the hb_font that reads the same bytes;
//   - minikin's LayoutCache keeps NON-OWNING FakedFont refs — ~Typeface
//     purges it (minikin::Layout::purgeCaches) before the FontCollection
//     dies with the face.
// The hb_blob over these bytes (minikin Font.cpp) has no destroy hook: safe
// ONLY because ExternalRefs co-owns the MinikinFont beside mBaseFont —
// a vendored-minikin invariant this file relies on (see the ExternalRefs
// regression test in typeface_core_tests).
// ---------------------------------------------------------------------------
class FontData {
public:
    // Whole-file mmap (AOSP Builder(File) fc.map). openWindow maps the fd but
    // does not take it over; the mapping outlives the closed descriptor.
    // One FontData per file path (AOSP SkTypeface cache semantics): fonts.xml
    // lists the same file under several families/weights, and they share the
    // mapping instead of opening a window each. The map holds WEAK refs —
    // dedup while alive (all holders share one mapping), and the last holder
    // out unmaps. A dead weak ref is dropped on lookup.
    static std::shared_ptr<FontData> fromFile(const std::string& path) {
        static std::unordered_map<std::string, std::weak_ptr<FontData>> byPath;
        auto it = byPath.find(path);
        if (it != byPath.end()) {
            if (auto live = it->second.lock()) return live;
            byPath.erase(it);   // the last holder died: open a fresh window
        }
        const int fd = ::open(path.c_str(), O_RDONLY);
        if (fd < 0) return nullptr;
        struct stat st;
        if (fstat(fd, &st) != 0 || st.st_size <= 0) {
            ::close(fd);
            return nullptr;
        }
        std::unique_ptr<Asset> asset(Asset::createFromMappedWindow(
                fd, path.c_str(), 0, (size_t)st.st_size, Asset::ACCESS_BUFFER));
        ::close(fd);
        auto out = fromAsset(std::move(asset));
        if (out) byPath.emplace(path, out);
        return out;
    }
    // Adopt an opened Asset (pak window / directory provider window /
    // inflated heap). Takes ownership: the Asset lives as long as the blob.
    static std::shared_ptr<FontData> fromAsset(std::unique_ptr<Asset> asset) {
        if (asset == nullptr) return nullptr;
        const void* data = asset->getBuffer(false);
        const size_t size = (size_t)asset->getLength();
        if (data == nullptr || size == 0) return nullptr;
        auto out = std::shared_ptr<FontData>(new FontData);
        out->mAsset = std::move(asset);
        out->mData = data;
        out->mSize = size;
        out->mTag = MemoryTagRegistry::findOrCreate("font:blob");
        out->mTag->add((uint64_t)size);   // memlimiter layer-3: blob residency
        return out;
    }
    const void* data() const { return mData; }
    size_t size() const { return mSize; }
    // Fail-closed retention for faces whose cairo user_data attach failed:
    // without the hook there is no edge-side reference, so the blob must not
    // die with its Typeface. Deliberately the ONLY process pin left.
    static void pinForProcess(const std::shared_ptr<FontData>& data) {
        static std::vector<std::shared_ptr<FontData>> pinned;
        pinned.push_back(data);
    }
    ~FontData() {
        if (mTag) mTag->sub((uint64_t)mSize);
    }
private:
    FontData() = default;
    std::unique_ptr<Asset> mAsset;   // owns the mmap window / inflated buffer
    const void* mData = nullptr;
    size_t mSize = 0;
    MemoryTag* mTag = nullptr;        // "font:blob" bytes accounting
};

class FullMinikinFont : public minikin::MinikinFont {
public:
    // One variant for every source: the bytes always come from `fontData`
    // (the Typeface-held FontData — pak window / file mmap / inflated heap);
    // the shared_ptr keeps the mapping alive for the faces' lazy reads.
    // `filePath` is informational (registry grouping, GetFontPath); asset
    // fonts pass it empty, matching the old memory-variant shape.
    FullMinikinFont(const Cairo::RefPtr<Cairo::FtFontFace>& fontFace,
                    std::shared_ptr<FontData> fontData,
                    const std::string& filePath = {}, int faceIndex = 0)
        : mFontFace(fontFace), mFilePath(filePath), mFaceIndex(faceIndex),
          mFontData(std::move(fontData)) {
        mSourceId = mFontId++;
        mData = mFontData ? mFontData->data() : nullptr;
        mSize = mFontData ? mFontData->size() : 0;
    }
    int32_t GetSourceId() const override{
        return mSourceId;
    }
    // ~Typeface death chain: drop this source's scaled-font LRU entries so
    // their cairo-face references die with the face (the LRU is non-owning
    // from the Typeface's perspective but OWNS cairo refs that would pin the
    // cairo face — and its FontData user_data — past the refcount's death).
    static void purgeScaledFontsForSource(int32_t sourceId) {
        auto& cache = getGlobalScaledFontCache();
        auto& lru = getGlobalScaledFontLru();
        for (auto it = cache.begin(); it != cache.end();) {
            if (it->first.fontId == sourceId) {
                lru.erase(it->second);
                it = cache.erase(it);
            } else {
                ++it;
            }
        }
    }
    float GetHorizontalAdvance(uint32_t glyph_id, const minikin::MinikinPaint& paint, const minikin::FontFakery&) const override {
        Cairo::RefPtr<Cairo::FtScaledFont> scaledFont = getScaledFont(paint);
        // Stack glyph + direct cairo call — the old one-element std::vector
        // paid a malloc/free pair per uncached-glyph measure (runs >= 128
        // chars bypass the minikin LayoutCache by design).
        cairo_glyph_t glyph = { static_cast<unsigned long>(glyph_id), 0, 0 };
        cairo_text_extents_t extents;
        cairo_scaled_font_glyph_extents(scaledFont->cobj(), &glyph, 1, &extents);
        return extents.x_advance;
    }
    void GetBounds(minikin::MinikinRect* bounds, uint32_t glyph_id, const minikin::MinikinPaint& paint, const minikin::FontFakery&) const override {
        Cairo::RefPtr<Cairo::FtScaledFont> scaledFont = getScaledFont(paint);

        cairo_glyph_t glyph = { static_cast<unsigned long>(glyph_id), 0, 0 };
        cairo_text_extents_t extents;
        cairo_scaled_font_glyph_extents(scaledFont->cobj(), &glyph, 1, &extents);
        bounds->mLeft = extents.x_bearing;
        bounds->mTop  = extents.y_bearing;
        bounds->mRight = extents.x_bearing + extents.width;
        bounds->mBottom= extents.y_bearing + extents.height;
    }
    void GetFontExtent(minikin::MinikinExtent* extent, const minikin::MinikinPaint& paint, const minikin::FontFakery&) const override {
        /* Design-units math straight from the FT_Face - NOT cairo extents.
         * cairo's scaled-font extents depend on the scaled font's font
         * options (hint-metrics rounding), and the two consumers of this
         * adapter (Paint::getFontMetricsInt vs minikin's LayoutPiece)
         * arrive with slightly different MinikinPaint hashes, so the LRU
         * handed each a DIFFERENT scaled font whose extents differed by a
         * fraction of a px (19.224 vs 19.242 observed) - after the int
         * truncation the two legs disagreed by 1px (Paint ascent -14 vs
         * layout -15) and the height == maxLines * lineHeight identity
         * broke (CTS AccessMaxLines: 39 > 38). One deterministic function;
         * both legs unified by construction; floats like AOSP's Skia
         * backend (hhea ascender/descender scaled by size/em).
         */
        Cairo::RefPtr<Cairo::FtScaledFont> scaledFont = getScaledFont(paint);
        cairo_scaled_font_t* cobj = scaledFont ? scaledFont->cobj() : nullptr;
        FT_Face ftFace = (cobj != nullptr
                && cairo_scaled_font_get_type(cobj) == CAIRO_FONT_TYPE_FT)
                ? cairo_ft_scaled_font_lock_face(cobj) : nullptr;
        if (ftFace != nullptr && (ftFace->face_flags & FT_FACE_FLAG_SCALABLE)
                && ftFace->units_per_EM > 0) {
            const double scale = paint.size / (double)ftFace->units_per_EM;
            // minikin wants a NEGATIVE ascent; FT descender is negative itself.
            extent->ascent = (float)(-(double)ftFace->ascender * scale);
            extent->descent = (float)(-(double)ftFace->descender * scale);
            cairo_ft_scaled_font_unlock_face(cobj);
            return;
        }
        if (cobj != nullptr && ftFace != nullptr) cairo_ft_scaled_font_unlock_face(cobj);
        Cairo::FontExtents fontExtents;
        scaledFont->get_extents(fontExtents);   // bitmap-face fallback
        extent->ascent = -fontExtents.ascent;
        extent->descent = fontExtents.descent;
    }
    const std::vector<minikin::FontVariation>& GetAxes() const override {
        static const std::vector<minikin::FontVariation> emptyAxes;
        return emptyAxes;
    }
    const void* GetFontData() const override { return mData; }
    size_t GetFontSize() const override { return mSize; }
    int GetFontIndex() const override { return mFaceIndex; }
    const std::string& GetFontPath() const override { return mFilePath; }
    // LRU Cache key for ScaledFont: fontId + MinikinPaint hash
    struct ScaledFontKey {
        int fontId;
        uint32_t paintHash;

        bool operator==(const ScaledFontKey& other) const {
            return fontId == other.fontId && paintHash == other.paintHash;
        }
    };

    struct ScaledFontKeyHash {
        size_t operator()(const ScaledFontKey& k) const {
            size_t h = std::hash<int>()(k.fontId);
            h ^= std::hash<uint32_t>()(k.paintHash) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return h;
        }
    };



    // Global LRU cache for ScaledFonts, shared by all FullMinikinFont instances
    // Reduced from 64 to 32 for better cache locality
    static constexpr size_t MAX_SCALED_FONT_CACHE = 32;
    // LRU shape (android::LruCache-style): the list OWNS the {key, font} nodes and
    // defines the recency order; the map only holds iterators into the list. One
    // source of truth — the previous "map of values + parallel key list" could
    // desync (map erase no-ops / duplicate keys), leaving freed nodes linked in
    // either container (valgrind: invalid read/write of size 8 in _Hashtable /
    // _M_hook during heavy cache churn, e.g. IME typing through the candidate bar).
    struct ScaledFontLruEntry {
        ScaledFontKey key;
        Cairo::RefPtr<Cairo::FtScaledFont> font;
    };
    using ScaledFontLru = std::list<ScaledFontLruEntry>;
    static ScaledFontLru& getGlobalScaledFontLru() {
        static ScaledFontLru lru;
        return lru;
    }
    static std::unordered_map<ScaledFontKey, ScaledFontLru::iterator, ScaledFontKeyHash>& getGlobalScaledFontCache() {
        static std::unordered_map<ScaledFontKey, ScaledFontLru::iterator, ScaledFontKeyHash> cache;
        return cache;
    }
    Cairo::RefPtr<Cairo::FtScaledFont> getScaledFont(const minikin::MinikinPaint& paint) const {
        // The key must cover exactly what createScaledFont consumes — (font,
        // size, scaleX, skewX) — NOT paint.hash(): that one includes
        // fontFeatureSettings (LayoutCache semantics, see skipCache()). Keying
        // on it forked entries per feature string, and the old skipCache()
        // bypass let feature paints (e.g. deskclock's fontFeatureSettings
        // "tnum" tabular-digit timer/lap texts) skip the LRU ENTIRELY: one
        // FtScaledFont created and destroyed per glyph advance query (~550/s
        // measured under --auto-test), whose churn ratcheted the malloc arena
        // and littered the pixman glyph cache with entries keyed by the
        // ephemeral fonts — the engine behind the steady RSS climb. Features
        // change shaping, never the scaled font, so they are hashed out.
        ScaledFontKey key{mSourceId, minikin::Hasher()
                .update(paint.size).update(paint.scaleX).update(paint.skewX)
                .hash()};
        auto& cache = getGlobalScaledFontCache();
        auto& lru = getGlobalScaledFontLru();
        auto it = cache.find(key);
        if (it != cache.end()) {
            // Move to front (most recently used); splice keeps node identity, so the
            // stored iterator stays valid.
            lru.splice(lru.begin(), lru, it->second);
            return it->second->font;
        }
        auto newFont = createScaledFont(paint.size, paint.scaleX, paint.skewX);
        // Evict least-recently-used when full (the old code froze the cache once full,
        // so every new (font,paint) combo after 32 entries was never cached).
        if (cache.size() >= MAX_SCALED_FONT_CACHE) {
            cache.erase(lru.back().key);
            lru.pop_back();
        }
        lru.push_front({key, newFont});
        cache.emplace(key, lru.begin());
        return newFont;
    }
private:
    Cairo::RefPtr<Cairo::FtScaledFont> createScaledFont(float size, float scaleX = 1.0f, float skewX = 0.0f) const {
        // b/169080922: a non-finite (or non-positive) text size must not
        // fault the scaler — cairo rejects singular font matrices. AOSP's
        // Skia path measures fine; clamp to a minimal finite scale so the
        // port's measurement also returns instead of throwing.
        // Negative sizes are legal (mirrored text: det = size*scaledSize
        // stays nonzero); only non-finite/zero fall back (review F2).
        auto sanitize = [](float v) { return (std::isfinite(v) && v != 0.f) ? v : 1.0f; };
        size = sanitize(size);
        // Apply scaleX and skewX to the font matrix
        float scaledSize = sanitize(size * scaleX);
        Cairo::Matrix font_mtx(scaledSize, skewX, 0.0f, size, 0.0f, 0.0f);
        Cairo::FontOptions options;
        Cairo::Matrix ctm = Cairo::identity_matrix();
        options.set_hint_style(Cairo::FontOptions::HintStyle::MEDIUM);
        options.set_hint_metrics(Cairo::FontOptions::HintMetrics::OFF);
        return Cairo::FtScaledFont::create(mFontFace, font_mtx, ctm, options);
    }
    static int mFontId;
    int mSourceId;
    Cairo::RefPtr<Cairo::FtFontFace> mFontFace;
    std::string mFilePath;
    int mFaceIndex;
    std::shared_ptr<FontData> mFontData;  // the blob (mData/mSize) owner
    const void* mData = nullptr;  // mFontData->data()
    size_t mSize = 0;
};
int FullMinikinFont::mFontId=0;

static FT_Library ftLibrary = nullptr;  // shared by the FT_New_Memory_Face paths (file + pak)

// The shared fallback chain: one FontFamily per unique font file, built once
// by buildSystemFallback() and reused by every Typeface's lazily-built
// FontCollection. This is the Android fallback model: a Typeface renders with
// [its primary family] followed by the shared chain, which supplies glyphs
// the primary lacks. fonts.xml carries clean family names and explicit
// weight/italic per <font>, so family identity is the font FILE — the
// fontconfig-era fuzzy name matching (isSameFamily/normalizeFamilyPart) is
// retired.
struct FallbackFamilyEntry {
    std::string name;
    std::string file;
    std::shared_ptr<minikin::FontFamily> family;
};
static std::vector<FallbackFamilyEntry>& fallbackFamilies() {
    static std::vector<FallbackFamilyEntry> chain;
    return chain;
}

// fonts.xml <family lang="..."> per family key (family name, or the face's own
// name for unnamed fallback families). Filled by loadFromFontsXml; first
// registration wins (fonts.xml order priority). Consumed by buildFamily to
// give each FontFamily its locale list id the way AOSP's SystemFonts does at
// parse time — that id is what FontCollection::calcLocaleMatchingScore scores
// the paint locale against (CJK Han-variant disambiguation etc.).
static std::unordered_map<std::string, std::string>& familyLangs() {
    static std::unordered_map<std::string, std::string> map;
    return map;
}

// "<family lang>" (comma-separated tags, possibly lowercase like "zh-cn") to
// canonical "language-Script-REGION" tags for minikin. See
// LocaleList::minikinLanguageTag: the vendored myicu uloc_* layer does no case
// folding / likely-subtag expansion, so raw tags must be canonicalized on this
// side or "zh-cn" registers as region-less "zh".
static std::string canonicalLangTags(const std::string& lang) {
    std::string tags;
    size_t pos = 0;
    while (pos <= lang.size()) {
        const size_t comma = lang.find(',', pos);
        std::string tag = lang.substr(pos, comma == std::string::npos
                ? std::string::npos : comma - pos);
        const size_t b = tag.find_first_not_of(" \t");
        if (b != std::string::npos) {
            const size_t e = tag.find_last_not_of(" \t");
            tag = tag.substr(b, e - b + 1);
            const std::string canonical =
                    LocaleList::minikinLanguageTag(Locale::forLanguageTag(tag));
            if (!canonical.empty()) {
                if (!tags.empty()) tags += ',';
                tags += canonical;
            }
        }
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return tags;
}

// One FontCollection per UNIQUE family that is actually used, cached & shared by all
// Typefaces of that family (e.g. regular/bold/italic of "DejaVu Sans" share one).
static std::shared_ptr<minikin::FontCollection> collectionForFamily(const std::string& family) {
    static std::unordered_map<std::string, std::shared_ptr<minikin::FontCollection>> cache;
    auto exact = cache.find(family);
    if (exact != cache.end()) return exact->second;
    // Build [this family's primary FontFamily] + [shared fallback chain].
    const auto& chain = fallbackFamilies();
    int primary = -1;
    for (size_t i = 0; i < chain.size(); ++i) {
        if (chain[i].name == family) { primary = (int)i; break; }
    }
    std::vector<std::shared_ptr<minikin::FontFamily>> ordered;
    if (primary >= 0) ordered.push_back(chain[primary].family);
    for (size_t i = 0; i < chain.size(); ++i) {
        if ((int)i != primary) ordered.push_back(chain[i].family);
    }
    auto col = minikin::FontCollection::create(std::move(ordered));
    cache[family] = col;
    return col;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////
Typeface* Typeface::MONOSPACE;
Typeface* Typeface::SANS_SERIF;
Typeface* Typeface::SERIF;
Typeface* Typeface::DEFAULT;
Typeface* Typeface::DEFAULT_BOLD;
Typeface* Typeface::sDefaultTypeface;
Typeface* Typeface::sDefaults[4];

std::string Typeface::mSystemLang;
std::string Typeface::mFallbackFamilyName;
std::string Typeface::sFontConfigXml;

cdroid::Context* Typeface::mContext;
std::vector<sp<Typeface>> Typeface::sSystemFontFaces;
std::unordered_map<std::string, sp<Typeface> > Typeface::sSystemFontMap;

// Weight/italic derivation cache (createWeightStyle). AOSP keeps this a
// never-evicted process cache; the sp pair both directions means a base face
// is held by its derived copies and copies by the cache — sDefaults[2]/[3]
// and every create(family, weight, italic) product live exactly as long as
// the cache does (the process), matching AOSP's leak-by-design.
static std::map<std::tuple<Typeface*, int, bool>, sp<Typeface>>& sWeightStyleCache() {
    static std::map<std::tuple<Typeface*, int, bool>, sp<Typeface>> cache;
    return cache;
}

// ~Typeface death chain (fires at true death — refcount 0 — NOT at cache
// eviction): the port scaled-font LRU and minikin's caches hold non-owning
// references into this face's plumbing, so purge what can still be reached
// before the members tear down. Order matters: this face's scaled-font LRU
// entries first (their FtScaledFonts hold cairo-face refs; dropping them lets
// the cairo face — and its FontData user_data — die naturally when this
// object's own RefPtr goes), then the global minikin caches whose FakedFonts
// point into FontCollection-owned fonts.
Typeface::~Typeface() {
    // Deliberately EMPTY. The death-chain purges (the port scaled-font LRU
    // entries of this face + minikin's global caches) do NOT live here:
    // static destruction releases Typefaces from the sp holders at arbitrary
    // teardown phases, where (a) minikin's LayoutCache singleton may already
    // be destroyed in ANOTHER DSO (gui_test links cdtext's copy — the ODR
    // duplicate dies first; ~Typeface's purgeCaches walked the freed
    // hashtable, exit 139, _M_begin this=0x0), and (b) the same-TU Meyers
    // LRU may die before a sibling cache's faces. No ordering sentinel can
    // cover the Meyers phases. Instead the purges ride the ONE mid-run death
    // site — the asset LRU's entryRemoved when it holds the last reference
    // (see AssetTypefaceLru and purgeCachesAtEviction). Every other factory
    // route's product is held by a process-lifetime cache (system map, weight
    // cache, resource owned-vector), so an evicted-unheld asset face is the
    // only Typeface that ever dies mid-run.
}

// The eviction-time death chain (mid-run only by construction): drop this
// face's scaled-font LRU entries (their cairo-face refs would otherwise pin
// the cairo face — and its FontData user_data — past the refcount's death),
// then minikin's global caches, whose LayoutPieces hold non-owning FakedFont
// refs into this face's FontCollection.
void Typeface::purgeCachesAtEviction() {
    if (mMinikinFont) {
        FullMinikinFont::purgeScaledFontsForSource(mMinikinFont->GetSourceId());
    }
    minikin::Layout::purgeCaches();
}

// Weight-style copy: shares the cairo face / FontData / collection, starts
// at mCount 0 (explicit LightRefBase base init — the implicit copy ctor is
// deleted under LightRefBase, and a base-refcounted copy would double-free).
// The Animation precedent (animation.cc:49).
Typeface::Typeface(const Typeface& src)
    : LightRefBase<Typeface>(),
      mFamily(src.mFamily), mFileName(src.mFileName), mFaceIndex(src.mFaceIndex),
      mStyle(src.mStyle), mWeight(src.mWeight), mItalic(src.mItalic),
      mFontFace(src.mFontFace), mFontCollection(src.mFontCollection),
      mMinikinFont(src.mMinikinFont), mFontData(src.mFontData),
      mResourceFamilyOwner(src.mResourceFamilyOwner),
      mResourceFamily(src.mResourceFamily) {
}

void Typeface::setContext(cdroid::Context*ctx){
    mContext = ctx;
}

void Typeface::setFallback(const std::string&family){
    mFallbackFamilyName = family;
}

void Typeface::setFontConfigXml(const std::string& path) {
    sFontConfigXml = path;
}

// Typeface built directly from Android fonts.xml font fields (no fontconfig).
// Shared face bootstrap for both ctors. cairo's for-ft-face wrapper does NOT
// take a reference (cairo 1.18 stores the raw FT_Face pointer), so the face
// is referenced once before the ctor's own Done drops it — and that reference
// is now attached to the cairo face as user_data, whose destroy hook releases
// it when the cairo face dies. That hook is also what carries the FontData
// blob: every live cairo font face (hence every scaled font, in the port LRU
// or cairo's internal caches) keeps the mapping alive — the cairo library's
// own documented ownership recipe for from-ft faces.
namespace {
cairo_user_data_key_t gFontDataUserKey = {0};
// What the cairo face carries: the blob (the FT_Face lazy-reads it) and the
// port's manual FT reference (cairo holds none of its own).
struct FaceCarriedData {
    std::shared_ptr<FontData> data;
    FT_Face face;
};
// user_data destroy: FT_Done_Face FIRST (the FT_Face lazy-reads the blob
// during its own teardown), then release the blob. Ordering the other way
// leaves FT's final table walks pointing into an unmapped window.
void releaseFaceAndFontData(void* userData) {
    auto* carried = static_cast<FaceCarriedData*>(userData);
    if (carried->face != nullptr) FT_Done_Face(carried->face);
    delete carried;
}
} // namespace

void Typeface::initFace(FT_Face ftFace, const std::string& family) {
    mFamily = family.empty()
            ? std::string(ftFace->family_name ? ftFace->family_name : "") : family;
    FT_Reference_Face(ftFace);
    mFontFace = Cairo::FtFontFace::create(ftFace, 0);
    // Attach the blob + the manual FT reference to the cairo face. SINGLE-
    // ATTACH INVARIANT: a same-key re-attach fires this destroy immediately
    // (cairo-array.c), a premature FT_Done_Face under the live cairo face —
    // safe today because every initFace pairs a fresh FT_New_Memory_Face
    // with a fresh cairo face; never share an FT_Face across cairo faces
    // without revisiting this.
    auto* carried = new FaceCarriedData{mFontData, ftFace};
    const cairo_status_t st = cairo_font_face_set_user_data(
            mFontFace->cobj(), &gFontDataUserKey, carried, releaseFaceAndFontData);
    if (st != CAIRO_STATUS_SUCCESS) {
        // Fail closed (cairo-ft-font.c's own recipe): destroy the wrapper,
        // release the manual reference, and pin the blob for the process —
        // the hook is this blob's ONLY edge-side retention; without it an
        // evicted face would leave a scaled font reading an unmapped window.
        cairo_font_face_destroy(mFontFace->cobj());
        delete carried;
        mFontFace = Cairo::FtFontFace::create(ftFace, 0);
        FT_Done_Face(ftFace);
        if (mFontData) FontData::pinForProcess(mFontData);
    }
}

Typeface::Typeface(const std::string& family, int weight, bool italic,
                   const std::string& fileName, int faceIndex) {
    mFileName = fileName;
    mFaceIndex = faceIndex;
    mWeight = weight;
    mStyle = (weight >= 600 ? BOLD : 0) | (italic ? ITALIC : 0);
    if (ftLibrary == nullptr) FT_Init_FreeType(&ftLibrary);
    // AOSP Builder(File) fc.map: the whole file maps once (FontData) and the
    // bytes back the memory face — no FT stdio stream, no heap copy; only the
    // tables/glyph pages actually read get paged in.
    mFontData = FontData::fromFile(fileName);
    FT_Face ftFace = nullptr;
    // Font file missing/unreadable: keep the provided family, leave mFontFace null.
    if (!mFontData
            || FT_New_Memory_Face(ftLibrary, (const FT_Byte*)mFontData->data(),
                                  (FT_Long)mFontData->size(), faceIndex, &ftFace) || !ftFace) {
        mFontData.reset();  // don't pin a mapping nothing reads
        mFamily = family;
        return;
    }
    initFace(ftFace, family);
    FT_Done_Face(ftFace);
}

// CacheRegistry bytes reporter for the asset LRU (cdroid-scope: the friend in
// typeface.h names THIS one; defined after assetTypefaceCache below).
uint64_t assetTypefaceCacheBytes();

namespace {
// Faces loaded from pak entries (asset or R.font resource): the AOSP
// sDynamicTypefaceCache — a 16-entry LruCache (Typeface.java:149-151). Repeated
// calls return the SAME instance while cached (AOSP parity); eviction happens
// at 16 distinct paths or under memory-pressure trim (the CacheRegistry hook).
// The cache holds STRONG refs and hands the value out on eviction
// (entryRemoved drops the reference; the Typeface dies at refcount 0 — when no
// Paint/TextView/Span holds it either, the reclaim this whole migration is for).
// Negative entries (missing file / not-a-font) ride a BESIDE-THE-CACHE set:
// cdroid::LruCache cannot store nulls (its null return is the miss contract),
// and the set preserves the current "pay the openNonAsset roundtrip exactly
// once" semantics (typeface.cc:774-778 note) without touching the
// createFromResources/getFont null-return contract.
class AssetTypefaceLru : public cdroid::LruCache<std::string, sp<Typeface>> {
public:
    AssetTypefaceLru() : cdroid::LruCache<std::string, sp<Typeface>>(16) {
        // Live pressure path: BudgetWatch fires CacheTrimRegistry::trim(level)
        // (budgetwatch.cc:75/:84); a COMPLETE drops every unheld face, a
        // moderate pressure halves the cache. Faces Paint/TextView/Span hold
        // stay alive — the whole point of the strong-slot migration.
        CacheTrimRegistry::Listener listener;
        listener = [this](int level) { onTrim(level); };
        CacheTrimRegistry::registerListener(listener);
        // Accounting half: --mem-report's cache table (app.cc:417) and the
        // CacheRegistry::trimAll path, if anything ever fires it.
        CacheReportEntry entry;
        entry.name = "asset-typeface";
        entry.bytes = [] { return assetTypefaceCacheBytes(); };
        entry.trim = [this](int level) { onTrim(level); };
        CacheRegistry::add(entry);
    }
    std::set<std::string>& badPaths() { return mBadPaths; }
private:
    void onTrim(int level) {
        if (level >= CacheTrimRegistry::TRIM_MEMORY_COMPLETE) {
            evictAll();   // the bad-path set stays: cheap, and it keeps the
                          // openNonAsset-once semantics for bad paths
        } else if (level >= CacheTrimRegistry::TRIM_MEMORY_RUNNING_MODERATE) {
            trimToSize(maxSize() / 2);
        }
        // Per-face death chains ride entryRemoved below — evictAll/trimToSize
        // route every eviction through it, mid-run by construction.
    }
    // LruCache's eviction handout (AOSP entryRemoved: the value is handed
    // OUT, never deleted inside). When the popped entry was the LAST strong
    // reference, the face dies the moment this sp param releases at return —
    // purge the reach-through caches HERE, while everything they touch is
    // provably alive (mid-run: the trim/put/evict path, never static dtors).
    // A held face (Paint/TextView/Span sp slot) skips the purge: it dies
    // later at its holder's release, and its LayoutCache entries can never
    // match again (the MinikinPaint hash keys the dead FontCollection
    // pointer) — dead weight the cache's own 5000-entry LRU bounds.
    void entryRemoved(bool evicted, const std::string& key,
            sp<Typeface> oldValue, sp<Typeface> newValue) override {
        (void)evicted; (void)key; (void)newValue;
        if (oldValue != nullptr && oldValue->getStrongCount() == 1) {
            oldValue->purgeCachesAtEviction();
        }
    }
    std::set<std::string> mBadPaths;
};
AssetTypefaceLru& assetTypefaceCache() {
    static AssetTypefaceLru cache;
    return cache;
}
} // namespace

// The CacheRegistry bytes reporter — a friend so it reads the private blob
// (no public API invented for accounting).
uint64_t assetTypefaceCacheBytes() {
    uint64_t total = 0;
    for (const auto& kv : assetTypefaceCache().snapshot()) {
        const sp<Typeface>& tf = kv.second;
        if (tf != nullptr && tf->mFontData != nullptr) {
            total += (uint64_t)tf->mFontData->size();
        }
    }
    return total;
}

// Typeface.createFromAsset (AOSP returns an app-held object backed by GC; here
// the face is cached per asset path and owned by the cache for the process
// lifetime, so repeated calls share one FreeType face and callers never free).
// Reads through AssetManager.open like the AOSP original — not getInputStream.
Typeface* Typeface::createFromAsset(const std::string path) {
    auto& cache = assetTypefaceCache();
    if (sp<Typeface> hit = cache.get(path)) return hit.get();
    if (cache.badPaths().count(path)) return nullptr;

    Asset* asset = App::getInstance().getAssets().open(path.c_str(), Asset::ACCESS_BUFFER);
    return finishAssetTypeface(path, asset, "createFromAsset");
}

// AOSP Font.Builder(mgr, filename, false, cookie): open a pak-root font file.
// aapt2 records apk-style "res/<type>/<f>" paths while cdroid paks store
// entries with the "res/" prefix stripped — normalize, like openPakPath does.
static std::shared_ptr<FontData> openFontFileData(const std::string& rawPath) {
    std::string entry = (rawPath.rfind("res/", 0) == 0) ? rawPath.substr(4) : rawPath;
    Asset* asset = App::getInstance().getAssets().openNonAsset(entry.c_str(), Asset::ACCESS_BUFFER);
    if (asset == nullptr) return nullptr;
    return FontData::fromAsset(std::unique_ptr<Asset>(asset));
}

// AOSP Font.Builder.build(): the port's validity gate for the LAZY FT memory
// faces — an invalid resource would construct fine and explode at first
// measure, so probe once (the AOSP Font ctor parses eagerly).
static bool probeFontBytes(const std::shared_ptr<FontData>& data) {
    if (ftLibrary == nullptr) FT_Init_FreeType(&ftLibrary);
    FT_Face probe = nullptr;
    if (FT_New_Memory_Face(ftLibrary, (const FT_Byte*)data->data(),
                           (FT_Long)data->size(), 0, &probe) != 0) {
        return false;
    }
    FT_Done_Face(probe);
    return true;
}

// android.graphics.fonts.FontFileUtil.analyzeStyle (byte-walk, big-endian):
// the packed weight | italic<<16 a font's own tables report — weight from
// OS/2 usWeightClass, italic from fsSelection bit 0; a 'wght'/'ital' axis
// overrides; no OS/2 table means regular (400, upright). ANALYZE_ERROR for
// non-sfnt magic or an out-of-range ttc index.
static constexpr uint32_t FONT_ANALYZE_ERROR = 0xFFFFFFFFu;
static uint32_t analyzeFontStyle(const void* data, size_t size, int ttcIndex,
                                 const std::vector<FontVariationAxis>* varSettings) {
    int weight = -1;
    int italic = -1;
    if (varSettings != nullptr) {
        for (const auto& axis : *varSettings) {
            if (axis.getTag() == "wght") {
                weight = (int)axis.getStyleValue();
            } else if (axis.getTag() == "ital") {
                italic = (axis.getStyleValue() == 1.0f) ? 1 : 0;
            }
        }
    }
    if (weight != -1 && italic != -1) {
        // Both weight/italic style are specified by variation settings.
        // No need to look into OS/2 table.
        return (uint32_t)weight | (italic == 1 ? 0x10000u : 0u);
    }
    const auto* p = (const uint8_t*)data;
    const auto be16 = [&](size_t off) -> int {
        return (off + 1 < size) ? ((int)p[off] << 8) | p[off + 1] : -1;
    };
    const auto be32 = [&](size_t off) -> uint32_t {
        return (off + 3 < size) ? ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16)
                | ((uint32_t)p[off + 2] << 8) | p[off + 3] : 0xFFFFFFFFu;
    };
    size_t fontFileOffset = 0;
    if (be32(0) == 0x74746366u) {  // 'ttcf'
        const uint32_t count = be32(8 /* number of fonts in the TTC */);
        if (ttcIndex < 0 || (uint32_t)ttcIndex >= count) return FONT_ANALYZE_ERROR;
        fontFileOffset = be32(12 /* offsets array */ + 4 * ttcIndex);
        if (fontFileOffset == 0xFFFFFFFFu) return FONT_ANALYZE_ERROR;
    }
    const uint32_t sfntVersion = be32(fontFileOffset);
    if (sfntVersion != 0x00010000u && sfntVersion != 0x4F54544Fu /* OTTO */) {
        return FONT_ANALYZE_ERROR;
    }
    const int numTables = be16(fontFileOffset + 4);
    if (numTables < 0) return FONT_ANALYZE_ERROR;
    size_t os2TableOffset = (size_t)-1;
    for (int i = 0; i < numTables; ++i) {
        const size_t tableOffset = fontFileOffset + 12 /* offset table */
                + (size_t)i * 16 /* table record */;
        if (tableOffset + 12 >= size) return FONT_ANALYZE_ERROR;
        if (be32(tableOffset) == 0x4F532F32u /* 'OS/2' */) {
            const uint32_t off = be32(tableOffset + 8);
            if (off == 0xFFFFFFFFu || off >= size) return FONT_ANALYZE_ERROR;
            os2TableOffset = off;
            break;
        }
    }
    if (os2TableOffset == (size_t)-1) {
        // Couldn't find OS/2 table. use regular style
        return 400u | 0u;
    }
    const int weightFromOS2 = be16(os2TableOffset + 4 /* usWeightClass */);
    const int italicFromOS2 = be16(os2TableOffset + 62 /* fsSelection */) & 1;
    if (weightFromOS2 < 0 || italicFromOS2 < 0) return FONT_ANALYZE_ERROR;
    return (uint32_t)(weight == -1 ? weightFromOS2 : weight)
            | ((italic == -1 ? italicFromOS2 == 1 : italic == 1) ? 0x10000u : 0u);
}

// AOSP Font.Builder.setFontVariationSettings: bake the axes into the FT face
// before any cairo/minikin font derives from it (rendering and measuring
// share the face, so the coordinates stick for both). Axes the font does not
// declare are ignored (AOSP: "If a specified axis name is not defined in the
// font, the settings will be ignored").
static void applyVariationAxes(FT_Face face, const std::vector<FontVariationAxis>& axes) {
    if (axes.empty() || face == nullptr) return;
    FT_MM_Var* mm = nullptr;
    if (FT_Get_MM_Var(face, &mm) != 0 || mm == nullptr) return;
    std::vector<FT_Fixed> coords(mm->num_axis);
    // Seed from the face's current design coordinates so unlisted axes keep
    // their defaults (FT requires the full coordinate vector).
    if (FT_Get_Var_Design_Coordinates(face, mm->num_axis, coords.data()) != 0) {
        std::fill(coords.begin(), coords.end(), 0);
    }
    for (const auto& axis : axes) {
        const int tag = axis.getOpenTypeTagValue();
        for (FT_UInt i = 0; i < mm->num_axis; i++) {
            if ((int)mm->axis[i].tag == tag) {
                coords[i] = (FT_Fixed)(axis.getStyleValue() * 65536.0f);
                break;
            }
        }
    }
    FT_Set_Var_Design_Coordinates(face, mm->num_axis, coords.data());
    FT_Done_MM_Var(ftLibrary, mm);
}

// AOSP FontFamilyFilesResourceEntry + the built per-<font> state one
// Typeface.createFromResources family shares: every entry's bytes, resolved
// style and axes. Typeface::create(family, style) re-selects among entries
// (the AOSP custom-fallback model) and the variants land in styleVariants,
// owned here (no cycle: variants carry only the raw back-pointer, valid for
// the process lifetime of the cached base instance).
struct ResourceFamilyState {
    struct Entry {
        std::shared_ptr<FontData> fontData;
        std::string path;                              // cache/diagnostic key
        int ttcIndex;
        int weight;      // resolved: XML override or the font's own tables
        bool italic;     // resolved: XML override or the font's own tables
        std::vector<FontVariationAxis> axes;
    };
    std::vector<Entry> entries;
    Typeface* styleVariants[4] = {nullptr, nullptr, nullptr, nullptr};
    std::vector<sp<Typeface>> owned;
};

// AOSP Typeface.createFromResources(FamilyResourceEntry, AssetManager, path).
Typeface* Typeface::createFromResources(FontResourcesParser::FamilyResourceEntry* entry,
                                        const std::string& path) {
    if (auto* provider = dynamic_cast<FontResourcesParser::ProviderResourceEntry*>(entry)) {
        const std::string& name = provider->getSystemFontFamilyName();
        if (!name.empty() && hasFontFamily(name)) {
            return create(name, Typeface::NORMAL);
        }
        // Downloadable font: no FontsContract in the port — AOSP serves the
        // DEFAULT while the (async) sync request would be pending.
        return Typeface::DEFAULT;
    }
    auto* filesEntry = dynamic_cast<FontResourcesParser::FontFamilyFilesResourceEntry*>(entry);
    if (filesEntry == nullptr) return nullptr;

    auto& cache = assetTypefaceCache();
    if (sp<Typeface> hit = cache.get(path)) return hit.get();  // AOSP findFromCache
    if (cache.badPaths().count(path)) return nullptr;

    const auto fail = [&](const char* why, const std::string& what) {
        LOGW("createFromResources: %s: %s (family %s)", why, what.c_str(), path.c_str());
        cache.badPaths().insert(path);
        return nullptr;
    };

    auto state = std::make_shared<ResourceFamilyState>();
    for (const auto& fontFile : filesEntry->getEntries()) {
        // AOSP Font.Builder(mgr, filename, false, cookie) throws IOException
        // for a missing file and IllegalArgumentException for bad font data;
        // both fail the whole family (createFromResources -> null).
        auto fontData = openFontFileData(fontFile.getFileName());
        if (!fontData) return fail("font file not found", fontFile.getFileName());
        if (!probeFontBytes(fontData)) return fail("not a font", fontFile.getFileName());

        std::vector<FontVariationAxis> axes;
        if (!fontFile.getVariationSettings().empty()) {
            try {
                axes = FontVariationAxis::fromFontVariationSettings(
                        fontFile.getVariationSettings());
            } catch (const std::invalid_argument& e) {
                return fail(e.what(), fontFile.getVariationSettings());
            }
        }
        const uint32_t packed = analyzeFontStyle(fontData->data(), fontData->size(),
                                                 fontFile.getTtcIndex(), &axes);
        if (packed == FONT_ANALYZE_ERROR) return fail("unreadable sfnt tables", fontFile.getFileName());
        int weight = (int)(packed & 0xFFFFu);
        bool italic = (packed & 0x10000u) != 0;
        // XML declarations override the tables (AOSP readFont defaults are
        // RESOLVE_BY_FONT_TABLE).
        if (fontFile.getWeight() != Typeface::RESOLVE_BY_FONT_TABLE) {
            weight = fontFile.getWeight();
        }
        if (fontFile.getItalic() != FontResourcesParser::FontFileResourceEntry::RESOLVE_BY_FONT_TABLE) {
            italic = fontFile.getItalic() == FontResourcesParser::FontFileResourceEntry::ITALIC;
        }
        state->entries.push_back(ResourceFamilyState::Entry{std::move(fontData),
                fontFile.getFileName(), fontFile.getTtcIndex(), weight, italic, std::move(axes)});
    }

    // AOSP: the family's style is the best match for FontStyle(400, UPRIGHT)
    // among the entries (CustomFallbackBuilder(family).setStyle(best)).
    const FontStyle normal(FontStyle::FONT_WEIGHT_NORMAL, FontStyle::FONT_SLANT_UPRIGHT);
    size_t best = 0;
    int bestScore = FontStyle(state->entries[0].weight,
            state->entries[0].italic ? FontStyle::FONT_SLANT_ITALIC : FontStyle::FONT_SLANT_UPRIGHT)
            .getMatchScore(normal);
    for (size_t i = 1; i < state->entries.size(); ++i) {
        const FontStyle candidate(state->entries[i].weight,
                state->entries[i].italic ? FontStyle::FONT_SLANT_ITALIC : FontStyle::FONT_SLANT_UPRIGHT);
        const int score = candidate.getMatchScore(normal);
        if (score < bestScore) {
            best = i;
            bestScore = score;
        }
    }

    sp<Typeface> tf = new Typeface(std::move(state), (int)best);
    cache.put(path, tf);
    return tf.get();
}

// Resource-family instance: renders entry[entryIndex]; the delegating memory
// ctor builds the face (with the entry's ttc index + baked axes).
Typeface::Typeface(std::shared_ptr<ResourceFamilyState> owner, int entryIndex)
        : Typeface("", owner->entries[entryIndex].weight, owner->entries[entryIndex].italic,
                   owner->entries[entryIndex].fontData, owner->entries[entryIndex].ttcIndex,
                   owner->entries[entryIndex].axes) {
    mResourceFamilyOwner = std::move(owner);
    mResourceFamily = mResourceFamilyOwner.get();
}

// AOSP native_create on a custom family Typeface: resolve the requested style
// against the family's own entries (FontStyle match score), then fake
// nothing — the requested style flags ride on the best-matching entry.
Typeface* Typeface::selectResourceStyle(int style) {
    if (mResourceFamily == nullptr) return this;
    const FontStyle target((style & BOLD) ? FontStyle::FONT_WEIGHT_BOLD : FontStyle::FONT_WEIGHT_NORMAL,
            (style & ITALIC) ? FontStyle::FONT_SLANT_ITALIC : FontStyle::FONT_SLANT_UPRIGHT);
    if (mWeight == target.getWeight() && isItalic() == (target.getSlant() == FontStyle::FONT_SLANT_ITALIC)) {
        return this;
    }
    Typeface*& slot = mResourceFamily->styleVariants[style & 3];
    if (slot != nullptr) return slot;

    int best = 0;
    int bestScore = INT_MAX;
    for (size_t i = 0; i < mResourceFamily->entries.size(); ++i) {
        const auto& e = mResourceFamily->entries[i];
        const FontStyle candidate(e.weight,
                e.italic ? FontStyle::FONT_SLANT_ITALIC : FontStyle::FONT_SLANT_UPRIGHT);
        const int score = candidate.getMatchScore(target);
        if (score < bestScore) {
            best = (int)i;
            bestScore = score;
        }
    }
    const auto& e = mResourceFamily->entries[best];
    sp<Typeface> variant = new Typeface("", target.getWeight(),
            target.getSlant() == FontStyle::FONT_SLANT_ITALIC,
            e.fontData, e.ttcIndex, e.axes);
    variant->mResourceFamily = mResourceFamily;
    mResourceFamily->owned.push_back(variant);
    slot = variant.get();
    return slot;
}

// AOSP Typeface.createFromResources: R.font resource route (raw font file).
// Same cache and loading, but the path comes from the arsc and is opened via
// openNonAsset (zip root path, no assets/ prefix).
Typeface* Typeface::createFromResourcePath(const std::string path) {
    std::string entry = (path.rfind("res/", 0) == 0) ? path.substr(4) : path;

    auto& cache = assetTypefaceCache();
    if (sp<Typeface> hit = cache.get(entry)) return hit.get();
    if (cache.badPaths().count(entry)) return nullptr;

    Asset* asset = App::getInstance().getAssets().openNonAsset(entry.c_str(), Asset::ACCESS_BUFFER);
    return finishAssetTypeface(entry, asset, "createFromResourcePath");
}

Typeface* Typeface::createFromTypefaceWithVariation(
        Typeface* family, const std::vector<FontVariationAxis>& axes) {
    /* AOSP Typeface.java:1086-1101: null family = DEFAULT; the derive shares
     * the source's font blob and carries its style, baking the axes into its
     * OWN FT face (the memory-backed ctor + applyVariationAxes). The count-0
     * LightRefBase start keeps it out of the source's refcount — the caller's
     * sp (Paint::mTypeface) is the first and only owner until handed on. */
    Typeface* base = family != nullptr ? family : sDefaultTypeface;
    if (base == nullptr || base->mFontData == nullptr) {
        // A registry-family (fonts.xml) face has no single blob to re-face;
        // the CTS variation legs always ride a createFromAsset face. Return
        // the base unchanged rather than a style-only clone that would
        // silently drop the axes (a wrong-metrics hazard).
        return base;
    }
    return new Typeface(base->mFamily, base->mWeight, base->mItalic != 0,
                        base->mFontData, base->mFaceIndex, axes);
}

bool Typeface::isSupportedAxes(int axis) {
    /* AOSP Typeface.java:1715-1725: resolve the face's variation-axis tags
     * once (nativeGetSupportedAxes), binary-search afterwards. The port
     * re-opens the blob's FT face transiently — the ctor closes its face
     * after initFace, and a permanent handle would pin FT library state for
     * every asset typeface in the process cache. */
    if (!mSupportedAxesResolved) {
        mSupportedAxesResolved = true;
        mSupportedAxes.clear();
        if (mFontData != nullptr && mFontData->size() > 0) {
            if (ftLibrary == nullptr) FT_Init_FreeType(&ftLibrary);
            FT_Face ftFace = nullptr;
            if (FT_New_Memory_Face(ftLibrary, (const FT_Byte*)mFontData->data(),
                    (FT_Long)mFontData->size(), mFaceIndex, &ftFace) == 0 && ftFace != nullptr) {
                FT_MM_Var* mm = nullptr;
                if (FT_Get_MM_Var(ftFace, &mm) == 0 && mm != nullptr) {
                    for (FT_UInt i = 0; i < mm->num_axis; i++) {
                        mSupportedAxes.push_back((int)mm->axis[i].tag);
                    }
                    std::sort(mSupportedAxes.begin(), mSupportedAxes.end());
                    FT_Done_MM_Var(ftLibrary, mm);
                }
                FT_Done_Face(ftFace);
            }
        }
    }
    return std::binary_search(mSupportedAxes.begin(), mSupportedAxes.end(), axis);
}

Typeface* Typeface::finishAssetTypeface(const std::string& path, Asset* asset, const char* tag) {
    auto& cache = assetTypefaceCache();
    if (asset == nullptr) {
        // Negative cache: the beside-cache bad-path set keeps the miss, so a
        // bad path logs and pays the openNonAsset roundtrip exactly once
        // instead of once per TextView that carries the value.
        LOGW("%s: not found: %s", tag, path.c_str());
        cache.badPaths().insert(path);
        return nullptr;
    }
    // AOSP Font.createBuffer: the STORED pak entry maps straight through (the
    // openFd + fc.map path); only a compressed entry carries the one-time
    // inflated copy inside the Asset. No bytes are copied here — the Typeface
    // (process cache) holds the window for the faces' lazy reads.
    auto fontData = FontData::fromAsset(std::unique_ptr<Asset>(asset));
    if (!fontData) {
        LOGW("%s: empty: %s", tag, path.c_str());
        return nullptr;
    }
    // AOSP Font/TypefaceCompat throw for non-font bytes at creation time; the
    // port's FT_New_Memory_Face reads LAZILY, so an invalid resource (a .xml
    // font entry, a truncated .ttf) would construct fine and explode at first
    // measure. Probe the bytes once up front and fail closed (negative cache).
    if (!probeFontBytes(fontData)) {
        LOGW("%s: not a font: %s", tag, path.c_str());
        cache.badPaths().insert(path);
        return nullptr;
    }
    // AOSP Typeface.Builder(...).build(): a raw resource with no style
    // overrides reports the weight/slant its own OS/2 tables carry
    // (FontFileUtil.analyzeStyle) — a bold raw font resource is BOLD
    // (CTS ResourcesTest.testGetFont_resolveByFontTable).
    const uint32_t packed = analyzeFontStyle(fontData->data(), fontData->size(), 0, nullptr);
    if (packed == FONT_ANALYZE_ERROR) {
        LOGW("%s: unreadable sfnt tables: %s", tag, path.c_str());
        cache.badPaths().insert(path);
        return nullptr;
    }
    sp<Typeface> tf = new Typeface("", (int)(packed & 0xFFFFu), (packed & 0x10000u) != 0, fontData, 0);
    cache.put(path, tf);
    return tf.get();
}

// Memory-backed Typeface (PAK @font / R.font): the bytes live in the FontData
// mapping (pak window, or the Asset's inflated copy for a compressed entry).
// FT_New_Memory_Face reads lazily — mFontData keeps the window mapped for the
// face's (process) lifetime. The MinikinFont serves the same blob, so
// GetFontData() obeys the standard contract without needing a file path.
Typeface::Typeface(const std::string& family, int weight, bool italic,
                   std::shared_ptr<FontData> fontData, int faceIndex,
                   const std::vector<FontVariationAxis>& axes) {
    mWeight = weight;
    mStyle = (weight >= 600 ? BOLD : 0) | (italic ? ITALIC : 0);
    mFaceIndex = faceIndex;
    if (ftLibrary == nullptr) FT_Init_FreeType(&ftLibrary);
    if (!fontData || fontData->size() == 0) { mFamily = family; return; }
    mFontData = fontData;
    FT_Face ftFace = nullptr;
    if (FT_New_Memory_Face(ftLibrary, (const FT_Byte*)fontData->data(),
                           (FT_Long)fontData->size(), faceIndex, &ftFace) || !ftFace) {
        mFontData.reset();  // don't pin a mapping nothing reads
        mFamily = family;
        return;
    }
    applyVariationAxes(ftFace, axes);
    initFace(ftFace, family);
    FT_Done_Face(ftFace);
    // Eagerly build the blob-backed MinikinFont so getMinikinFont() returns it
    // directly (the lazy path groups by file path, which asset fonts lack).
    auto ftFaceRef = std::dynamic_pointer_cast<Cairo::FtFontFace>(mFontFace);
    if (ftFaceRef) {
        mMinikinFont = std::make_shared<FullMinikinFont>(ftFaceRef, fontData, std::string(), faceIndex);
        // And a DEDICATED single-font collection: getFontCollection()'s lazy
        // path resolves by family name against the system registry, which
        // knows nothing about asset/resource fonts (they would silently
        // measure with the default face). Pre-setting skips that lookup.
        mFontCollection = minikin::FontCollection::create(
                {minikin::FontFamily::create({minikin::Font::Builder(mMinikinFont).build()})});
    }
}

// Parse a fonts.xml / font_fallback.xml and populate the registry from it.
// Returns the number of fonts that were actually loaded (existing files only).
int Typeface::loadFromFontsXml(const std::string& fontDir, const std::string& xmlPath) {
    FontConfig cfg = parseFontConfig(xmlPath, fontDir);
    int loaded = 0;
    for (const auto& fam : cfg.families) {
        for (const auto& fnt : fam.fonts) {
            std::ifstream test(fnt.fileName);
            if (!test.good()) { LOGW("font file missing, skip: %s", fnt.fileName.c_str()); continue; }
            sp<Typeface> tf = new Typeface(fam.name, fnt.weight, fnt.italic, fnt.fileName, fnt.index);
            sSystemFontFaces.push_back(tf);
            sSystemFontMap.insert({fnt.fileName, tf});               // unique key per font
            const std::string famKey = !fam.name.empty() ? fam.name : tf->getFamily();
            if (!famKey.empty()) sSystemFontMap.insert({famKey, tf}); // family-name key
            // First registration wins (fonts.xml order): the lang feeds
            // buildFamily's FontFamily locale list id.
            if (!fam.lang.empty()) familyLangs().emplace(famKey, fam.lang);
            ++loaded;
        }
    }
    for (const auto& al : cfg.aliases) {
        auto it = sSystemFontMap.find(al.to);
        if (it != sSystemFontMap.end()) sSystemFontMap.insert({al.name, it->second});
    }
    LOGI("loadFromFontsXml: %d fonts from %s", loaded, xmlPath.c_str());
    return loaded;
}

/*Typeface::Typeface(Cairo::RefPtr<Cairo::FontFace>face) {
    mFontFace = face;
}*/


int Typeface::getWeight()const {
    return mWeight;
}

int Typeface::getStyle() const {
    return mStyle&STYLE_MASK;
}

bool Typeface::isBold() const {
    return (mStyle & BOLD) != 0;
}

bool Typeface::isItalic() const {
    return (mStyle & ITALIC) != 0;
}

std::string Typeface::getFamily()const {
    return mFamily;
}

Cairo::RefPtr<Cairo::FontFace>Typeface::getFontFace()const {
    return mFontFace;
}

std::shared_ptr<minikin::MinikinFont> Typeface::getMinikinFont() const {
    if (!mMinikinFont && mFontFace) {
        auto ftFace = std::dynamic_pointer_cast<Cairo::FtFontFace>(mFontFace);
        if (ftFace) {
            const_cast<Typeface*>(this)->mMinikinFont =
                std::make_shared<FullMinikinFont>(ftFace, mFontData, mFileName, mFaceIndex);
        }
    }
    return mMinikinFont;
}

std::shared_ptr<Cairo::ScaledFont> Typeface::getScaledFont(const minikin::MinikinPaint& paint,
        const minikin::MinikinFont* minikinFont) const {
    // 如果提供了 minikinFont，优先使用它；否则使用 mMinikinFont
    const minikin::MinikinFont* fontToUse = minikinFont;
    if (fontToUse == nullptr) {
        fontToUse = mMinikinFont.get();
    }

    if (fontToUse != nullptr) {
        // 将 MinikinFont 转换为 FullMinikinFont
        const FullMinikinFont* fullFont = dynamic_cast<const FullMinikinFont*>(fontToUse);
        if (fullFont != nullptr) {
            // 使用 paint 获取 ScaledFont（会使用 LRU 缓存）
            return fullFont->getScaledFont(paint);
        }
    }
    return nullptr;
}

std::shared_ptr<minikin::FontCollection> Typeface::getFontCollection() const {
    if (!mFontCollection) {
        // Lazily fetch (or build+cache) this family's collection. Same-family Typefaces
        // share one; only families actually used pay for a FontCollection.
        mFontCollection = collectionForFamily(mFamily);
    }
    return mFontCollection;
}

Typeface* Typeface::create(Typeface*family, int style) {
    if ((style & ~STYLE_MASK) != 0) {
        style = NORMAL;
    }
    if (family == nullptr) {
        family = getDefault();
    }

    // AOSP: a custom (resource/asset) family Typeface resolves the style
    // against its own font entries, not the system registry.
    if (family->mResourceFamily != nullptr) {
        return family->selectResourceStyle(style);
    }

    // Return early if we're asked for the same face/style
    if (family && (family->mStyle == style)) {
        return family;
    }

    Typeface* typeface = family;
    int bestMactched=0;
    for(auto it= sSystemFontMap.begin(); it!= sSystemFontMap.end(); it++) {
        const sp<Typeface>& face = it->second;
        const int match= (face->getStyle()==style)+(face->getFamily().compare(family->getFamily())==0);
        if((face->getStyle()==style)&&(match>bestMactched)) {
            typeface = face.get();
            bestMactched=match;
        }
    }
    LOGV("typeface=%p family=%p name=%s style=[%x/%x] fontfile=%s",typeface,family,
       typeface->mFamily.c_str(),style,typeface->mStyle,typeface->mFileName.c_str());
    return typeface;
}

bool Typeface::hasFontFamily(const std::string& familyName) {
    // AOSP hasFontFamily: sSystemFontMap.containsKey(familyName).
    if (sSystemFontMap.empty()) loadPreinstalledSystemFontMap();
    return sSystemFontMap.find(familyName) != sSystemFontMap.end();
}

Typeface* Typeface::getSystemDefaultTypeface(const std::string& familyName) {
    // fonts.xml registry keys: file names, fonts.xml family names/aliases and
    // the faces' own family names — an exact lookup covers them all. (The
    // fontconfig-era scoring loop and the @font string mangling are retired;
    // app fonts load through Context::getFont / R.font instead.)
    auto it = sSystemFontMap.find(familyName);
    if (it != sSystemFontMap.end()) return it->second.get();
    for (auto& tf : sSystemFontFaces) {  // face family names may list "A;B"
        for (auto& name : TextUtils::split(tf->getFamily(), ";")) {
            if (name == familyName) return tf.get();
        }
    }
    return Typeface::DEFAULT;
}

Typeface* Typeface::create(cdroid::Typeface*family, int weight, bool italic) {
    if (family == nullptr) {
        loadPreinstalledSystemFontMap();
        family = getDefault();
    }
    return createWeightStyle(family, weight, italic);
}

Typeface* Typeface::create(const std::string& familyName,int style) {
    if(sSystemFontMap.empty())
        loadPreinstalledSystemFontMap();
    Typeface*tf = getSystemDefaultTypeface(familyName);
    if(familyName.find("/")!=std::string::npos)return tf;
    return create(tf, style);
}

Typeface* Typeface::defaultFromStyle(int style) {
    return sDefaults[(style&0x03)];
}

Typeface* Typeface::createWeightStyle(Typeface* base,int weight, bool italic) {
    // android-36 Typeface.create(family, weight, italic) contract: the
    // REQUESTED weight/italic ride on the returned instance (rendering
    // resolves the closest concrete font — here the base's own plumbing,
    // shared by copy), identical (base, weight, italic) requests return the
    // SAME instance (the AOSP process typeface cache), and a request equal
    // to the base's own style returns the base. The old body ignored
    // `weight` entirely (same-family italic scan), so any adjusted weight
    // came back unadjusted.
    if (base->getWeight() == weight && base->isItalic() == italic) {
        return base;
    }
    auto& cache = sWeightStyleCache();
    const auto key = std::make_tuple(base, weight, italic);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second.get();

    // The copy starts at mCount 0 and the cache holds the sp — sDefaults[2]/
    // [3] and every weight product live for the process through here (AOSP
    // cache shape; the sp pair keeps the base alive from the copy side too).
    sp<Typeface> tf = new Typeface(*base);
    tf->mWeight = weight;
    tf->mStyle = (weight >= 600 ? BOLD : 0) | (italic ? ITALIC : 0);
    tf->mItalic = italic ? 1 : 0;
    cache.emplace(key, tf);
    return tf.get();
}

void Typeface::setDefault(Typeface* t) {
    sDefaultTypeface = t;
}

Typeface* Typeface::getDefault() {
    return sDefaultTypeface;
}

std::shared_ptr<minikin::FontFamily>Typeface::buildFamily(const std::string&family,const std::vector<sp<Typeface>>&faces){
    std::vector<std::shared_ptr<minikin::Font>> fonts;
    for(auto f:faces){
        if(f->mFamily == family){
            auto ft = std::dynamic_pointer_cast<Cairo::FtFontFace>(f->getFontFace());
            auto minikinFont = std::make_shared<FullMinikinFont>(ft, f->mFontData, f->mFileName, f->mFaceIndex);
            auto font = minikin::Font::Builder(minikinFont).build();
            fonts.push_back(font);
            LOGD("    ->[%d](%s): %s",fonts.size()-1,f->getFamily().c_str(),f->mFileName.c_str());
        }
    }
    // AOSP SystemFonts/FontListParser: <family lang="..."> becomes the family's
    // locale list id (the paint locale is scored against it during fallback
    // selection). Canonicalize first — see canonicalLangTags above. A family
    // without lang keeps kEmptyLocaleListId, byte-identical to the 1-arg
    // create() used before.
    const auto langIt = familyLangs().find(family);
    const std::string langTags = (langIt == familyLangs().end()) ? std::string()
                                                                 : canonicalLangTags(langIt->second);
    const uint32_t localeListId = langTags.empty() ? minikin::kEmptyLocaleListId
                                                   : minikin::registerLocaleList(langTags);
    return minikin::FontFamily::create(localeListId, minikin::FamilyVariant::DEFAULT,
                                        std::move(fonts), false /*isCustomFallback*/,
                                        false /*isDefaultFallback*/);
}
void Typeface::buildSystemFallback() {
    // Build the shared fallback chain: one FontFamily per unique font FILE, in
    // fonts.xml order. These FontFamily objects — and their FullMinikinFont /
    // mmap — are built once and shared by every Typeface's lazily-built
    // FontCollection (see getFontCollection). No per-Typeface FontCollection
    // is built here. (A file listed under several <family> names used to
    // enter the chain once per name; file identity dedups it to one entry
    // and one mmap.)
    auto& chain = fallbackFamilies();
    chain.clear();
    for (auto& tf : sSystemFontFaces) {
        bool dup = false;
        for (auto& e : chain) {
            if (e.file == tf->mFileName) { dup = true; break; }
        }
        if (dup) continue;
        auto fam = buildFamily(tf->mFamily, sSystemFontFaces);
        if (fam && fam->getNumFonts() > 0) {
            chain.push_back({tf->mFamily, tf->mFileName, fam});
            LOGD("fallback family[%zu]: %s (%s)", chain.size() - 1,
                 tf->mFamily.c_str(), tf->mFileName.c_str());
        }
    }
}

// Walk up from the executable looking for a fonts.xml beside the build
// artifacts (build.sh snapshots the host fontconfig into <out>/fonts.xml,
// the same level as cdroid.pak), mirroring App::findSharedPak's probe.
static std::string findFontsXmlNearExecutable() {
#if defined(__linux__)
    char rp[PATH_MAX] = {0};
    if (!realpath("/proc/self/exe", rp)) return std::string();
    std::string dir = rp;
    const size_t slash = dir.find_last_of('/');
    if (slash == std::string::npos) return std::string();
    dir = dir.substr(0, slash);
    // Walk up until the filesystem root (the old <4 hops missed executables
    // nested deeper in the out tree, e.g. src/gui/app/espresso — 5 levels).
    for (; !dir.empty(); ) {
        std::string candidate = dir + "/fonts.xml";
        std::ifstream test(candidate);
        if (test.good()) return candidate;
        const size_t s = dir.find_last_of('/');
        if (s == std::string::npos || s == 0) break;
        dir = dir.substr(0, s);
    }
#endif
    return std::string();
}

void Typeface::loadPreinstalledSystemFontMap() {
    static bool sLoadAttempted = false;  // empty registry must not retry per create()
    if(sSystemFontMap.size() || sLoadAttempted) return;
    sLoadAttempted = true;

    // Prefer an Android fonts.xml / font_fallback.xml (curated named families + ordered
    // fallback chain). Try the explicitly-configured path, the build-tree snapshot
    // next to the executable, then common system locations.
    // There is NO fontconfig fallback anymore (enumeration retired): when no
    // candidate hits, the system font map stays empty and the warning below
    // points at build.sh/genfontsxml.sh, which snapshots the host font set
    // into <out>/fonts.xml at build time.
    bool loadedFromXml = false;
    std::vector<std::string> candidates;
    if (!sFontConfigXml.empty()) candidates.push_back(sFontConfigXml);
    /* $CDROID_FONTS_XML: explicit fonts.xml location, ahead of the search. */
    if (const char* env = getenv("CDROID_FONTS_XML")) candidates.push_back(env);
    candidates.push_back(findFontsXmlNearExecutable());
    /* System install locations, aligned with the shared-pak probe paths. */
    candidates.push_back("/usr/share/cdroid/fonts.xml");
    candidates.push_back("/opt/cdroid/fonts.xml");
    candidates.push_back("/system/etc/font_fallback.xml");
    candidates.push_back("/system/etc/fonts.xml");
    candidates.push_back("/etc/fonts/fonts.xml");
    for (const auto& path : candidates) {
        if (path.empty()) continue;
        std::ifstream test(path);
        if (!test.good()) continue;
        test.close();
        std::string fontDir;
        const size_t slash = path.find_last_of('/');
        fontDir = (slash != std::string::npos) ? path.substr(0, slash + 1) : "./";
        if (loadFromFontsXml(fontDir, path) > 0) {
            loadedFromXml = true;
            break;
        }
    }
    if (!loadedFromXml) {
        LOGW("no fonts.xml found (env CDROID_FONTS_XML / app-bundled / out-root snapshot"
             " / /system/etc); fontconfig enumeration is retired — run build.sh so"
             " scripts/genfontsxml.sh can snapshot the host fonts");
    }
    //loadFromPath("");
    //loadFaceFromResource(mContext);  // optional: also load fonts from the app's pak resources
    buildSystemFallback();

    // 从 sSystemFontFaces 中选择默认字体（已经有 FontCollection）
    if (!sSystemFontFaces.empty()) {
        DEFAULT = sSystemFontFaces[0].get();
        sDefaultTypeface = DEFAULT;
        // 查找 Bold 版本
        for (auto& tf : sSystemFontFaces) {
            if (tf->isBold() && !tf->isItalic()) {
                DEFAULT_BOLD = tf.get();
                break;
            }
        }
        // 如果没找到 Bold，使用 DEFAULT
        if (!DEFAULT_BOLD) {
            DEFAULT_BOLD = DEFAULT;
        }
    } else {
        /* Fail fast: with no usable fonts.xml anywhere the typeface chain
         * has no valid face to stand on — create() would dereference the
         * still-unassigned sDefaultTypeface here, and every text
         * measurement later dereferences a faceless default; both surface
         * as random far-away UB (11-05: /tmp deployments with a bad
         * CDROID_FONTS_XML crashed in Typeface, inflate-garbage and
         * ViewFlinger forms). One clear startup error beats any of that. */
        LOGE("FATAL: no usable fonts.xml (tried CDROID_FONTS_XML=%s, "
             "next to the executable, and the system locations). "
             "Fix the env var or run build.sh/genfontsxml.sh to snapshot "
             "the host fonts.", getenv("CDROID_FONTS_XML") ? : "");
        abort();
    }
    
    SANS_SERIF   = create("sans-serif",NORMAL);
    SERIF        = create("serif",NORMAL);
    MONOSPACE    = create("monospace",NORMAL);

    // 验证 DEFAULT 是否有 FontCollection（getFontCollection 会触发懒构造）
    LOGD("DEFAULT=%p [%s] FontCollection=%p",
         DEFAULT, DEFAULT->mFamily.c_str(), DEFAULT->getFontCollection().get());
    LOGD("DEFAULT_BOLD=%p [%s] FontCollection=%p",
         DEFAULT_BOLD, DEFAULT_BOLD->mFamily.c_str(), DEFAULT_BOLD->getFontCollection().get());

    sDefaults[0]=DEFAULT;
    sDefaults[1]=DEFAULT_BOLD;
    sDefaults[2]=create(nullptr,ITALIC);
    sDefaults[3]=create(nullptr,BOLD_ITALIC);

    LOGD("sDefaults=%p,%p,%p,%p",sDefaults[0],sDefaults[1],sDefaults[2],sDefaults[3]);
    LOGD("DEFAULT=%p [%s] style:%d %s",DEFAULT,DEFAULT->mFamily.c_str(),DEFAULT->getStyle(),DEFAULT->mFileName.c_str());
    LOGD("DEFAULT_BOLD=%p [%s] style:%d %s",DEFAULT_BOLD,DEFAULT_BOLD->mFamily.c_str(),DEFAULT->getStyle(),DEFAULT_BOLD->mFileName.c_str());
    LOGD("SANS_SERIF=%p [%s] style:%d %s",SANS_SERIF,SANS_SERIF->mFamily.c_str(),DEFAULT->getStyle(),SANS_SERIF->mFileName.c_str());
    LOGD("SERIF=%p [%s]style:%d %s",SERIF,SERIF->mFamily.c_str(),DEFAULT->getStyle(),SERIF->mFileName.c_str());
    LOGD("MONOSPACE=%p [%s]style:%d %s",MONOSPACE,MONOSPACE->mFamily.c_str(),DEFAULT->getStyle(),MONOSPACE->mFileName.c_str());
}

}
