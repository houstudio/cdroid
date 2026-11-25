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
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  0211-1301  USA
 *********************************************************************************/
//
// TypedArray — the CDROID-facing typed attribute view over a resolved styleable
// set, the C++ counterpart of android.util.TypedArray. Split out of androidfw's
// resourcetypes.h into gui/core because it is the consumer-side API: its
// high-level getters (getDrawable/getColorStateList) reach back into
// cdroid::Assets/Context, so it belongs with the cdroid layer, not the pure
// androidfw resource-format library.
//
// The low-level resolver it wraps (AssetManager2 + AttributeResolution) is
// androidfw (the AM2 switch retired restable); the binary-format value types
// ResXMLTree) stay in androidfw/resourcetypes.h.
//
#ifndef __TYPED_ARRAY_H__
#define __TYPED_ARRAY_H__
#include <core/cdroidefs.h>

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <memory>
#include <new>                      // placement new (mThemeBuf)
#include <type_traits>              // aligned_storage (mThemeBuf)
#include <content/typedvalue.h>     // TypedValue (peekValue/getValue out-param)
#include <content/resources.h>      // Resources::Theme (mTheme value semantics)

namespace cdroid {

class AssetManager2;   // androidfw/assetmanager2.h — opaque here (pointer member)
class ResXMLTree;      // androidfw/resourcetypes.h — opaque pointer
struct StyledAttr;     // androidfw/resourcetypes.h — opaque pointer members

// AM2 switch bridge: convert one AttributeResolution wire-format block
// (androidfw::ApplyStyle/ResolveAttrs/RetrieveAttributes output — the AOSP
// TypedArray mData layout) into the StyledAttr[] this class consumes.
// `values` holds `count` slots of STYLE_NUM_ENTRIES uint32_t each.
void styledAttrsFromBlocks(const uint32_t* values, size_t count, StyledAttr* out);
class Resources;     // cdroid::Resources — the AOSP mResources holder (loadDrawable/...)
// cdroid::Theme (AM2) — opaque here (AOSP mTheme; ?attr resolution)
class Drawable;
class ColorStateList;
class Typeface;

class CDROID_PUBLIC_API TypedArray {
public:
    // theme: AOSP TypedArray(@Nullable Theme) — borrowed for the constructor
    // only; the raw engine handle is copied out (the view itself is stack-side
    // at every call site and must not outlive it).
    // The engine parameter is the AM2 (string pools by cookie + the
    // name->id lookup pathToResourceId uses).
    // Non-owning (StyledAttr* must outlive this TypedArray).
    TypedArray(const AssetManager2* am2, const StyledAttr* vals, size_t count,
               const ResXMLTree* xmlSrc = nullptr, float density = 1.0f,
               const Resources* res = nullptr, const Resources::Theme* theme = nullptr);
    // Owning (StyledAttr contents copied into a recycled element buffer;
    // mVals points into mOwned — AOSP TypedArray.obtain/resize semantics:
    // the pooled arrays only grow, so warm inflation allocates no BUFFERS,
    // only the shell object itself).
    TypedArray(const AssetManager2* am2, const std::vector<StyledAttr>& vals,
               const ResXMLTree* xmlSrc = nullptr, float density = 1.0f,
               const Resources* res = nullptr, const Resources::Theme* theme = nullptr);
    // Not copyable (AOSP never copies a TypedArray; the recycled buffer
    // must not end up shared by two arrays).
    TypedArray(const TypedArray&) = delete;
    TypedArray& operator=(const TypedArray&) = delete;
    ~TypedArray();

