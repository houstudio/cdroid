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
#ifndef __TYPEFACE_H__
#define __TYPEFACE_H__
#include <core/cdroidefs.h>
#include <string>
namespace cdroid{ class Asset; }  // content/asset.h (finishAssetTypeface param, fwd-only here)
#include <unordered_map>
#include <vector>
#include <memory>
#include <cairomm/scaledfont.h>
#include <cairomm/surface.h>
#include <core/fontvariationaxis.h>
#include <content/fontresourcesparser.h>  // createFromResources entry types (fwd-only header)
#include <utils/LightRefBase.h>   // LightRefBase<Typeface> — the Animation-campaign refcount seam
#include <utils/StrongPointer.h>  // sp<Typeface>
namespace minikin{
    class FontFamily;
    class FontCollection;
    class MinikinFont;
    class MinikinPaint;
}
namespace cdroid{
class Context;
class FontData;  // core/typeface.cc (blob holder: Asset-backed mmap font bytes)
class CDROID_PUBLIC_API FontFamily{};
/* AOSP Typeface has no explicit lifetime API — GC owns it; every Java holder
 * (Paint.mTypeface, TypefaceSpan) is a STRONG reference. The port translates
 * with the Animation/Animator idiom: Typeface carries an intrusive refcount
 * (LightRefBase) and every framework holder keeps sp<Typeface>; public
 * factories still return the RAW pointer (app code — 128 call sites, 226
 * files — compiles unchanged), safe because a strong holder owns the object
 * behind it. System-registry faces stay sp-held for the process (AOSP's
 * static-final caches are leak-by-design); only the asset/resource per-path
 * cache evicts (the AOSP 16-entry sDynamicTypefaceCache). */
class CDROID_PUBLIC_API Typeface : public LightRefBase<Typeface>{
public:
    static constexpr bool ENABLE_LAZY_TYPEFACE_INITIALIZATION=true;
    static constexpr int RESOLVE_BY_FONT_TABLE = -1;
    static constexpr const char*DEFAULT_FAMILY = "sans-serif";
    enum Style{
        NORMAL = 0,
        BOLD   = 1,
        ITALIC = 2,
        BOLD_ITALIC = 3
    };
    /** The default NORMAL typeface object */
    static Typeface* DEFAULT;

