#ifndef CDROID_DRAWABLE_ICON_H
#define CDROID_DRAWABLE_ICON_H

#include <core/cdroidefs.h>
#include <core/attributeset.h>   // cdroid::RefPtr (the shared_ptr alias)
#include <string>
#include <vector>
#include <cairomm/surface.h>

namespace cdroid {

class Context;
class Drawable;
class ColorStateList;

/* android.graphics.drawable.Icon (API 23+, android-36 Icon.java) — an
 * immutable reference to an icon payload: a drawable resource, a bitmap,
 * raw encoded bytes, or a URI. Widgets take Icons in their RemotableViewMethod
 * setters (AnalogClock setDial/setHourHand/...); loadDrawable(Context*)
 * materializes the payload into an owned Drawable*.
 *
 * Port notes:
 *  - Bitmap is Cairo::ImageSurface (the house Bitmap alias).
 *  - TYPE_RESOURCE keeps the creating Context (in-process there is exactly
 *    one); the (resPackage, resId) factory stores the package for parity.
 *  - TYPE_URI: content:// URIs have no ContentResolver here — those load to
 *    nullptr with a log; plain file paths decode through ImageDecoder.
 *  - Tint: setTintList(ColorStateList)/setTint(int rgb) + setTintBlendMode
 *    (int face, the port-wide BlendMode encoding); loadDrawable mutates the
 *    result and applies them when any is set, as upstream does. */
class CDROID_PUBLIC_API Icon {
public:
    static constexpr int TYPE_BITMAP              = 1;
    static constexpr int TYPE_RESOURCE            = 2;
    static constexpr int TYPE_DATA                = 3;
    static constexpr int TYPE_URI                 = 4;
    static constexpr int TYPE_ADAPTIVE_BITMAP     = 5;
    static constexpr int TYPE_URI_ADAPTIVE_BITMAP = 6;

    /* android-36 Icon.java factories — each returns an owned Icon*. */
    static Icon* createWithResource(Context* context, int resId);
    static Icon* createWithResource(const std::string& resPackage, int resId);
    static Icon* createWithBitmap(Cairo::RefPtr<Cairo::ImageSurface> bits);
    static Icon* createWithAdaptiveBitmap(Cairo::RefPtr<Cairo::ImageSurface> bits);
    static Icon* createWithData(const std::vector<uint8_t>& data, int offset, int length);
    static Icon* createWithContentUri(const std::string& uri);
    static Icon* createWithFilePath(const std::string& path);

    /* Out-of-line: the deleting-destructor symbol belongs in libcdroid
     * (visibility-hidden build hygiene). No raw resources — the bitmap and
     * tint list are RefPtr (self-releasing), the Context is borrowed. */
    ~Icon();

    /* android-36 Icon.java:372-383 — materialize the payload; the returned
     * Drawable* is owned by the caller. Tint is applied under mutate() when
     * set. Null when the payload cannot load (e.g. a content:// URI). */
    Drawable* loadDrawable(Context* context) const;

    int getType() const { return mType; }
    int getResId() const { return mResId; }
    const std::string& getResPackage() const { return mResPackage; }
    Cairo::RefPtr<Cairo::ImageSurface> getBitmap() const { return mBitmap; }
    const uint8_t* getDataBytes() const { return mData.data(); }
    int getDataOffset() const { return mDataOffset; }
    int getDataLength() const { return mDataLength; }
    const std::string& getUriString() const { return mUriString; }

    /* Tint record (applied by loadDrawable; setTint is the rgb shorthand —
     * android-36 builds a single-color ColorStateList from it). */
    void setTintList(const RefPtr<ColorStateList>& tintList);
    void setTint(int rgb);
    void setTintBlendMode(int blendMode);
    const RefPtr<ColorStateList>& getTintList() const { return mTintList; }
    int getTintBlendMode() const { return mTintBlendMode; }
    bool hasTint() const { return mTintList != nullptr || mTintBlendMode != -1; }

    /* Structural equality (type + payload + tint), the assertable face of
     * android-36 Icon.equals. */
    bool equals(const Icon* other) const;

private:
    explicit Icon(int type);

    Drawable* loadDrawableInner(Context* context) const;

    int mType;
    Cairo::RefPtr<Cairo::ImageSurface> mBitmap;   // BITMAP / ADAPTIVE_BITMAP
    Context* mContext = nullptr;                  // RESOURCE: creating context
    std::string mResPackage;                      // RESOURCE
    int mResId = 0;                               // RESOURCE
    std::vector<uint8_t> mData;                   // DATA
    int mDataOffset = 0;
    int mDataLength = 0;
    std::string mUriString;                       // URI / URI_ADAPTIVE
    RefPtr<ColorStateList> mTintList;
    int mTintBlendMode = -1;                      // -1 == unset (Java null)
};

} // namespace cdroid

#endif // CDROID_DRAWABLE_ICON_H
