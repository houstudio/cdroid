#include <view/pointericon.h>
#include <map>
#include <memory>
#include <porting/cdlog.h>
#include <drawable/animationdrawable.h>
#include <core/xmlpullparser.h>
#include <content/typedarray.h>
#include <widget/framework_styleable.h>
#include <widget/internal_R.h>
#include <stdexcept>

namespace cdroid{
using namespace cdroid::internal;

bool PointerIcon::sUseLargeIcons = false;

PointerIcon* PointerIcon::nullIconOwner() {
    static std::unique_ptr<PointerIcon> instance(new PointerIcon(TYPE_NULL));
    return instance.get();
}

std::map<int, std::unique_ptr<PointerIcon>>& PointerIcon::systemIconOwners() {
    static std::map<int, std::unique_ptr<PointerIcon>> cache;
    return cache;
}

PointerIcon::PointerIcon(int type) {
    mType = type;
}

PointerIcon* PointerIcon::getNullIcon() {
    return nullIconOwner();
}

PointerIcon* PointerIcon::getDefaultIcon(Context* context) {
    return getSystemIcon(context, TYPE_DEFAULT);
}

PointerIcon* PointerIcon::getSystemIcon(Context* context, int type) {
    // android-36 PointerIcon.java:250-272 — the public face no longer
    // resolves a theme resource per type (the system does that side via the
    // @hide getLoadedSystemIcon and caches across apps), so this is a pure
    // type-keyed cache-and-create. That per-type singleton identity is what
    // makes CTS's getSystemIcon(TYPE_X) == resolved-icon assertions work;
    // the former android-12-shaped body collapsed every type onto gNullIcon.
    if (context == nullptr) {
        throw std::invalid_argument("context must not be null");
    }
    if (type == TYPE_CUSTOM) {
        throw std::invalid_argument("cannot get system icon for TYPE_CUSTOM");
    }

    auto& cache = systemIconOwners();
    auto it = cache.find(type);
    if (it == cache.end()) {
        // direct new (member context): the ctor is private and
        // make_unique constructs from outside the class.
        it = cache.emplace(type, std::unique_ptr<PointerIcon>(new PointerIcon(type))).first;
    }
    return it->second.get();
}

void PointerIcon::setUseLargeIcons(bool use) {
    sUseLargeIcons = use;
    systemIconOwners().clear();   // the unique_ptr owners free the cached icons
}

PointerIcon* PointerIcon::create(Bitmap bitmap, float hotSpotX, float hotSpotY) {
    if (bitmap == nullptr) {
        throw std::runtime_error("bitmap must not be null");
    }
    validateHotSpot(bitmap, hotSpotX, hotSpotY);

    PointerIcon* icon = new PointerIcon(TYPE_CUSTOM);
    icon->mBitmap = bitmap;
    icon->mHotSpotX = hotSpotX;
    icon->mHotSpotY = hotSpotY;
    return icon;
}

PointerIcon* PointerIcon::load(Context*ctx,int resourceId) {
    PointerIcon* icon = new PointerIcon(TYPE_CUSTOM);
    icon->loadResource(ctx, resourceId);
    return icon;
}

PointerIcon* PointerIcon::load(Context* context) {
    if (context == nullptr) {
        throw std::runtime_error("context must not be null");
    }

    if (mSystemIconResourceId == 0 || (mBitmap != nullptr)) {
        return this;
    }

    PointerIcon* result = new PointerIcon(mType);
    result->mSystemIconResourceId = mSystemIconResourceId;
    result->loadResource(context,mSystemIconResourceId);
    return result;
}

int PointerIcon::getType() const{
    return mType;
}

bool PointerIcon::equals(const PointerIcon* otherIcon) {
    if (this == otherIcon) {
        return true;
    }

    if ((otherIcon == nullptr)||(mType != otherIcon->mType)
            || (mSystemIconResourceId != otherIcon->mSystemIconResourceId)) {
        return false;
    }

    if (mSystemIconResourceId == 0 && (mBitmap != otherIcon->mBitmap
            || mHotSpotX != otherIcon->mHotSpotX
            || mHotSpotY != otherIcon->mHotSpotY)) {
        return false;
    }

    return true;
}

Bitmap PointerIcon::getBitmapFromDrawable(BitmapDrawable* bitmapDrawable) {
    Bitmap bitmap = bitmapDrawable->getBitmap();
    const int scaledWidth  = bitmapDrawable->getIntrinsicWidth();
    const int scaledHeight = bitmapDrawable->getIntrinsicHeight();
    if (scaledWidth == bitmap->get_width() && scaledHeight == bitmap->get_height()) {
        return bitmap;
    }

    Rect src ={0, 0, bitmap->get_width(), bitmap->get_height()};
    RectF dst ={0.f, 0.f, float(scaledWidth), float(scaledHeight)};

    Bitmap scaled = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,scaledWidth, scaledHeight);//, bitmap.getConfig());
    Canvas canvas(scaled);
    //canvas.drawBitmap(bitmap, src, dst, paint);
    return scaled;
}

