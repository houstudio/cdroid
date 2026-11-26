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

/*
 * Ported to C++ for CDROID from androidx.constraintlayout.widget.ConstraintSet.
 */
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <core/context.h>
#include <content/typedarray.h>
#include <widget/internal_R.h>
#include <climits>
#include <cctype>
#include <cmath>

#include <core/xmlpullparser.h>
#include <porting/cdlog.h>
#include <view/layoutinflater.h>
#include <view/view.h>
#include <widgetEx/constraintlayout/constraintset.h>
#include <widgetEx/widgetex_styleable.h>
#include <widgetEx/constraintlayout/core/widgets/constraintwidget.h>

namespace cdroid {
using namespace cdroid::internal;

namespace {

// Registry of named custom-attribute handlers (function-local static avoids init-order issues).
std::unordered_map<std::string, ConstraintSet::CustomAttributeHandler>& customHandlers() {
    static std::unordered_map<std::string, ConstraintSet::CustomAttributeHandler> handlers;
    return handlers;
}

} // namespace

// Parse a ratio string ("16:9", "1.5", "W,16:9", "H,3:2") into (ratio, side) — the faithful
// port of ConstraintSet.java:970-1021 (the two former hand-rolled copies had both lost the
// VERTICAL fraction inversion and the positive-endpoint guard).
void ConstraintSet::parseDimensionRatioString(const std::string& value, float& ratio, int& side) {
    float ratioValue = std::nanf("");
    int ratioSide = -1;   // UNKNOWN
    const size_t len = value.size();
    size_t commaIndex = value.find(',');
    if (commaIndex != std::string::npos && commaIndex > 0 && commaIndex < len - 1) {
        const std::string dimension = value.substr(0, commaIndex);
        if (dimension == "W" || dimension == "w")      ratioSide = 0;  // HORIZONTAL
        else if (dimension == "H" || dimension == "h") ratioSide = 1;  // VERTICAL
        commaIndex++;   // any recognized-or-not "x," prefix skips its own character
    } else {
        commaIndex = 0;
    }
    const size_t colonIndex = value.find(':');
    // (colon >= commaIndex guards Java's substring(begin,end) index throw on inputs like
    // ":W,1" — AndroidX would crash there; we fall through to the single-number branch.)
    if (colonIndex != std::string::npos && colonIndex < len - 1 && colonIndex >= commaIndex) {
        const std::string nominator = value.substr(commaIndex, colonIndex - commaIndex);
        const std::string denominator = value.substr(colonIndex + 1);
        if (!nominator.empty() && !denominator.empty()) {
            try {
                const float nominatorValue = std::stof(nominator);
                const float denominatorValue = std::stof(denominator);
                if (nominatorValue > 0 && denominatorValue > 0) {
                    // The VERTICAL side animates height against width — the fraction inverts.
                    ratioValue = (ratioSide == 1)
                            ? std::fabs(denominatorValue / nominatorValue)
                            : std::fabs(nominatorValue / denominatorValue);
                }
            } catch (const std::exception&) {
                // Ignore — Java swallows NumberFormatException and keeps NaN.
            }
        }
    } else {
        const std::string r = value.substr(commaIndex);
        if (!r.empty()) {
            try { ratioValue = std::stof(r); } catch (const std::exception&) { }
        }
    }
    ratio = ratioValue;   // NaN on parse failure (Java writes it unconditionally)
    side = ratioSide;
}

// ===========================================================================
// Constraint
// ===========================================================================
void ConstraintSet::Constraint::fillFrom(int viewId, const ConstraintLayout::LayoutParams& param) {
    mViewId = viewId;
    Layout& l = layout;
    l.leftToLeft = param.leftToLeft;
    l.leftToRight = param.leftToRight;
    l.rightToLeft = param.rightToLeft;
    l.rightToRight = param.rightToRight;
    l.topToTop = param.topToTop;
    l.topToBottom = param.topToBottom;
    l.bottomToTop = param.bottomToTop;
    l.bottomToBottom = param.bottomToBottom;
    l.baselineToBaseline = param.baselineToBaseline;
    // AndroidX fillFrom (ConstraintSet.java:2351-2353): the RTL-aware start/end anchors
    // round-trip too — dropping them here meant a captureState -> applyTo cycle silently
    // stripped every Start_toStartOf-style constraint (the view collapsed to (0,0)).
    // (baselineToTop/Bottom also map in AndroidX; the LayoutParams port has no such fields yet.)
    l.startToEnd = param.startToEnd;
    l.startToStart = param.startToStart;
    l.endToStart = param.endToStart;
    l.endToEnd = param.endToEnd;
    l.horizontalBias = param.horizontalBias;
    l.verticalBias = param.verticalBias;
    l.orientation = param.orientation;
    l.guideBegin = param.guideBegin;
    l.guideEnd = param.guideEnd;
    l.guidePercent = param.guidePercent;
    l.mWidth = param.width;
    l.mHeight = param.height;
    l.leftMargin = param.leftMargin;
    l.rightMargin = param.rightMargin;
    l.topMargin = param.topMargin;
    l.bottomMargin = param.bottomMargin;
    l.goneLeftMargin = param.goneLeftMargin;
    l.goneTopMargin = param.goneTopMargin;
    l.goneRightMargin = param.goneRightMargin;
    l.goneBottomMargin = param.goneBottomMargin;
    l.verticalWeight = param.verticalWeight;
    l.horizontalWeight = param.horizontalWeight;
    l.verticalChainStyle = param.verticalChainStyle;
    l.horizontalChainStyle = param.horizontalChainStyle;
    l.widthDefault = param.matchConstraintDefaultWidth;
    l.heightDefault = param.matchConstraintDefaultHeight;
    l.widthMax = param.matchConstraintMaxWidth;
    l.heightMax = param.matchConstraintMaxHeight;
    l.widthMin = param.matchConstraintMinWidth;
    l.heightMin = param.matchConstraintMinHeight;
    l.widthPercent = param.matchConstraintPercentWidth;
    l.heightPercent = param.matchConstraintPercentHeight;
    // AndroidX fillFrom (ConstraintSet.java:2359-2361).
    l.circleConstraint = param.circleConstraint;
    l.circleRadius = param.circleRadius;
    l.circleAngle = param.circleAngle;
}

void ConstraintSet::Constraint::applyTo(ConstraintLayout::LayoutParams& param) const {
    const Layout& l = layout;
    param.leftToLeft = l.leftToLeft;
    param.leftToRight = l.leftToRight;
    param.rightToLeft = l.rightToLeft;
    param.rightToRight = l.rightToRight;
    param.topToTop = l.topToTop;
    param.topToBottom = l.topToBottom;
    param.bottomToTop = l.bottomToTop;
    param.bottomToBottom = l.bottomToBottom;
    param.baselineToBaseline = l.baselineToBaseline;
    // AndroidX applyTo (ConstraintSet.java:2426-2429): the start/end anchors ride back out
    // (the mirror of fillFrom above).
    param.startToEnd = l.startToEnd;
    param.startToStart = l.startToStart;
    param.endToStart = l.endToStart;
    param.endToEnd = l.endToEnd;
    param.horizontalBias = l.horizontalBias;
    param.verticalBias = l.verticalBias;
    param.orientation = l.orientation;
    param.guideBegin = l.guideBegin;
    param.guideEnd = l.guideEnd;
    param.guidePercent = l.guidePercent;
    param.width = l.mWidth;
    param.height = l.mHeight;
    param.leftMargin = l.leftMargin;
    param.rightMargin = l.rightMargin;
    param.topMargin = l.topMargin;
    param.bottomMargin = l.bottomMargin;
    param.goneLeftMargin = l.goneLeftMargin;
    param.goneTopMargin = l.goneTopMargin;
    param.goneRightMargin = l.goneRightMargin;
    param.goneBottomMargin = l.goneBottomMargin;
    // AndroidX applyTo (ConstraintSet.java:2440-2442).
    param.circleConstraint = l.circleConstraint;
    param.circleRadius = l.circleRadius;
    param.circleAngle = l.circleAngle;
    param.verticalWeight = l.verticalWeight;
    param.horizontalWeight = l.horizontalWeight;
    param.verticalChainStyle = l.verticalChainStyle;
    param.horizontalChainStyle = l.horizontalChainStyle;
    param.matchConstraintDefaultWidth = l.widthDefault;
    param.matchConstraintDefaultHeight = l.heightDefault;
    param.matchConstraintMaxWidth = l.widthMax;
    param.matchConstraintMaxHeight = l.heightMax;
    param.matchConstraintMinWidth = l.widthMin;
    param.matchConstraintMinHeight = l.heightMin;
    param.matchConstraintPercentWidth = l.widthPercent;
    param.matchConstraintPercentHeight = l.heightPercent;
    if (!l.dimensionRatio.empty()) {
        // ConstraintSet.java:970 — the shared parser, threading the side through
        // (the old local parseRatio dropped it, so "H,3:2"-style ratios lost their flip here).
        ConstraintSet::parseDimensionRatioString(l.dimensionRatio, param.dimensionRatio,
                                                 param.dimensionRatioSide);
    }
    if (propertySet.visibility == (int)View::GONE) {
        param.width = 0;
        param.height = 0;
    }
    param.validate();
}

// ===========================================================================
// ConstraintSet
// ===========================================================================
ConstraintSet::Constraint& ConstraintSet::get(int id) {
    Constraint& c = mConstraints[id]; // default-constructs a Constraint if absent
    c.mViewId = id; // a constraint retrieved by id knows its id (applyDelta/mergeFrom rely on this)
    return c;
}

ConstraintSet::CustomAttribute ConstraintSet::parseCustomAttribute(Context* ctx, const AttributeSet& parser) {
    using CustomAttribute = ConstraintSet::CustomAttribute;
    CustomAttribute ca;
    // androidx ConstraintAttribute.extractAttributes: TypedArray index-count loop; presence is
    // "the authored index appears", each value read with the type-matching getter (aapt2 has
    // already resolved @color/@string refs and numeric formats into typed values).
    if (ctx == nullptr) return ca;
    auto ta = ctx->obtainStyledAttributes(parser, R::styleable::CustomAttribute);
    if (!ta) return ca;
    namespace CU = R::styleable;
    ca.name = ta->getString(CU::CustomAttribute_attributeName);
    const size_t n = ta->getIndexCount();
    for (size_t i = 0; i < n; i++) {
        const size_t attr = ta->getIndex(i);
        if (attr == (size_t)CU::CustomAttribute_customColorValue) {
            ca.type = CustomAttribute::COLOR;
            ca.intValue = (int)ta->getColor(attr, 0);
        } else if (attr == (size_t)CU::CustomAttribute_customIntegerValue) {
            ca.type = CustomAttribute::INTEGER;
            ca.intValue = ta->getInteger(attr, -1);
        } else if (attr == (size_t)CU::CustomAttribute_customFloatValue) {
            ca.type = CustomAttribute::FLOAT;
            ca.floatValue = ta->getFloat(attr, 0.f);
        } else if (attr == (size_t)CU::CustomAttribute_customStringValue) {
            ca.type = CustomAttribute::STRING;
            ca.stringValue = ta->getString(attr);
        } else if (attr == (size_t)CU::CustomAttribute_customBoolean) {
            ca.type = CustomAttribute::BOOLEAN;
            ca.boolValue = ta->getBoolean(attr, false);
        }
    }
    return ca;
}

void ConstraintSet::loadCustomAttribute(Context* ctx, const AttributeSet& parser) {
    mCustomAttributes.push_back(parseCustomAttribute(ctx, parser));
}

void ConstraintSet::clone(ConstraintLayout* constraintLayout) {
    mConstraints.clear();
    const int count = constraintLayout->getChildCount();
    for (int i = 0; i < count; i++) {
        View* view = constraintLayout->getChildAt(i);
        int id = view->getId();
        auto* param = dynamic_cast<ConstraintLayout::LayoutParams*>(view->getLayoutParams());
        if (param == nullptr) continue;
        Constraint& c = mConstraints[id];
        c.fillFrom(id, *param);
        c.propertySet.visibility = view->getVisibility();
        c.propertySet.alpha = view->getAlpha();
        c.transform.rotation = view->getRotation();
        c.transform.rotationX = view->getRotationX();
        c.transform.rotationY = view->getRotationY();
        c.transform.scaleX = view->getScaleX();
        c.transform.scaleY = view->getScaleY();
        c.transform.translationX = view->getTranslationX();
        c.transform.translationY = view->getTranslationY();
        c.transform.translationZ = view->getTranslationZ();
        // androidx clone (:2523-2528): assume unset when 0.0 — only capture a
        // pivot that was actually moved.
        const float pivotX = view->getPivotX();
        const float pivotY = view->getPivotY();
        if (pivotX != 0.0f || pivotY != 0.0f) {
            c.transform.transformPivotX = pivotX;
            c.transform.transformPivotY = pivotY;
        }
        if (c.transform.applyElevation) {
            c.transform.elevation = view->getElevation();
        }
    }
}

void ConstraintSet::clone(Context* context, const std::string& resource) {
    // Inflate the layout offscreen (no parent) and clone its children's LayoutParams, then discard
    // the inflated tree (we only needed its constraints). Supports StateSet `constraints="@layout/.."`.
    std::string resName = resource;
    { const size_t slash = resName.rfind('/');
      if (slash != std::string::npos) resName = resName.substr(slash + 1); }
    const int resId = context->getResources().getIdentifier(resName, "layout", "");
    View* root = LayoutInflater::from(context)->inflate(resId, nullptr, false);
    auto* cl = dynamic_cast<ConstraintLayout*>(root);
    if (cl != nullptr) {
        clone(cl);
    }
    delete root;
}

void ConstraintSet::applyTo(ConstraintLayout* constraintLayout) {
    const int count = constraintLayout->getChildCount();
    for (int i = 0; i < count; i++) {
        View* view = constraintLayout->getChildAt(i);
        int id = view->getId();
        auto it = mConstraints.find(id);
        if (it == mConstraints.end()) continue;
        auto* param = dynamic_cast<ConstraintLayout::LayoutParams*>(view->getLayoutParams());
        if (param == nullptr) continue;
        it->second.applyTo(*param);
        view->setLayoutParams(param);
        const Constraint& c = it->second;
        // VISIBILITY_MODE_IGNORE: do not touch the view's visibility — a helper (Carousel) is
        // driving it directly and applyTo must not reset it (e.g. a pool view it hid would pop back).
        if (c.propertySet.mVisibilityMode != VISIBILITY_MODE_IGNORE) {
            view->setVisibility(c.propertySet.visibility);
        }
        // Attached views always get the transform (so identity resets it — e.g. a Motion run that
        // left the view rotated is cleared when the start/end ConstraintSet is re-applied on
        // capture). Unattached views (tests) skip identity: the setter invalidation is unsafe.
        const bool attached = view->isAttachedToWindow();
        auto apply = [&](float val, float identity, void (View::*setter)(float)) {
            if (attached || val != identity) (view->*setter)(val);
        };
        apply(c.propertySet.alpha,      1.0f, &View::setAlpha);
        apply(c.transform.rotation,     0.0f, &View::setRotation);
        apply(c.transform.rotationX,    0.0f, &View::setRotationX);
        apply(c.transform.rotationY,    0.0f, &View::setRotationY);
        apply(c.transform.scaleX,       1.0f, &View::setScaleX);
        apply(c.transform.scaleY,       1.0f, &View::setScaleY);
        apply(c.transform.translationX, 0.0f, &View::setTranslationX);
        apply(c.transform.translationY, 0.0f, &View::setTranslationY);
        apply(c.transform.translationZ, 0.0f, &View::setTranslationZ);
        // androidx applyToInternal (ConstraintSet.java:2726-2752): a
        // pivotTarget anchors the pivot at the target's center (relative to
        // this view); otherwise NaN-gated explicit pivots. Elevation only
        // when opted in, and never an identity reset on unattached views.
        if (c.transform.transformPivotTarget != -1 /* UNSET */) {
            View* parent = (View*)view->getParent();
            View* center = parent ? parent->findViewById(c.transform.transformPivotTarget) : nullptr;
            if (center != nullptr
                    && view->getRight() - view->getLeft() > 0
                    && view->getBottom() - view->getTop() > 0) {
                const float cx = (center->getLeft() + center->getRight()) / 2.0f;
                const float cy = (center->getTop() + center->getBottom()) / 2.0f;
                view->setPivotX(cx - view->getLeft());
                view->setPivotY(cy - view->getTop());
            }
        } else {
            if (!std::isnan(c.transform.transformPivotX)) view->setPivotX(c.transform.transformPivotX);
            if (!std::isnan(c.transform.transformPivotY)) view->setPivotY(c.transform.transformPivotY);
        }
        if (c.transform.applyElevation && (attached || c.transform.elevation != 0.0f)) {
            view->setElevation(c.transform.elevation);
        }
        // Dispatch parsed <CustomAttribute>s to externally-registered handlers (extension point;
        // the framework binds nothing — no hardcoded attributes, no View modification).
        for (const auto& ca : c.mCustomAttributes) {
            auto it = customHandlers().find(ca.name);
            if (it != customHandlers().end()) it->second(view, ca);
        }
    }
    constraintLayout->requestLayout();
}

void ConstraintSet::mergeFrom(const ConstraintSet& base) {
    // Copy base's per-view constraints; emplace keeps this set's own entries (derived wins).
    for (const auto& kv : base.mConstraints) {
        mConstraints.emplace(kv.first, kv.second);
    }
}

void ConstraintSet::registerCustomAttributeHandler(const std::string& name, CustomAttributeHandler handler) {
    customHandlers()[name] = std::move(handler);
}

void ConstraintSet::clear(int viewId) {
    mConstraints.erase(viewId);
}

void ConstraintSet::clear(int viewId, int anchor) {
    auto it = mConstraints.find(viewId);
    if (it == mConstraints.end()) return;
    Layout& l = it->second.layout;
    const int UNSET = -1;
    switch (anchor) {
    case LEFT:
        l.leftToLeft = UNSET;
        l.leftToRight = UNSET;
        break;
    case RIGHT:
        l.rightToLeft = UNSET;
        l.rightToRight = UNSET;
        break;
    case TOP:
        l.topToTop = UNSET;
        l.topToBottom = UNSET;
        break;
    case BOTTOM:
        l.bottomToTop = UNSET;
        l.bottomToBottom = UNSET;
        break;
    case BASELINE:
        l.baselineToBaseline = UNSET;
        break;
    default:
        break;
    }
}

void ConstraintSet::connect(int startID, int startSide, int endID, int endSide, int margin) {
    Layout& l = get(startID).layout;
    switch (startSide) {
    case LEFT:
        if (endSide == RIGHT) l.leftToRight = endID;
        else l.leftToLeft = endID;
        l.leftMargin = margin;
        break;
    case RIGHT:
        if (endSide == LEFT) l.rightToLeft = endID;
        else l.rightToRight = endID;
        l.rightMargin = margin;
        break;
    case TOP:
        if (endSide == BOTTOM) l.topToBottom = endID;
        else l.topToTop = endID;
        l.topMargin = margin;
        break;
    case BOTTOM:
        if (endSide == TOP) l.bottomToTop = endID;
        else l.bottomToBottom = endID;
        l.bottomMargin = margin;
        break;
    case BASELINE:
        l.baselineToBaseline = endID;
        break;
    case START:
        if (endSide == END) l.startToEnd = endID;
        else l.startToStart = endID;
        l.startMargin = margin;
        break;
    case END:
        if (endSide == START) l.endToStart = endID;
        else l.endToEnd = endID;
        l.endMargin = margin;
        break;
    default:
        LOGW("ConstraintSet.connect: unsupported side %d", startSide);
        break;
    }
}

void ConstraintSet::connect(int startID, int startSide, int endID, int endSide) {
    connect(startID, startSide, endID, endSide, 0);
}

void ConstraintSet::constrainWidth(int viewId, int width)  {
    get(viewId).layout.mWidth = width;
}

void ConstraintSet::constrainHeight(int viewId, int height) {
    get(viewId).layout.mHeight = height;
}

void ConstraintSet::setVisibility(int viewId, int visibility) {
    get(viewId).propertySet.visibility = visibility;
}

void ConstraintSet::setMargin(int viewId, int anchor, int value) {
    Layout& l = get(viewId).layout;
    switch (anchor) {
    case LEFT:
        l.leftMargin = value;
        break;
    case RIGHT:
        l.rightMargin = value;
        break;
    case TOP:
        l.topMargin = value;
        break;
    case BOTTOM:
        l.bottomMargin = value;
        break;
    case START:
        l.startMargin = value;
        break;
    case END:
        l.endMargin = value;
        break;
    case BASELINE:
        l.baselineMargin = value;
        break;
    default:
        break;
    }
}

void ConstraintSet::setDimensionRatio(int viewId, const std::string& ratio) {
    get(viewId).layout.dimensionRatio = ratio;
}

void ConstraintSet::setAlpha(int viewId, float alpha) {
    get(viewId).propertySet.alpha = alpha;
}

void ConstraintSet::setRotation(int viewId, float rotation) {
    get(viewId).transform.rotation = rotation;
}

void ConstraintSet::setRotationX(int viewId, float rotationX) {
    get(viewId).transform.rotationX = rotationX;
}

void ConstraintSet::setRotationY(int viewId, float rotationY) {
    get(viewId).transform.rotationY = rotationY;
}

void ConstraintSet::setScaleX(int viewId, float scaleX) {
    get(viewId).transform.scaleX = scaleX;
}

void ConstraintSet::setScaleY(int viewId, float scaleY) {
    get(viewId).transform.scaleY = scaleY;
}

void ConstraintSet::setTranslationX(int viewId, float translationX) {
    get(viewId).transform.translationX = translationX;
}

void ConstraintSet::setTranslationY(int viewId, float translationY) {
    get(viewId).transform.translationY = translationY;
}

// --- centering (built on connect + bias; faithful to AndroidX ConstraintSet) ---
void ConstraintSet::center(int centerID, int firstID, int firstSide, int firstMargin,
                           int secondId, int secondSide, int secondMargin, float bias) {
    if (firstSide == LEFT || firstSide == RIGHT) {
        connect(centerID, LEFT, firstID, firstSide, firstMargin);
        connect(centerID, RIGHT, secondId, secondSide, secondMargin);
        get(centerID).layout.horizontalBias = bias;
    } else if (firstSide == START || firstSide == END) {
        connect(centerID, START, firstID, firstSide, firstMargin);
        connect(centerID, END, secondId, secondSide, secondMargin);
        get(centerID).layout.horizontalBias = bias;
    } else {
        connect(centerID, TOP, firstID, firstSide, firstMargin);
        connect(centerID, BOTTOM, secondId, secondSide, secondMargin);
        get(centerID).layout.verticalBias = bias;
    }
}

void ConstraintSet::centerHorizontally(int centerID, int leftId, int leftSide, int leftMargin,
                                       int rightId, int rightSide, int rightMargin, float bias) {
    connect(centerID, LEFT, leftId, leftSide, leftMargin);
    connect(centerID, RIGHT, rightId, rightSide, rightMargin);
    get(centerID).layout.horizontalBias = bias;
}

void ConstraintSet::centerHorizontally(int viewId, int toView) {
    connect(viewId, LEFT, toView, LEFT, 0);
    connect(viewId, RIGHT, toView, RIGHT, 0);
    get(viewId).layout.horizontalBias = 0.5f;
}

void ConstraintSet::centerHorizontallyRtl(int centerID, int startId, int startSide, int startMargin,
                                          int endId, int endSide, int endMargin, float bias) {
    connect(centerID, START, startId, startSide, startMargin);
    connect(centerID, END, endId, endSide, endMargin);
    get(centerID).layout.horizontalBias = bias;
}

void ConstraintSet::centerVertically(int centerID, int topId, int topSide, int topMargin,
                                     int bottomId, int bottomSide, int bottomMargin, float bias) {
    connect(centerID, TOP, topId, topSide, topMargin);
    connect(centerID, BOTTOM, bottomId, bottomSide, bottomMargin);
    get(centerID).layout.verticalBias = bias;
}

void ConstraintSet::centerVertically(int viewId, int toView) {
    connect(viewId, TOP, toView, TOP, 0);
    connect(viewId, BOTTOM, toView, BOTTOM, 0);
    get(viewId).layout.verticalBias = 0.5f;
}

// --- match-constraint sizing / bias / weight / chain style ---
void ConstraintSet::constrainDefaultWidth(int viewId, int width)  { get(viewId).layout.widthDefault = width; }
void ConstraintSet::constrainDefaultHeight(int viewId, int height){ get(viewId).layout.heightDefault = height; }
void ConstraintSet::constrainMaxWidth(int viewId, int width)      { get(viewId).layout.widthMax = width; }
void ConstraintSet::constrainMaxHeight(int viewId, int height)    { get(viewId).layout.heightMax = height; }
void ConstraintSet::constrainMinWidth(int viewId, int width)      { get(viewId).layout.widthMin = width; }
void ConstraintSet::constrainMinHeight(int viewId, int height)    { get(viewId).layout.heightMin = height; }
void ConstraintSet::constrainPercentWidth(int viewId, float percent)  { get(viewId).layout.widthPercent = percent; }
void ConstraintSet::constrainPercentHeight(int viewId, float percent){ get(viewId).layout.heightPercent = percent; }
void ConstraintSet::constrainedWidth(int viewId, bool constrained)   { get(viewId).layout.constrainedWidth = constrained; }
void ConstraintSet::constrainedHeight(int viewId, bool constrained)  { get(viewId).layout.constrainedHeight = constrained; }
void ConstraintSet::setHorizontalBias(int viewId, float bias)     { get(viewId).layout.horizontalBias = bias; }
void ConstraintSet::setVerticalBias(int viewId, float bias)       { get(viewId).layout.verticalBias = bias; }
void ConstraintSet::setHorizontalWeight(int viewId, float weight) { get(viewId).layout.horizontalWeight = weight; }
void ConstraintSet::setVerticalWeight(int viewId, float weight)   { get(viewId).layout.verticalWeight = weight; }
void ConstraintSet::setHorizontalChainStyle(int viewId, int style){ get(viewId).layout.horizontalChainStyle = style; }
void ConstraintSet::setVerticalChainStyle(int viewId, int style)  { get(viewId).layout.verticalChainStyle = style; }

void ConstraintSet::setGoneMargin(int viewId, int anchor, int value) {
    Layout& l = get(viewId).layout;
    switch (anchor) {
    case LEFT:    l.goneLeftMargin = value; break;
    case RIGHT:   l.goneRightMargin = value; break;
    case TOP:     l.goneTopMargin = value; break;
    case BOTTOM:  l.goneBottomMargin = value; break;
    case START:   l.goneStartMargin = value; break;
    case END:     l.goneEndMargin = value; break;
    case BASELINE:l.goneBaselineMargin = value; break;
    default: break;
    }
}

void ConstraintSet::constrainCircle(int viewId, int id, int radius, float angle) {
    Layout& l = get(viewId).layout;
    l.circleConstraint = id;
    l.circleRadius = radius;
    l.circleAngle = angle;
}

// --- guideline / barrier / helper ---
void ConstraintSet::setGuidelineBegin(int guidelineID, int margin) {
    Layout& l = get(guidelineID).layout;
    l.guideBegin = margin;
    l.guideEnd = -1;
    l.guidePercent = -1.0f;
}
void ConstraintSet::setGuidelineEnd(int guidelineID, int margin) {
    Layout& l = get(guidelineID).layout;
    l.guideEnd = margin;
    l.guideBegin = -1;
    l.guidePercent = -1.0f;
}
void ConstraintSet::setGuidelinePercent(int guidelineID, float percent) {
    Layout& l = get(guidelineID).layout;
    l.guidePercent = percent;
    l.guideBegin = -1;
    l.guideEnd = -1;
}
void ConstraintSet::create(int guidelineID, int orientation) {
    Layout& l = get(guidelineID).layout;
    l.mIsGuideline = true;
    l.orientation = orientation;
}
void ConstraintSet::createBarrier(int id, int direction, int margin, const std::vector<int>& referenced) {
    Layout& l = get(id).layout;
    l.mHelperType = BARRIER_TYPE;
    l.mBarrierDirection = direction;
    l.mBarrierMargin = margin;
    l.mIsGuideline = false;
    l.mReferenceIds = referenced;
}
void ConstraintSet::setReferencedIds(int viewId, const std::vector<int>& ids) {
    get(viewId).layout.mReferenceIds = ids;
}
void ConstraintSet::setBarrierType(int viewId, int type) {
    get(viewId).layout.mBarrierDirection = type;
}

// --- transform / property extras ---
void ConstraintSet::setTranslationZ(int viewId, float translationZ) { get(viewId).transform.translationZ = translationZ; }
void ConstraintSet::setTransformPivotX(int viewId, float pivotX)    { get(viewId).transform.transformPivotX = pivotX; }
void ConstraintSet::setTransformPivotY(int viewId, float pivotY)    { get(viewId).transform.transformPivotY = pivotY; }
void ConstraintSet::setTransformPivot(int viewId, int target)       { get(viewId).transform.transformPivotTarget = target; }
void ConstraintSet::setElevation(int viewId, float elevation) {
    Transform& t = get(viewId).transform;
    t.elevation = elevation;
    t.applyElevation = true;
}
void ConstraintSet::setApplyElevation(int viewId, bool apply) { get(viewId).transform.applyElevation = apply; }
void ConstraintSet::setVisibilityMode(int viewId, int mode)   { get(viewId).propertySet.mVisibilityMode = mode; }
void ConstraintSet::setProgress(int viewId, float progress)   { get(viewId).propertySet.mProgress = progress; }
void ConstraintSet::setEditorAbsoluteX(int viewId, int value) { get(viewId).layout.editorAbsoluteX = value; }
void ConstraintSet::setEditorAbsoluteY(int viewId, int value) { get(viewId).layout.editorAbsoluteY = value; }
void ConstraintSet::setLayoutWrapBehavior(int viewId, int value) { get(viewId).layout.mWrapBehavior = value; }

// --- chain creation (built on connect + weight/style; faithful to AndroidX) ---
void ConstraintSet::createVerticalChain(int topId, int topSide, int bottomId, int bottomSide,
                                        const std::vector<int>& chainIds,
                                        const std::vector<float>& weights, int style) {
    if (chainIds.size() < 2) return;
    if (!weights.empty()) get(chainIds[0]).layout.verticalWeight = weights[0];
    get(chainIds[0]).layout.verticalChainStyle = style;
    connect(chainIds[0], TOP, topId, topSide, 0);
    for (size_t i = 1; i < chainIds.size(); i++) {
        connect(chainIds[i], TOP, chainIds[i - 1], BOTTOM, 0);
        connect(chainIds[i - 1], BOTTOM, chainIds[i], TOP, 0);
        if (!weights.empty()) get(chainIds[i]).layout.verticalWeight = weights[i];
    }
    connect(chainIds.back(), BOTTOM, bottomId, bottomSide, 0);
}

void ConstraintSet::createHorizontalChain(int leftId, int leftSide, int rightId, int rightSide,
                                          const std::vector<int>& chainIds,
                                          const std::vector<float>& weights, int style) {
    if (chainIds.size() < 2) return;
    if (!weights.empty()) get(chainIds[0]).layout.horizontalWeight = weights[0];
    get(chainIds[0]).layout.horizontalChainStyle = style;
    connect(chainIds[0], LEFT, leftId, leftSide, -1);
    for (size_t i = 1; i < chainIds.size(); i++) {
        connect(chainIds[i], LEFT, chainIds[i - 1], RIGHT, -1);
        connect(chainIds[i - 1], RIGHT, chainIds[i], LEFT, -1);
        if (!weights.empty()) get(chainIds[i]).layout.horizontalWeight = weights[i];
    }
    connect(chainIds.back(), RIGHT, rightId, rightSide, -1);
}

void ConstraintSet::createHorizontalChainRtl(int startId, int startSide, int endId, int endSide,
                                             const std::vector<int>& chainIds,
                                             const std::vector<float>& weights, int style) {
    if (chainIds.size() < 2) return;
    if (!weights.empty()) get(chainIds[0]).layout.horizontalWeight = weights[0];
    get(chainIds[0]).layout.horizontalChainStyle = style;
    connect(chainIds[0], START, startId, startSide, -1);
    for (size_t i = 1; i < chainIds.size(); i++) {
        connect(chainIds[i], START, chainIds[i - 1], END, -1);
        connect(chainIds[i - 1], END, chainIds[i], START, -1);
        if (!weights.empty()) get(chainIds[i]).layout.horizontalWeight = weights[i];
    }
    connect(chainIds.back(), END, endId, endSide, -1);
}

// ===========================================================================
// XML loading — Constraint::fillFromAttributeList (Java populateConstraint) +
// ConstraintSet::load(Context, XmlPullParser).
//
// CDROID uses a name-keyed AttributeSet (the XmlPullParser IS-A AttributeSet), so the Java
// TypedArray + styleable-int switch becomes a sequence of name lookups: each attribute is read by
// name with the field's current value as default, so unset attributes are no-ops (equivalent to
// Java iterating only the present attrs).
// ===========================================================================

void ConstraintSet::Constraint::fillFromAttributeList(Context* ctx, const AttributeSet& a) {
    // Any parsed attribute marks these sub-structs as authored (Java sets mApply on each present attr).
    layout.mApply = transform.mApply = propertySet.mApply = motion.mApply = true;

    Layout& l = layout;
    Transform& t = transform;
    PropertySet& p = propertySet;
    Motion& m = motion;
    // TypedArray (binary AXML typed resolution). Never null at runtime —
    // obtainStyledAttributes returns null only for a null mCtx, which never
    // happens post-init (a null return means the widget is unusable: a dev-time
    // bug to fix, not a condition to guard against). Dereferenced unconditionally.
    auto ta = ctx->obtainStyledAttributes(a, R::styleable::Constraint);

    // Record every styleable index this element actually authored, so applyDelta overlays precisely
    // (only the authored fields) instead of guessing by default-difference. Mirrors AndroidX, which
    // drives its sparse Delta from the TypedArray's present indices (a.getIndex(i)); attrs not in the
    // Constraint styleable (e.g. motionTarget) never appear here and are resolved separately below.
    for (size_t i = 0, n = ta->getIndexCount(); i < n; i++) {
        mAuthored.insert((int)ta->getIndex(i));
    }

    // --- id + anchor targets (resolve "parent"/"@id/x" -> int via Context) ---
    // <Constraint> uses android:id; <ConstraintOverride> (ViewTransition delta) uses motionTarget.
    mViewId      = (int)ta->getResourceId(R::styleable::Constraint_id, mViewId);
    // motionTarget is a ConstraintOverride attr (not in the Constraint styleable) — attrs bridge only.
    if (mViewId == View::NO_ID) mViewId = a.getAttributeResourceValue(std::string(), "motionTarget", mViewId);
    // Anchor targets are reference|enum with <enum name="parent" value="0"/>: "@id/x" is stored
    // as a reference (resource id), "parent" as an int enum (0). Match androidx — getResourceId
    // for @id/x, getInt fallback for the "parent" sentinel — else binary AXML leaves every
    // parent-anchored constraint at the member default (UNSET).
    auto anchor = [&](int idx, int def) -> int {
        int v = (int) ta->getResourceId(idx, -1);  // -1 = anchor "unset" sentinel
        if (v == -1) v = ta->getInt(idx, def);
        return v;
    };
    l.leftToLeft   = anchor(R::styleable::Constraint_layout_constraintLeft_toLeftOf, l.leftToLeft);
    l.leftToRight  = anchor(R::styleable::Constraint_layout_constraintLeft_toRightOf, l.leftToRight);
    l.rightToLeft  = anchor(R::styleable::Constraint_layout_constraintRight_toLeftOf, l.rightToLeft);
    l.rightToRight = anchor(R::styleable::Constraint_layout_constraintRight_toRightOf, l.rightToRight);
    l.topToTop     = anchor(R::styleable::Constraint_layout_constraintTop_toTopOf, l.topToTop);
    l.topToBottom  = anchor(R::styleable::Constraint_layout_constraintTop_toBottomOf, l.topToBottom);
    l.bottomToTop  = anchor(R::styleable::Constraint_layout_constraintBottom_toTopOf, l.bottomToTop);
    l.bottomToBottom = anchor(R::styleable::Constraint_layout_constraintBottom_toBottomOf, l.bottomToBottom);
    l.baselineToBaseline = anchor(R::styleable::Constraint_layout_constraintBaseline_toBaselineOf, l.baselineToBaseline);
    l.baselineToTop    = anchor(R::styleable::Constraint_layout_constraintBaseline_toTopOf, l.baselineToTop);
    l.baselineToBottom = anchor(R::styleable::Constraint_layout_constraintBaseline_toBottomOf, l.baselineToBottom);
    l.startToStart = anchor(R::styleable::Constraint_layout_constraintStart_toStartOf, l.startToStart);
    l.startToEnd   = anchor(R::styleable::Constraint_layout_constraintStart_toEndOf, l.startToEnd);
    l.endToStart   = anchor(R::styleable::Constraint_layout_constraintEnd_toStartOf, l.endToStart);
    l.endToEnd     = anchor(R::styleable::Constraint_layout_constraintEnd_toEndOf, l.endToEnd);
    l.circleConstraint = (int)ta->getResourceId(R::styleable::Constraint_layout_constraintCircle, l.circleConstraint);

    // --- guideline / editor absolute ---
    l.guideBegin   = ta->getDimensionPixelOffset(R::styleable::Constraint_layout_constraintGuide_begin, l.guideBegin);
    l.guideEnd     = ta->getDimensionPixelOffset(R::styleable::Constraint_layout_constraintGuide_end,   l.guideEnd);
    l.guidePercent = ta->getFloat(R::styleable::Constraint_layout_constraintGuide_percent, l.guidePercent);
    l.editorAbsoluteX = ta->getDimensionPixelOffset(R::styleable::Constraint_layout_editor_absoluteX, l.editorAbsoluteX);
    l.editorAbsoluteY = ta->getDimensionPixelOffset(R::styleable::Constraint_layout_editor_absoluteY, l.editorAbsoluteY);
    l.orientation     = ta->getInt(R::styleable::Constraint_orientation, l.orientation);

    // --- margins ---
    l.leftMargin   = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginLeft,  l.leftMargin);
    l.rightMargin  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginRight, l.rightMargin);
    l.topMargin    = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginTop,   l.topMargin);
    l.bottomMargin = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginBottom,l.bottomMargin);
    l.startMargin  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginStart, l.startMargin);
    l.endMargin    = ta->getDimensionPixelSize(R::styleable::Constraint_layout_marginEnd,   l.endMargin);
    l.goneLeftMargin   = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginLeft,   l.goneLeftMargin);
    l.goneTopMargin    = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginTop,    l.goneTopMargin);
    l.goneRightMargin  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginRight,  l.goneRightMargin);
    l.goneBottomMargin = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginBottom, l.goneBottomMargin);
    l.goneStartMargin  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginStart,  l.goneStartMargin);
    l.goneEndMargin    = ta->getDimensionPixelSize(R::styleable::Constraint_layout_goneMarginEnd,    l.goneEndMargin);

    // --- bias / chain / weight / ratio ---
    l.horizontalBias = ta->getFloat(R::styleable::Constraint_layout_constraintHorizontal_bias, l.horizontalBias);
    l.verticalBias   = ta->getFloat(R::styleable::Constraint_layout_constraintVertical_bias,   l.verticalBias);
    l.horizontalWeight = ta->getFloat(R::styleable::Constraint_layout_constraintHorizontal_weight, l.horizontalWeight);
    l.verticalWeight   = ta->getFloat(R::styleable::Constraint_layout_constraintVertical_weight,   l.verticalWeight);
    l.horizontalChainStyle = ta->getInt(R::styleable::Constraint_layout_constraintHorizontal_chainStyle, l.horizontalChainStyle);
    l.verticalChainStyle   = ta->getInt(R::styleable::Constraint_layout_constraintVertical_chainStyle,   l.verticalChainStyle);
    l.dimensionRatio = ta->hasValue(R::styleable::Constraint_layout_constraintDimensionRatio) ? ta->getString(R::styleable::Constraint_layout_constraintDimensionRatio) : l.dimensionRatio;

    // --- dimensions / match_constraint ---
    l.mWidth  = ta->getLayoutDimension(R::styleable::Constraint_layout_width,  l.mWidth);
    l.mHeight = ta->getLayoutDimension(R::styleable::Constraint_layout_height, l.mHeight);
    l.widthDefault  = ta->getInt(R::styleable::Constraint_layout_constraintWidth_default,  l.widthDefault);
    l.heightDefault = ta->getInt(R::styleable::Constraint_layout_constraintHeight_default, l.heightDefault);
    l.widthPercent  = ta->getFloat(R::styleable::Constraint_layout_constraintWidth_percent,  l.widthPercent);
    l.heightPercent = ta->getFloat(R::styleable::Constraint_layout_constraintHeight_percent, l.heightPercent);
    l.widthMin  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_constraintWidth_min,  l.widthMin);
    l.widthMax  = ta->getDimensionPixelSize(R::styleable::Constraint_layout_constraintWidth_max,  l.widthMax);
    l.heightMin = ta->getDimensionPixelSize(R::styleable::Constraint_layout_constraintHeight_min, l.heightMin);
    l.heightMax = ta->getDimensionPixelSize(R::styleable::Constraint_layout_constraintHeight_max, l.heightMax);
    l.constrainedWidth  = ta->getBoolean(R::styleable::Constraint_layout_constrainedWidth,  l.constrainedWidth);
    l.constrainedHeight = ta->getBoolean(R::styleable::Constraint_layout_constrainedHeight, l.constrainedHeight);
    l.mWrapBehavior = ta->getInt(R::styleable::Constraint_layout_wrapBehaviorInParent, l.mWrapBehavior);

    // --- circle / barrier / helper ---
    l.circleRadius = ta->getDimensionPixelSize(R::styleable::Constraint_layout_constraintCircleRadius, l.circleRadius);
    l.circleAngle  = ta->getFloat(R::styleable::Constraint_layout_constraintCircleAngle, l.circleAngle);
    l.mBarrierDirection    = ta->getInt(R::styleable::Constraint_barrierDirection, l.mBarrierDirection);
    l.mBarrierMargin       = ta->getDimensionPixelSize(R::styleable::Constraint_barrierMargin, l.mBarrierMargin);
    l.mBarrierAllowsGoneWidgets = ta->getBoolean(R::styleable::Constraint_barrierAllowsGoneWidgets, l.mBarrierAllowsGoneWidgets);
    l.mReferenceIdString   = ta->hasValue(R::styleable::Constraint_constraint_referenced_ids) ? ta->getString(R::styleable::Constraint_constraint_referenced_ids) : l.mReferenceIdString;
    l.constraintTag        = ta->hasValue(R::styleable::Constraint_layout_constraintTag) ? ta->getString(R::styleable::Constraint_layout_constraintTag) : l.constraintTag;

    // --- property set (visibility / alpha / progress) ---
    // android:visibility's attr enum is 0/1/2 (framework res); translate through the
    // flags table right after the read, exactly like androidx populateConstraint
    // (VISIBILITY_FLAGS[a.getInt(...)]) — consumers compare View::INVISIBLE/GONE (0/4/8).
    static constexpr int VISIBILITY_FLAGS[] = {View::VISIBLE, View::INVISIBLE, View::GONE};
    const int visibility = ta->getInt(R::styleable::Constraint_visibility, -1);
    if (visibility >= 0) p.visibility = VISIBILITY_FLAGS[visibility];
    p.alpha      = ta->getFloat(R::styleable::Constraint_alpha, p.alpha);
    p.mProgress  = ta->getFloat(R::styleable::Constraint_motionProgress, p.mProgress);
    p.mVisibilityMode = ta->getInt(R::styleable::Constraint_visibilityMode, p.mVisibilityMode);

    // --- transforms ---
    t.rotation    = ta->getFloat(R::styleable::Constraint_rotation,    t.rotation);
    t.rotationX   = ta->getFloat(R::styleable::Constraint_rotationX,   t.rotationX);
    t.rotationY   = ta->getFloat(R::styleable::Constraint_rotationY,   t.rotationY);
    t.scaleX      = ta->getFloat(R::styleable::Constraint_scaleX,      t.scaleX);
    t.scaleY      = ta->getFloat(R::styleable::Constraint_scaleY,      t.scaleY);
    t.translationX = ta->getDimension(R::styleable::Constraint_translationX, t.translationX);
    t.translationY = ta->getDimension(R::styleable::Constraint_translationY, t.translationY);
    t.translationZ = ta->getDimension(R::styleable::Constraint_translationZ, t.translationZ);
    t.transformPivotX = ta->getDimension(R::styleable::Constraint_transformPivotX, t.transformPivotX);
    t.transformPivotY = ta->getDimension(R::styleable::Constraint_transformPivotY, t.transformPivotY);
    t.transformPivotTarget = (int)ta->getResourceId(R::styleable::Constraint_transformPivotTarget, t.transformPivotTarget);
    if (ta->hasValue(R::styleable::Constraint_elevation)) {
        t.applyElevation = true;
        t.elevation = ta->getDimension(R::styleable::Constraint_elevation, t.elevation);
    }

    // --- motion ---
    m.mAnimateRelativeTo = (int)ta->getResourceId(R::styleable::Constraint_animateRelativeTo, m.mAnimateRelativeTo);
    m.mTransitionEasing  = ta->hasValue(R::styleable::Constraint_transitionEasing) ? ta->getString(R::styleable::Constraint_transitionEasing) : m.mTransitionEasing;
    m.mPathMotionArc     = ta->getInt(R::styleable::Constraint_pathMotionArc, m.mPathMotionArc);
    m.mPathRotate        = ta->getFloat(R::styleable::Constraint_transitionPathRotate, m.mPathRotate);
    m.mMotionStagger     = ta->getFloat(R::styleable::Constraint_motionStagger, m.mMotionStagger);
    m.mDrawPath          = ta->getInt(R::styleable::Constraint_drawPath, m.mDrawPath);
    m.mQuantizeMotionSteps = ta->getInt(R::styleable::Constraint_quantizeMotionSteps, m.mQuantizeMotionSteps);
    m.mQuantizeMotionPhase = ta->getFloat(R::styleable::Constraint_quantizeMotionPhase, m.mQuantizeMotionPhase);
}

