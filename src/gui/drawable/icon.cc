#include <drawable/icon.h>
#include <drawable/adaptiveicondrawable.h>
#include <drawable/bitmapdrawable.h>
#include <drawable/colorstatelist.h>
#include <drawable/drawable.h>
#include <core/context.h>
#include <codecs/imagedecoder.h>
#include <porting/cdlog.h>
#include <sstream>
#include <fstream>

namespace cdroid {

Icon::Icon(int type)
    : mType(type) {
}

Icon::~Icon() {
    // RefPtr members self-release; mContext is borrowed, never freed here.
}

Icon* Icon::createWithResource(Context* context, int resId) {
    // android-36 Icon.java: createWithResource(Context, int) derives the
    // resource package from the context (equals and parcel both carry it).
    Icon* icon = new Icon(TYPE_RESOURCE);
    icon->mContext = context;
    if (context != nullptr) icon->mResPackage = context->getPackageName();
    icon->mResId = resId;
    return icon;
}

Icon* Icon::createWithResource(const std::string& resPackage, int resId) {
    Icon* icon = new Icon(TYPE_RESOURCE);
    icon->mResPackage = resPackage;
    icon->mResId = resId;
    return icon;
}

Icon* Icon::createWithBitmap(Cairo::RefPtr<Cairo::ImageSurface> bits) {
    Icon* icon = new Icon(TYPE_BITMAP);
    icon->mBitmap = bits;
    return icon;
}

Icon* Icon::createWithAdaptiveBitmap(Cairo::RefPtr<Cairo::ImageSurface> bits) {
    // ADAPTIVE vs plain rides the mask layout (safe-zone scaling +
    // background inset), which is an AdaptiveIconDrawable inflation concern;
    // the payload is the same bitmap.
    Icon* icon = new Icon(TYPE_ADAPTIVE_BITMAP);
    icon->mBitmap = bits;
    return icon;
}

Icon* Icon::createWithData(const std::vector<uint8_t>& data, int offset, int length) {
    Icon* icon = new Icon(TYPE_DATA);
    icon->mData = data;
    icon->mDataOffset = offset;
    icon->mDataLength = length;
    return icon;
}

Icon* Icon::createWithContentUri(const std::string& uri) {
    Icon* icon = new Icon(TYPE_URI);
    icon->mUriString = uri;
    return icon;
}

Icon* Icon::createWithFilePath(const std::string& path) {
    // android-36 createWithFilePath: the file path becomes a URI-string icon.
    Icon* icon = new Icon(TYPE_URI);
    icon->mUriString = "file://" + path;
    return icon;
}

Drawable* Icon::loadDrawableInner(Context* context) const {
    switch (mType) {
    case TYPE_RESOURCE:
        // AOSP resolves through the icon's own Resources (package-scoped);
        // in-process the creating context and the caller are one package, so
        // the passed context resolves equally.
        return (mContext != nullptr ? mContext : context)->getDrawable(mResId);
    case TYPE_BITMAP:
        if (mBitmap) return new BitmapDrawable(mBitmap);
        return nullptr;
    case TYPE_ADAPTIVE_BITMAP:
        // android-36: the adaptive bitmap scales into the safe zone as the
        // foreground layer over a null background.
        if (mBitmap) return new AdaptiveIconDrawable(nullptr, new BitmapDrawable(mBitmap));
        return nullptr;
    case TYPE_DATA: {
        if (mData.empty()) return nullptr;
        std::string bytes((const char*) mData.data() + mDataOffset,
                (size_t) mDataLength);
        std::istringstream input(bytes);
        Cairo::RefPtr<Cairo::ImageSurface> bitmap =
                ImageDecoder::loadImage(input);
        return bitmap ? new BitmapDrawable(bitmap) : nullptr;
    }
    case TYPE_URI:
    case TYPE_URI_ADAPTIVE_BITMAP: {
        const std::string& uri = mUriString;
        if (uri.rfind("file://", 0) == 0) {
            std::ifstream input(uri.substr(7), std::ios::binary);
            Cairo::RefPtr<Cairo::ImageSurface> bitmap =
                    ImageDecoder::loadImage(input);
            return bitmap ? new BitmapDrawable(bitmap) : nullptr;
        }
        // content:// needs a ContentResolver + a grant check — not ported.
        LOGW("Icon: content URIs are not loadable in-process (%s)", uri.c_str());
        return nullptr;
    }
    default:
        return nullptr;
    }
}

Drawable* Icon::loadDrawable(Context* context) const {
    // android-36 Icon.java:372-383 — tint applies under mutate() when set.
    Drawable* result = loadDrawableInner(context);
    if (result != nullptr && hasTint()) {
        result->mutate();
        if (mTintList != nullptr) result->setTintList(mTintList);
        result->setTintBlendMode(mTintBlendMode);
    }
    return result;
}

void Icon::setTintList(const RefPtr<ColorStateList>& tintList) {
    mTintList = tintList;
}

void Icon::setTint(int rgb) {
    // android-36: a plain color becomes a single-color state list.
    mTintList = ColorStateList::valueOf(rgb);
}

void Icon::setTintBlendMode(int blendMode) {
    mTintBlendMode = blendMode;
}

bool Icon::equals(const Icon* other) const {
    if (this == other) return true;
    if (other == nullptr || mType != other->mType) return false;
    switch (mType) {
    case TYPE_BITMAP:
    case TYPE_ADAPTIVE_BITMAP:
        return mBitmap == other->mBitmap;
    case TYPE_RESOURCE:
        return mResId == other->mResId
                && (mResPackage == other->mResPackage);
    case TYPE_DATA:
        return mDataOffset == other->mDataOffset
                && mDataLength == other->mDataLength
                && mData == other->mData;
    case TYPE_URI:
    case TYPE_URI_ADAPTIVE_BITMAP:
        return mUriString == other->mUriString;
    default:
        return false;
    }
}

} // namespace cdroid