    static Typeface* DEFAULT_BOLD;
    /** The NORMAL style of the default sans serif typeface. */
    static Typeface* SANS_SERIF;
    /** The NORMAL style of the default serif typeface. */
    static Typeface* SERIF;
    /** The NORMAL style of the default monospace typeface. */
    static Typeface* MONOSPACE;
    // AOSP Typeface.getDefault(): public @NonNull — "the default NORMAL
    // typeface object" (returns sDefaults[NORMAL]). Paint's null-face
    // fallback resolves through here.
    static Typeface* getDefault();
    /* INTERNAL (the asset LRU's eviction hook; no app should call this):
     * the death-chain purge — see ~Typeface's note for why it lives at
     * eviction time instead of destruction. */
    void purgeCachesAtEviction();
private:
    static constexpr int STYLE_MASK  = 0x03;
    static std::string mFallbackFamilyName;
    static std::string sFontConfigXml;  // optional Android fonts.xml/font_fallback.xml path
    std::string mFamily;
    std::string mFileName;
    int mFaceIndex = 0;
    int mStyle;
    int mWeight;
    int mItalic;
    Cairo::RefPtr<Cairo::FontFace>mFontFace;
    mutable std::shared_ptr<minikin::FontCollection>mFontCollection;
    std::shared_ptr<minikin::MinikinFont> mMinikinFont;
    // The font bytes backing every FT_Face of this Typeface (file mmap or pak
    // window). FT memory faces read lazily, so the blob must outlive them:
    // the cairo font face carries a FontData user_data reference (initFace)
    // and the MinikinFont/ResourceFamilyState hold shared_ptrs — the blob
    // dies with its last reader.
    std::shared_ptr<FontData> mFontData;
    // isSupportedAxes cache (AOSP mSupportedAxes, null-until-first-query).
    std::vector<int> mSupportedAxes;
    bool mSupportedAxesResolved = false;
    // <font-family> resource state (typeface.cc). The base instance (built by
    // createFromResources) owns it; its style variants and itself reach it
    // through the raw pointer — lifetime is the process typeface cache.
    std::shared_ptr<struct ResourceFamilyState> mResourceFamilyOwner;
    struct ResourceFamilyState* mResourceFamily = nullptr;
    static cdroid::Context*mContext;
    static std::string mSystemLang;
    static Typeface* sDefaultTypeface;
    static Typeface* sDefaults[4];
    // One counting system per object (the AnimatorSet lesson): the refcount is
    // the ONLY owner of delete now — sp holders all the way down, no
    // shared_ptr<Typeface> anywhere (that pair would double-free).
    static std::vector<sp<Typeface>> sSystemFontFaces;
    static std::unordered_map<std::string, sp<Typeface>> sSystemFontMap;
    static std::unordered_map<std::string,std::vector<FontFamily>>systemFallbackMap;
private:
    /* Weight-style copies (createWeightStyle) share the cairo face/collection
     * and start at mCount 0 — the explicit LightRefBase base init keeps the
     * copy OUT of the source's refcount (the Animation precedent). */
    Typeface(const Typeface&);
    friend class LightRefBase<Typeface>;   // decStrong deletes; dtor stays private
    friend uint64_t assetTypefaceCacheBytes();   // typeface.cc: CacheRegistry accounting (reads mFontData)
    static void setDefault(Typeface* t);
    static bool hasFontFamily(const std::string&familyName);
    static Typeface* createWeightStyle(Typeface* base,int weight, bool italic);
    static Typeface* getSystemDefaultTypeface(const std::string& familyName);
    //Typeface(Cairo::RefPtr<Cairo::FontFace>face);
    // Build a Typeface directly from font fields (Android fonts.xml path) — no fontconfig.
    // If `family` is empty (a fallback <family lang=...>), the real family is read from the
    // font file's family_name so buildSystemFallback/buildFamily can group it correctly.
    Typeface(const std::string& family, int weight, bool italic, const std::string& fileName, int faceIndex);
    // Memory-backed Typeface (e.g. PAK @font): font bytes live in the FontData
    // mapping held by this instance (AOSP Font.createBuffer mmap model).
    // `axes` are baked into the FT face at creation (AOSP Font.Builder
    // variations: resource fonts carry theirs per <font> entry).
    Typeface(const std::string& family, int weight, bool italic,
             std::shared_ptr<FontData> fontData, int faceIndex,
             const std::vector<FontVariationAxis>& axes = {});
    // Resource-family instance (Typeface::createFromResources): renders
    // entry[entryIndex] of the parsed <font-family>. Only the cached base
    // instance owns the shared state; style variants created by
    // selectResourceStyle() carry the raw pointer (state lifetime = base
    // instance = process cache).
    Typeface(std::shared_ptr<struct ResourceFamilyState> owner, int entryIndex);
    // AOSP native_create on a custom family Typeface: re-resolve the style
    // against the family's own entries (FontStyle match score), cached per
    // style in the family state.
    Typeface* selectResourceStyle(int style);
    static int loadFromFontsXml(const std::string& fontDir, const std::string& xmlPath);
    ~Typeface();   // purge the port scaled-font LRU + minikin caches (not virtual: LightRefBase deletes statically)
    static std::shared_ptr<minikin::FontFamily>buildFamily(const std::string&family,const std::vector<sp<Typeface>>&faces);
public:
    int getWeight()const;
    int getStyle() const;
    bool isBold() const;
    bool isItalic() const;
    std::string getFamily()const;
    Cairo::RefPtr<Cairo::FontFace>getFontFace()const;
    std::shared_ptr<minikin::MinikinFont> getMinikinFont() const;
    std::shared_ptr<Cairo::ScaledFont> getScaledFont(const minikin::MinikinPaint&,
            const minikin::MinikinFont* minikinFont = nullptr) const;
    std::shared_ptr<minikin::FontCollection> getFontCollection() const;
    // ScaledFont cache statistics
    static void setContext(cdroid::Context*);
    static void setFallback(const std::string&);
    // Optional: set an Android fonts.xml / font_fallback.xml path. If set and the file
    // exists, loadPreinstalledSystemFontMap() uses it (curated named families + fallback
    // chain) instead of fontconfig. Unset/missing => fontconfig (no behavior change).
    static void setFontConfigXml(const std::string& path);
    //static Typeface* createFromResources(cdroid::Context*context,const std::string& path);
    static void buildSystemFallback();
    //static Typeface* findFromCache(AssetManager mgr, const std::string& path);
    static Typeface* create(const std::string& familyName,int style);
    static Typeface* create(Typeface* family,int style);
    static Typeface* create(Typeface* family,int weight, bool italic);
    static Typeface* defaultFromStyle(int style);
    static Typeface* createFromAsset(const std::string path);
    // AOSP Typeface.createFromResources: the R.font/<name> resource route.
    // The arsc value for a raw ttf font resource is the pak-relative file
    // path; loaded via AssetManager.openNonAsset (zip root path, no assets/
    // prefix) and cached per path like createFromAsset.
    static Typeface* createFromResourcePath(const std::string path);
    // AOSP Typeface.createFromResources(FamilyResourceEntry, AssetManager,
    // path): the <font-family> xml route — builds one Typeface per document
    // holding every <font> entry, cached under the xml path (findFromCache
    // parity). A provider entry resolves to its systemFontFamilyName or
    // DEFAULT (no FontsContract in the port). Returns null for families with
    // unusable font files (AOSP IllegalArgumentException -> null).
    static Typeface* createFromResources(FontResourcesParser::FamilyResourceEntry* entry,
                                         const std::string& path);
    /* AOSP Typeface.createFromTypefaceWithVariation (Typeface.java:1086):
     * derive a new Typeface from `family` with the variation axes baked into
     * its face — shares the source's font bytes (the memory-backed blob),
     * own FT face + coordinates. A null family means DEFAULT. Axes the font
     * does not declare are ignored at the FT layer (applyVariationAxes);
     * callers filter with isSupportedAxes first (Paint's contract). */
    static Typeface* createFromTypefaceWithVariation(
            Typeface* family, const std::vector<FontVariationAxis>& axes);
    /* AOSP Typeface.isSupportedAxes (Typeface.java:1715): does this face
     * declare the variation axis tag? Lazily resolved from the FT MM table
     * and cached (AOSP mSupportedAxes). Only memory-backed faces carry a
     * queryable blob — family-registry faces resolve against their file
     * paths; those report no axes (nothing today queries them). */
    bool isSupportedAxes(int axis);
    static void loadPreinstalledSystemFontMap();
    void initFace(FT_Face ftFace, const std::string& family);
private:
    // Shared tail of the two pak-font factories: adopt the Asset's mapping as
    // the FontData blob, build the memory-backed face, store it per path.
    static Typeface* finishAssetTypeface(const std::string& path, Asset* asset, const char* tag);
};

class CDROID_PUBLIC_API FontStyle {
public:
    static constexpr int FONT_WEIGHT_MIN  = 1;
    static constexpr int FONT_WEIGHT_THIN = 100;
    static constexpr int FONT_WEIGHT_EXTRA_LIGHT = 200;
    static constexpr int FONT_WEIGHT_LIGHT  = 300;
    static constexpr int FONT_WEIGHT_NORMAL = 400;
    static constexpr int FONT_WEIGHT_MEDIUM = 500;
    static constexpr int FONT_WEIGHT_SEMI_BOLD = 600;
    static constexpr int FONT_WEIGHT_BOLD = 700;
    static constexpr int FONT_WEIGHT_EXTRA_BOLD = 800;
    static constexpr int FONT_WEIGHT_BLACK = 900;
    static constexpr int FONT_WEIGHT_MAX   = 1000;
    static constexpr int FONT_SLANT_UPRIGHT= 0;
    static constexpr int FONT_SLANT_ITALIC = 1;
private:
    int mWeight;
    int mSlant;
public:
    FontStyle() {
        mWeight = FONT_WEIGHT_NORMAL;
        mSlant = FONT_SLANT_UPRIGHT;
    }
    // AOSP FontStyle(int weight, int slant)
    FontStyle(int weight, int slant) : mWeight(weight), mSlant(slant) {}
    int getWeight()const{
        return mWeight;
    }
    // AOSP FontStyle.getMatchScore: weight distance in hundreds plus a slant
    // penalty of 2 (lower is better; the first minimum wins ties).
    int getMatchScore(const FontStyle& o) const {
        const int dw = getWeight() > o.getWeight() ? getWeight() - o.getWeight()
                                                   : o.getWeight() - getWeight();
        return dw / 100 + (getSlant() == o.getSlant() ? 0 : 2);
    }
    int getSlant()const {
        return mSlant;
    }
};

}

#endif