    // --- AOSP TypedArray.obtain()/recycle() (shell pool; see TypedArrayPtr) ---
    // Pop a recycled shell and re-target it in place (warm path: no allocation,
    // the StyledAttr buffer comes from the styledRecycle pool as before), or
    // allocate a fresh one. The argument lists mirror the two constructors.
    static TypedArrayPtr obtain(const AssetManager2* am2, const StyledAttr* vals, size_t count,
                                const ResXMLTree* xmlSrc = nullptr, float density = 1.0f,
                                const Resources* res = nullptr, const Resources::Theme* theme = nullptr);
    static TypedArrayPtr obtain(const AssetManager2* am2, const std::vector<StyledAttr>& vals,
                                const ResXMLTree* xmlSrc = nullptr, float density = 1.0f,
                                const Resources* res = nullptr, const Resources::Theme* theme = nullptr);
    // AOSP TypedArray.recycle(): reset this shell and hand it to the bounded
    // shell pool; deleted on overflow (VelocityTracker::recycle /
    // ViewLocationHolder::recycle idiom). Called by TypedArrayPtr's deleter.
    void recycle();
    size_t length() const { return mCount; }   // AOSP TypedArray.length()
    bool hasValue(size_t idx) const;
    bool hasValueOrEmpty(size_t idx) const;
    // AOSP TypedArray pattern: iterate only over SET indices (not all COUNT).
    size_t getIndexCount() const;
    size_t getIndex(size_t n) const;  // nth set index (0..getIndexCount()-1)