void PointerIcon::loadResource(Context* context, int resourceId) {
    int type;
    float hotSpotX,hotSpotY;
    auto parser = context->getResources().getXml(resourceId);
    const AttributeSet& attrs = *parser;
    while ((type=parser->next()) != XmlPullParser::START_TAG
               && type != XmlPullParser::END_DOCUMENT) {
        //EMPTY
    }

    if (type != XmlPullParser::START_TAG){
       //XmlUtils.beginDocument(parser, "pointer-icon");
    }
    // AOSP PointerIcon.loadResource: PointerIcon styleable (bitmap ref + hotspot dims).
    auto a = context->obtainStyledAttributes(attrs, R::styleable::PointerIcon);
    const int bitmapRes = a->getResourceId(R::styleable::PointerIcon_bitmap, 0);
    hotSpotX = a->getDimension(R::styleable::PointerIcon_hotSpotX, 0);
    hotSpotY = a->getDimension(R::styleable::PointerIcon_hotSpotY, 0);

    if (bitmapRes == 0) {
        throw std::logic_error("<pointer-icon> is missing bitmap attribute.");
    }

    Drawable* drawable = nullptr;
    drawable = context->getDrawable(bitmapRes);

    if (dynamic_cast<AnimationDrawable*>(drawable)) {
        // Extract animation frame bitmaps.
        AnimationDrawable* animationDrawable = (AnimationDrawable*) drawable;
        const int frames = animationDrawable->getNumberOfFrames();
        drawable = animationDrawable->getFrame(0);
        if (frames == 1) {
            LOGW("Animation icon with single frame -- simply treating the first frame as a normal bitmap icon.");
        } else {
            // Assumes they have the exact duration.
            mDurationPerFrame = animationDrawable->getDuration(0);
            mBitmapFrames.resize(frames-1);
            const int width = drawable->getIntrinsicWidth();
            const int height = drawable->getIntrinsicHeight();
            for (int i = 1; i < frames; ++i) {
                Drawable* drawableFrame = animationDrawable->getFrame(i);
                if (!(dynamic_cast<BitmapDrawable*>(drawableFrame))) {
                    throw std::logic_error("Frame of an animated pointer icon must refer to a bitmap drawable.");
                }
                if (drawableFrame->getIntrinsicWidth() != width ||
                    drawableFrame->getIntrinsicHeight() != height) {
                    throw std::logic_error("All frames should have the exact same size and share the same hotspot.");
                }
                BitmapDrawable* bitmapDrawableFrame = (BitmapDrawable*) drawableFrame;
                mBitmapFrames[i - 1] = getBitmapFromDrawable(bitmapDrawableFrame);
            }
        }
    }
    if (dynamic_cast<BitmapDrawable*>(drawable)==nullptr) {
        throw std::logic_error("<pointer-icon> bitmap attribute must refer to a bitmap drawable.");
    }

    BitmapDrawable* bitmapDrawable = (BitmapDrawable*) drawable;
    Bitmap bitmap = getBitmapFromDrawable(bitmapDrawable);
    validateHotSpot(bitmap, hotSpotX, hotSpotY);
    // Set the properties now that we have successfully loaded the icon.
    mBitmap = bitmap;
    mHotSpotX = hotSpotX;
    mHotSpotY = hotSpotY;
}

void PointerIcon::validateHotSpot(Bitmap bitmap, float hotSpotX, float hotSpotY) {
    if (hotSpotX < 0 || hotSpotX >= bitmap->get_width()) {
        throw std::runtime_error("x hotspot lies outside of the bitmap area");
    }
    if (hotSpotY < 0 || hotSpotY >= bitmap->get_height()) {
        throw std::runtime_error("y hotspot lies outside of the bitmap area");
    }
}