void ConstraintSet::load(Context* context, XmlPullParser& parser) {
    // Caller positions `parser` at the <ConstraintSet> START_TAG. We consume through its END_TAG.
    auto toLower = [](std::string s) {
        for (auto& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    };

    // Terminate on END_DOCUMENT (clean) or BAD_DOCUMENT (expat parse error) — otherwise a malformed
    // resource would spin forever, since next() short-circuits on BAD_DOCUMENT.
    while (parser.getEventType() != XmlPullParser::END_DOCUMENT &&
            parser.getEventType() != XmlPullParser::BAD_DOCUMENT) {
        const int eventType = parser.getEventType();
        if (eventType == XmlPullParser::START_TAG) {
            const std::string tag = parser.getName();
            if (tag == "Constraint" || tag == "ConstraintOverride" ||
                    tag == "Guideline"   || tag == "Barrier") {
                loadConstraint(context, parser); // consumes through the element's END_TAG
            }
        } else if (eventType == XmlPullParser::END_TAG) {
            if (toLower(parser.getName()) == "constraintset") {
                return; // consumed the whole ConstraintSet; leave parser at this END_TAG
            }
        }
        parser.next();
    }
}

void ConstraintSet::loadConstraint(Context* ctx, XmlPullParser& parser) {
    // `parser` is at the <Constraint>/<ConstraintOverride>/<Guideline>/<Barrier> START_TAG. Read its
    // own attributes, then its nested sub-elements, and consume through the matching END_TAG.
    Constraint current;
    const std::string openTag = parser.getName();
    current.fillFromAttributeList(ctx, parser); // parser IS-A AttributeSet
    if (openTag == "Guideline") {
        current.layout.mIsGuideline = true;
        current.layout.mApply = true;
    } else if (openTag == "Barrier") {
        current.layout.mHelperType = BARRIER_TYPE;
    }
    auto toLower = [](std::string s) {
        for (auto& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    };
    const std::string openLower = toLower(openTag);

    while (parser.getEventType() != XmlPullParser::END_DOCUMENT &&
            parser.getEventType() != XmlPullParser::BAD_DOCUMENT) {
        parser.next();
        const int eventType = parser.getEventType();
        if (eventType == XmlPullParser::START_TAG) {
            const std::string tag = parser.getName();
            if (tag == "PropertySet" || tag == "Transform" ||
                    tag == "Layout" || tag == "Motion") {
                current.fillFromAttributeList(ctx, parser); // nested sub-element dispatches into sub-structs
            } else if (tag == "CustomAttribute" || tag == "CustomMethod") {
                current.mCustomAttributes.push_back(parseCustomAttribute(ctx, parser));
            }
        } else if (eventType == XmlPullParser::END_TAG) {
            if (toLower(parser.getName()) == openLower) break; // matching close of this constraint
        }
    }
    mConstraints[current.mViewId] = current;
}

// Copy the single field identified by its styleable index from `src` onto `dst`. This is the precise
// per-attribute overlay (Android ConstraintSet.Delta + setDeltaValue): only authored indices are
// touched, so a delta that sets a field to its default value IS applied (the old default-difference
// guess skipped those). Dispatch is an int switch on the styleable index, mirroring AndroidX
// setDeltaValue's switch on its type constant.
static void copyAuthoredField(int attr,
                              const ConstraintSet::Constraint& src,
                              ConstraintSet::Constraint& dst) {
    using namespace internal::R::styleable;
    switch (attr) {
    // --- Layout: anchor targets ---
    case Constraint_layout_constraintLeft_toLeftOf:         dst.layout.leftToLeft = src.layout.leftToLeft; break;
    case Constraint_layout_constraintLeft_toRightOf:        dst.layout.leftToRight = src.layout.leftToRight; break;
    case Constraint_layout_constraintRight_toLeftOf:        dst.layout.rightToLeft = src.layout.rightToLeft; break;
    case Constraint_layout_constraintRight_toRightOf:       dst.layout.rightToRight = src.layout.rightToRight; break;
    case Constraint_layout_constraintTop_toTopOf:           dst.layout.topToTop = src.layout.topToTop; break;
    case Constraint_layout_constraintTop_toBottomOf:        dst.layout.topToBottom = src.layout.topToBottom; break;
    case Constraint_layout_constraintBottom_toTopOf:        dst.layout.bottomToTop = src.layout.bottomToTop; break;
    case Constraint_layout_constraintBottom_toBottomOf:     dst.layout.bottomToBottom = src.layout.bottomToBottom; break;
    case Constraint_layout_constraintBaseline_toBaselineOf: dst.layout.baselineToBaseline = src.layout.baselineToBaseline; break;
    case Constraint_layout_constraintBaseline_toTopOf:      dst.layout.baselineToTop = src.layout.baselineToTop; break;
    case Constraint_layout_constraintBaseline_toBottomOf:   dst.layout.baselineToBottom = src.layout.baselineToBottom; break;
    case Constraint_layout_constraintStart_toStartOf:       dst.layout.startToStart = src.layout.startToStart; break;
    case Constraint_layout_constraintStart_toEndOf:         dst.layout.startToEnd = src.layout.startToEnd; break;
    case Constraint_layout_constraintEnd_toStartOf:         dst.layout.endToStart = src.layout.endToStart; break;
    case Constraint_layout_constraintEnd_toEndOf:           dst.layout.endToEnd = src.layout.endToEnd; break;
    case Constraint_layout_constraintCircle:                dst.layout.circleConstraint = src.layout.circleConstraint; break;
    // --- Layout: guideline / editor / orientation ---
    case Constraint_layout_constraintGuide_begin:   dst.layout.guideBegin = src.layout.guideBegin; break;
    case Constraint_layout_constraintGuide_end:     dst.layout.guideEnd = src.layout.guideEnd; break;
    case Constraint_layout_constraintGuide_percent: dst.layout.guidePercent = src.layout.guidePercent; break;
    case Constraint_layout_editor_absoluteX:        dst.layout.editorAbsoluteX = src.layout.editorAbsoluteX; break;
    case Constraint_layout_editor_absoluteY:        dst.layout.editorAbsoluteY = src.layout.editorAbsoluteY; break;
    case Constraint_orientation:                    dst.layout.orientation = src.layout.orientation; break;
    // --- Layout: margins ---
    case Constraint_layout_marginLeft:    dst.layout.leftMargin = src.layout.leftMargin; break;
    case Constraint_layout_marginRight:   dst.layout.rightMargin = src.layout.rightMargin; break;
    case Constraint_layout_marginTop:     dst.layout.topMargin = src.layout.topMargin; break;
    case Constraint_layout_marginBottom:  dst.layout.bottomMargin = src.layout.bottomMargin; break;
    case Constraint_layout_marginStart:   dst.layout.startMargin = src.layout.startMargin; break;
    case Constraint_layout_marginEnd:     dst.layout.endMargin = src.layout.endMargin; break;
    case Constraint_layout_goneMarginLeft:   dst.layout.goneLeftMargin = src.layout.goneLeftMargin; break;
    case Constraint_layout_goneMarginTop:    dst.layout.goneTopMargin = src.layout.goneTopMargin; break;
    case Constraint_layout_goneMarginRight:  dst.layout.goneRightMargin = src.layout.goneRightMargin; break;
    case Constraint_layout_goneMarginBottom: dst.layout.goneBottomMargin = src.layout.goneBottomMargin; break;
    case Constraint_layout_goneMarginStart:  dst.layout.goneStartMargin = src.layout.goneStartMargin; break;
    case Constraint_layout_goneMarginEnd:    dst.layout.goneEndMargin = src.layout.goneEndMargin; break;
    // --- Layout: bias / chain / weight / ratio ---
    case Constraint_layout_constraintHorizontal_bias:       dst.layout.horizontalBias = src.layout.horizontalBias; break;
    case Constraint_layout_constraintVertical_bias:         dst.layout.verticalBias = src.layout.verticalBias; break;
    case Constraint_layout_constraintHorizontal_weight:     dst.layout.horizontalWeight = src.layout.horizontalWeight; break;
    case Constraint_layout_constraintVertical_weight:       dst.layout.verticalWeight = src.layout.verticalWeight; break;
    case Constraint_layout_constraintHorizontal_chainStyle: dst.layout.horizontalChainStyle = src.layout.horizontalChainStyle; break;
    case Constraint_layout_constraintVertical_chainStyle:   dst.layout.verticalChainStyle = src.layout.verticalChainStyle; break;
    case Constraint_layout_constraintDimensionRatio:        dst.layout.dimensionRatio = src.layout.dimensionRatio; break;
    // --- Layout: dimensions / match_constraint ---
    case Constraint_layout_width:                  dst.layout.mWidth = src.layout.mWidth; break;
    case Constraint_layout_height:                 dst.layout.mHeight = src.layout.mHeight; break;
    case Constraint_layout_constraintWidth_default:  dst.layout.widthDefault = src.layout.widthDefault; break;
    case Constraint_layout_constraintHeight_default: dst.layout.heightDefault = src.layout.heightDefault; break;
    case Constraint_layout_constraintWidth_percent:  dst.layout.widthPercent = src.layout.widthPercent; break;
    case Constraint_layout_constraintHeight_percent: dst.layout.heightPercent = src.layout.heightPercent; break;
    case Constraint_layout_constraintWidth_min:  dst.layout.widthMin = src.layout.widthMin; break;
    case Constraint_layout_constraintWidth_max:  dst.layout.widthMax = src.layout.widthMax; break;
    case Constraint_layout_constraintHeight_min: dst.layout.heightMin = src.layout.heightMin; break;
    case Constraint_layout_constraintHeight_max: dst.layout.heightMax = src.layout.heightMax; break;
    case Constraint_layout_constrainedWidth:  dst.layout.constrainedWidth = src.layout.constrainedWidth; break;
    case Constraint_layout_constrainedHeight: dst.layout.constrainedHeight = src.layout.constrainedHeight; break;
    case Constraint_layout_wrapBehaviorInParent: dst.layout.mWrapBehavior = src.layout.mWrapBehavior; break;
    // --- Layout: circle / barrier / helper ---
    case Constraint_layout_constraintCircleRadius: dst.layout.circleRadius = src.layout.circleRadius; break;
    case Constraint_layout_constraintCircleAngle:  dst.layout.circleAngle = src.layout.circleAngle; break;
    case Constraint_barrierDirection:              dst.layout.mBarrierDirection = src.layout.mBarrierDirection; break;
    case Constraint_barrierMargin:                 dst.layout.mBarrierMargin = src.layout.mBarrierMargin; break;
    case Constraint_barrierAllowsGoneWidgets:      dst.layout.mBarrierAllowsGoneWidgets = src.layout.mBarrierAllowsGoneWidgets; break;
    case Constraint_constraint_referenced_ids:     dst.layout.mReferenceIdString = src.layout.mReferenceIdString; break;
    case Constraint_layout_constraintTag:          dst.layout.constraintTag = src.layout.constraintTag; break;
    // --- PropertySet ---
    case Constraint_visibility:     dst.propertySet.visibility = src.propertySet.visibility; break;
    case Constraint_alpha:          dst.propertySet.alpha = src.propertySet.alpha; break;
    case Constraint_motionProgress: dst.propertySet.mProgress = src.propertySet.mProgress; break;
    case Constraint_visibilityMode: dst.propertySet.mVisibilityMode = src.propertySet.mVisibilityMode; break;
    // --- Transform ---
    case Constraint_rotation:            dst.transform.rotation = src.transform.rotation; break;
    case Constraint_rotationX:           dst.transform.rotationX = src.transform.rotationX; break;
    case Constraint_rotationY:           dst.transform.rotationY = src.transform.rotationY; break;
    case Constraint_scaleX:              dst.transform.scaleX = src.transform.scaleX; break;
    case Constraint_scaleY:              dst.transform.scaleY = src.transform.scaleY; break;
    case Constraint_translationX:        dst.transform.translationX = src.transform.translationX; break;
    case Constraint_translationY:        dst.transform.translationY = src.transform.translationY; break;
    case Constraint_translationZ:        dst.transform.translationZ = src.transform.translationZ; break;
    case Constraint_transformPivotX:     dst.transform.transformPivotX = src.transform.transformPivotX; break;
    case Constraint_transformPivotY:     dst.transform.transformPivotY = src.transform.transformPivotY; break;
    case Constraint_transformPivotTarget: dst.transform.transformPivotTarget = src.transform.transformPivotTarget; break;
    case Constraint_elevation:
        dst.transform.elevation = src.transform.elevation;
        dst.transform.applyElevation = true;
        break;
    // --- Motion ---
    case Constraint_animateRelativeTo:    dst.motion.mAnimateRelativeTo = src.motion.mAnimateRelativeTo; break;
    case Constraint_transitionEasing:     dst.motion.mTransitionEasing = src.motion.mTransitionEasing; break;
    case Constraint_pathMotionArc:        dst.motion.mPathMotionArc = src.motion.mPathMotionArc; break;
    case Constraint_transitionPathRotate: dst.motion.mPathRotate = src.motion.mPathRotate; break;
    case Constraint_motionStagger:        dst.motion.mMotionStagger = src.motion.mMotionStagger; break;
    case Constraint_drawPath:             dst.motion.mDrawPath = src.motion.mDrawPath; break;
    case Constraint_quantizeMotionSteps:  dst.motion.mQuantizeMotionSteps = src.motion.mQuantizeMotionSteps; break;
    case Constraint_quantizeMotionPhase:  dst.motion.mQuantizeMotionPhase = src.motion.mQuantizeMotionPhase; break;
    default: break; // structural/unknown indices (id, motionTarget, xmlns) are not copied fields.
    }
}

void ConstraintSet::applyDelta(Constraint& target) const {
    // Precise per-attribute overlay: copy only the fields the delta's <ConstraintOverride> actually
    // authored (recorded in mAuthored during fillFromAttributeList). This matches Android's sparse
    // Delta (ConstraintSet.Delta + setDeltaValue) — a delta setting a field to its default value IS
    // applied, and an unrelated field is never clobbered. Custom attributes are appended.
    auto it = mConstraints.find(target.mViewId);
    if (it != mConstraints.end()) {
        const Constraint& d = it->second;
        for (int attr : d.mAuthored) copyAuthoredField(attr, d, target);
        for (const auto& ca : d.mCustomAttributes) target.mCustomAttributes.push_back(ca);
    }
    // Set-level customs (a ViewTransition's direct <CustomAttribute> children) apply to every target.
    for (const auto& ca : mCustomAttributes) target.mCustomAttributes.push_back(ca);
}

} // namespace cdroid