    // Typed value getters (low-level; aligned with Android.util.TypedArray).
    int32_t  getInt(size_t idx, int32_t def) const;
    int32_t  getInteger(size_t idx, int32_t def) const;  // Android alias of getInt
    bool     getBoolean(size_t idx, bool def) const;
    float    getFloat(size_t idx, float def) const;
    uint32_t getColor(size_t idx, uint32_t def) const;
    float    getDimension(size_t idx, float def) const;
    int32_t  getDimensionPixelOffset(size_t idx, int32_t def) const;
    int32_t  getDimensionPixelSize(size_t idx, int32_t def) const;
    int32_t  getLayoutDimension(size_t idx, int32_t def) const;
    float    getFraction(size_t idx, int base, int pbase, float def) const;
    uint32_t getResourceId(size_t idx, uint32_t def) const;
    std::string getString(size_t idx) const;
    // u16 door (mirrors Context::getText vs getString: text = UTF-16, string
    // = UTF-8). TextView's android:text inflation rides this straight into
    // setText(u16) with no transcoding; getString stays the UTF-8 face for
    // identifier-ish attrs (fontFamily/digits/format patterns).
    std::u16string getText(size_t idx) const;
    // AOSP getNonResourceString: the string only when it does NOT come from a
    // resource pool (for us: an AXML-inline string).
    std::string getNonResourceString(size_t idx) const;
    std::vector<std::string> getTextArray(size_t idx) const;
    Typeface* getFont(size_t idx) const;
    int       getType(size_t idx) const;        // TypedValue.type, or -1
    // AOSP TypedArray.getValue(int, TypedValue) / peekValue(int): the typed
    // value as a TypedValue (the android.util container). The Res_value
    // plumbing stays inside TypedArray, converted at the StyledAttr boundary.
    bool      peekValue(size_t idx, TypedValue* out) const;
    bool      getValue(size_t idx, TypedValue* out) const;
    // AOSP TypedArray.getChangingConfigurations(): mask of the configuration
    // parameters for which values in this array may change (?attr/refs),
    // requiring re-resolution — OR of the per-entry typeSpec bits, converted
    // to the Java CONFIG_* face (AOSP calculateChangingConfigurations shape).
    int       getChangingConfigurations() const;
    // AOSP extractThemeAttrs(): the ?attr (TYPE_ATTRIBUTE) ids this array
    // carries, one slot per entry (0 where the entry is not a theme attr),
    // kept by drawable constant states for Theme re-resolution (applyTheme).
    // Empty vector when the array holds no theme attrs (AOSP returns null).
    // Unlike AOSP the entries are NOT nulled afterwards: AOSP resolves ?attr
    // once at obtain time and re-reads in applyTheme, while CDROID's getters
    // resolve ?attr lazily through mTheme on every call, so clearing them
    // here would drop values nothing re-reads.
    std::vector<int> extractThemeAttrs() const;
    // AOSP extractThemeAttrs(@Nullable int[] scrap): reuse the caller's array
    // when it already matches length() (AOSP Arrays.fill(attrs, 0)).
    std::vector<int> extractThemeAttrs(std::vector<int>& scrap) const;
    // High-level resource access — delegate to the owning Resources (AOSP
    // AOSP TypedArray.getResources(): the owning Resources (for openRawResource,
    // getValue, DisplayMetrics — everything updateStateFromTypedArray needs).
    const Resources& getResources() const { return *mResources; }
    // TypedArray holds Resources mResources; getters call mResources.loadDrawable/
    // loadComplexColor). getDrawable returns a raw Drawable* (freshly new'd,
    // caller takes ownership). getColorStateList returns a shared_ptr (RefPtr):
    // ColorStateList is a shared/cached resource, so the returned shared_ptr
    // shares ownership with the loader cache.
    Drawable* getDrawable(size_t idx) const;
    // AOSP TypedArray.getDrawableForDensity(index, density): a non-zero
    // density routes the nested load through
    // Resources.getDrawableForDensity(id, density, theme).
    Drawable* getDrawableForDensity(size_t idx, int density) const;
    std::shared_ptr<ColorStateList> getColorStateList(size_t idx) const;
private:
    // Internal access speaks TypedValue everywhere; Res_value (androidfw) is
    // converted exactly once at the StyledAttr boundary (typedarray.cc glue).
    bool get(size_t idx, TypedValue* out) const;
    // Resolve TYPE_REFERENCE/ATTRIBUTE/DYNAMIC_* to the referenced resource's
    // final value via the owning Resources (AOSP TypedArray resolves refs in
    // getValue). Non-reference values pass through unchanged.
    bool getResolved(size_t idx, TypedValue* out) const;
    // In-place re-target of a recycled (reset) shell from obtain(); the two
    // forms mirror the two constructors, minus construction.
    void retarget(const AssetManager2* am2, const StyledAttr* vals, size_t count,
                  const ResXMLTree* xmlSrc, float density,
                  const Resources* res, const Resources::Theme* theme);
    void retarget(const AssetManager2* am2, const std::vector<StyledAttr>& vals,
                  const ResXMLTree* xmlSrc, float density,
                  const Resources* res, const Resources::Theme* theme);
    const AssetManager2*    mAm;      // engine (string pools / id lookups)
    std::vector<StyledAttr> mOwned;  // owning buffer (empty = non-owning); by-value so the
                                     // shell's own allocation carries it (no extra heap object)
    const StyledAttr*       mVals;
    size_t                  mCount;
    const ResXMLTree*       mXml;
    float                   mDensity;
    Resources const*        mResources; // owning Resources (AOSP mResources); nullable
    // AOSP TypedArray.mTheme (@Nullable): a copy of the theme view — the view
    // itself is stack-side at the construction sites, so a value snapshot is
    // kept (cheap: engine pointer + Resources&). Absent when the TypedArray
    // was created without one (obtainTypedArray). Resources::Theme has a
    // private ctor and a reference member (no default construction), so the
    // slot is raw storage placement-new'd from the caller's view; mHasTheme
    // gates every access and ~TypedArray destroys it. Zero allocations — the
    // old shared_ptr snapshot cost a make_shared block per obtain.
    std::aligned_storage<sizeof(Resources::Theme), alignof(Resources::Theme)>::type mThemeBuf;
    bool mHasTheme = false;

    // The theme snapshot, or nullptr when this array was obtained without one.
    const Resources::Theme* themeView() const {
        return mHasTheme ? reinterpret_cast<const Resources::Theme*>(&mThemeBuf) : nullptr;
    }
    // Construct the theme snapshot from the caller's stack-side view (no-op when null).
    void setThemeSnapshot(const Resources::Theme* theme) {
        if (theme != nullptr) {
            new (static_cast<void*>(&mThemeBuf)) Resources::Theme(*theme);
            mHasTheme = true;
        }
    }
    void destroyThemeSnapshot() {
        if (mHasTheme) {
            reinterpret_cast<const Resources::Theme*>(&mThemeBuf)->~Theme();
            mHasTheme = false;
        }
    }
};

} // namespace cdroid
#endif // __TYPED_ARRAY_H__