// android-36 PointerIcon.getSystemIconTypeIndex (:613-648): the TYPE_* to
// Pointer-pointerIcon* attr mapping (the port keys the styled-attribute
// lookup by attr id directly — the array-slot indirection collapses).
static uint32_t getSystemIconTypeIndex(int type) {
    switch (type) {
    case PointerIcon::TYPE_ARROW:            return (uint32_t)cdroid::internal::R::attr::pointerIconArrow;
    case PointerIcon::TYPE_SPOT_HOVER:       return (uint32_t)cdroid::internal::R::attr::pointerIconSpotHover;
    case PointerIcon::TYPE_SPOT_TOUCH:       return (uint32_t)cdroid::internal::R::attr::pointerIconSpotTouch;
    case PointerIcon::TYPE_SPOT_ANCHOR:      return (uint32_t)cdroid::internal::R::attr::pointerIconSpotAnchor;
    case PointerIcon::TYPE_HAND:             return (uint32_t)cdroid::internal::R::attr::pointerIconHand;
    case PointerIcon::TYPE_CONTEXT_MENU:     return (uint32_t)cdroid::internal::R::attr::pointerIconContextMenu;
    case PointerIcon::TYPE_HELP:             return (uint32_t)cdroid::internal::R::attr::pointerIconHelp;
    case PointerIcon::TYPE_WAIT:             return (uint32_t)cdroid::internal::R::attr::pointerIconWait;
    case PointerIcon::TYPE_CELL:             return (uint32_t)cdroid::internal::R::attr::pointerIconCell;
    case PointerIcon::TYPE_CROSSHAIR:        return (uint32_t)cdroid::internal::R::attr::pointerIconCrosshair;
    case PointerIcon::TYPE_TEXT:             return (uint32_t)cdroid::internal::R::attr::pointerIconText;
    case PointerIcon::TYPE_VERTICAL_TEXT:    return (uint32_t)cdroid::internal::R::attr::pointerIconVerticalText;
    case PointerIcon::TYPE_ALIAS:            return (uint32_t)cdroid::internal::R::attr::pointerIconAlias;
    case PointerIcon::TYPE_COPY:             return (uint32_t)cdroid::internal::R::attr::pointerIconCopy;
    case PointerIcon::TYPE_ALL_SCROLL:       return (uint32_t)cdroid::internal::R::attr::pointerIconAllScroll;
    case PointerIcon::TYPE_NO_DROP:          return (uint32_t)cdroid::internal::R::attr::pointerIconNodrop;
    case PointerIcon::TYPE_HORIZONTAL_DOUBLE_ARROW:
        return (uint32_t)cdroid::internal::R::attr::pointerIconHorizontalDoubleArrow;
    case PointerIcon::TYPE_VERTICAL_DOUBLE_ARROW:
        return (uint32_t)cdroid::internal::R::attr::pointerIconVerticalDoubleArrow;
    case PointerIcon::TYPE_TOP_RIGHT_DIAGONAL_DOUBLE_ARROW:
        return (uint32_t)cdroid::internal::R::attr::pointerIconTopRightDiagonalDoubleArrow;
    case PointerIcon::TYPE_TOP_LEFT_DIAGONAL_DOUBLE_ARROW:
        return (uint32_t)cdroid::internal::R::attr::pointerIconTopLeftDiagonalDoubleArrow;
    case PointerIcon::TYPE_ZOOM_IN:          return (uint32_t)cdroid::internal::R::attr::pointerIconZoomIn;
    case PointerIcon::TYPE_ZOOM_OUT:         return (uint32_t)cdroid::internal::R::attr::pointerIconZoomOut;
    case PointerIcon::TYPE_GRAB:             return (uint32_t)cdroid::internal::R::attr::pointerIconGrab;
    case PointerIcon::TYPE_GRABBING:         return (uint32_t)cdroid::internal::R::attr::pointerIconGrabbing;
    case PointerIcon::TYPE_HANDWRITING:      return (uint32_t)cdroid::internal::R::attr::pointerIconHandwriting;
    default: return 0;
    }
}

// android-36 PointerIcon.java:280-333 (@hide) — the system-side loader.
PointerIcon* PointerIcon::getLoadedSystemIcon(Context* context, int type,
        bool useLargeIcons, float pointerScale) {
    if (type == TYPE_NOT_SPECIFIED) {
        throw std::logic_error("Cannot load icon for type TYPE_NOT_SPECIFIED");
    }
    if (type == TYPE_CUSTOM) {
        throw std::invalid_argument("Custom icons must be loaded when they're created");
    }
    uint32_t attr = getSystemIconTypeIndex(type);
    if (attr == 0) {
        attr = getSystemIconTypeIndex(TYPE_DEFAULT);   // AOSP: < 0 -> DEFAULT slot
    }
    // The vector-cursor aconfig arms fold onto the legacy styles (both flags
    // default off in the port); pointerScale rides the loadResource face's
    // fixed density (no per-scale mintikin plumbing).
    (void)useLargeIcons;
    (void)pointerScale;
    const uint32_t attrs[] = {attr, 0};
    auto a = context->obtainStyledAttributes(attrs);
    const int resourceId = a ? a->getResourceId(0, -1) : -1;
    if (resourceId == -1) {
        LOGW("Missing theme resources for pointer icon type %d", type);
        return type == TYPE_DEFAULT
                ? getSystemIcon(context, TYPE_NULL)
                : getLoadedSystemIcon(context, TYPE_DEFAULT, useLargeIcons, pointerScale);
    }
    PointerIcon* icon = new PointerIcon(type);
    icon->loadResource(context, resourceId);
    return icon;
}

}/*endof namespace*/
