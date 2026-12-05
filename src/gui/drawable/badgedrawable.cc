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
#include <drawable/badgedrawable.h>
#include <content/numberformat.h>
#include <drawable/badgeutils.h>
#include <drawable/badgestate.h>
#include <animation/animationutils.h>
#include <widget/framelayout.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <content/typedarray.h>
using namespace cdroid::internal;
#include <core/xmlpullparser.h>
#include <core/typeface.h>
#include <text/textutils.h>
#include <widget/internal_R.h>
namespace cdroid{
using namespace cdroid::internal;

BadgeState::State*BadgeDrawable::getSavedState()const{
    return mState->getOverridingState();
}

BadgeDrawable* BadgeDrawable::createFromState(Context* context, BadgeState::State* savedState) {
    BadgeDrawable* badge = new BadgeDrawable(context, 0, 0, 0, savedState);
    return badge;
}

BadgeDrawable::~BadgeDrawable(){
    delete mShapeDrawable;
    delete mState;
}

BadgeDrawable* BadgeDrawable::create(Context* context) {
    return new BadgeDrawable(context, 0, 0, 0, nullptr);
}

BadgeDrawable* BadgeDrawable::createFromResource(Context* context, int id) {
    int type;
    auto parser = context->getResources().getXml(id);
    const AttributeSet& attrs = *parser;
    if(!*parser)return nullptr;
    while( ((type=parser->next())!=XmlPullParser::START_TAG) && (type!=XmlPullParser::END_DOCUMENT)){
        //NOTHING
    }
    const std::string tag=parser->getName();
    LOGE_IF(tag.compare("badge"),"invalid resource tag:%s[0x%x] ",tag.c_str(),id);
    return new BadgeDrawable(context, id, 0, 0, nullptr/*style*/);
}

void BadgeDrawable::setVisible(bool visible) {
    mState->setVisible(visible);
    onVisibilityUpdated();
}

void BadgeDrawable::onVisibilityUpdated(){
    bool visible = mState->isVisible();
    Drawable::setVisible(visible,/*restart*/false);
}

void BadgeDrawable::setBadgeFixedEdge(int fixedEdge) {
    if (mState->mBadgeFixedEdge != fixedEdge) {
        mState->mBadgeFixedEdge = fixedEdge;
        updateCenterAndBounds();
    }
}

void BadgeDrawable::restoreState() {
    onBadgeShapeAppearanceUpdated();
    onBadgeTextAppearanceUpdated();

    onMaxBadgeLengthUpdated();

    onBadgeContentUpdated();
    //onAlphaUpdated();
    onBackgroundColorUpdated();
    onBadgeTextColorUpdated();
    onBadgeGravityUpdated();

    updateCenterAndBounds();
    onVisibilityUpdated();
}

BadgeDrawable::BadgeDrawable(Context* context,int badgeResId,
            int defStyleAttr,int defStyleRes,BadgeState::State*savedState) {
    mContext = context;
    mAnchorView = nullptr;
    mCustomBadgeParent = nullptr;
    mBadgeRadius = 6;
    mBadgeCenterX = 0;
    mBadgeCenterY = 0;
    mCornerRadius = BADGE_RADIUS_NOT_SPECIFIED;
    mBadgeWithTextRadius =6;
    mMaxBadgeNumber =BADGE_CONTENT_NOT_TRUNCATED;
    // Construction-frozen like master's BadgeState.numberLocale.
    mNumberLocale = Locale::getDefault();
    //ThemeEnforcement.checkMaterialTheme(context);
    //Resources res = context.getResources();
    mShapeDrawable = new GradientDrawable();

    mState =new BadgeState(context,badgeResId,defStyleAttr,defStyleRes,savedState);
    mBadgeWidePadding = context->getDimensionPixelSize(R::dimen::mtrl_badge_long_text_horizontal_padding);

    mState = new BadgeState(context,badgeResId,defStyleAttr,defStyleRes,savedState);
    //setBackgroundColor(mState->mBackgroundColor);
    //mTextPaint.setTextAlign(Paint::Align::CENTER);
    // AOSP default: R.style.TextAppearance_MaterialComponents_Badge (not shipped
    // in the CDROID framework res; resolve by name, 0 keeps the paint defaults).
    setTextAppearance(context->getResources().getIdentifier(
            "TextAppearance.MaterialComponents.Badge", "style", "cdroid"));
    restoreState();
}

void BadgeDrawable::updateBadgeCoordinates(View* anchorView) {
    updateBadgeCoordinates(anchorView, nullptr);
}

void BadgeDrawable::updateBadgeCoordinates(View* anchorView, FrameLayout* customBadgeParent) {
    mAnchorView = anchorView;
    mCustomBadgeParent = customBadgeParent;

    updateAnchorParentToNotClip(anchorView);
    updateCenterAndBounds();
    invalidateSelf();
}

/** Returns a {@link FrameLayout} that will set this {@code BadgeDrawable} as its foreground. */
FrameLayout* BadgeDrawable::getCustomBadgeParent() {
    return mCustomBadgeParent != nullptr ? mCustomBadgeParent : nullptr;
}

void BadgeDrawable::tryWrapAnchorInCompatParent(View* anchorView) {
    ViewGroup* anchorViewParent = (ViewGroup*) anchorView->getParent();
    if ((anchorViewParent != nullptr && anchorViewParent->getId() == R::id::mtrl_anchor_parent)
        || (mCustomBadgeParent != nullptr && mCustomBadgeParent == anchorViewParent)) {
        return;
    }
    // Must call this before wrapping the anchor in a FrameLayout.
    updateAnchorParentToNotClip(anchorView);
  
    // Create FrameLayout and configure it to wrap the anchor.
    FrameLayout* frameLayout = new FrameLayout(anchorView->getContext());
    frameLayout->setId(R::id::mtrl_anchor_parent);
    frameLayout->setClipChildren(false);
    frameLayout->setClipToPadding(false);
    frameLayout->setLayoutParams(anchorView->getLayoutParams());/*maybe caused double free in cdroid*/
    frameLayout->setMinimumWidth(anchorView->getWidth());
    frameLayout->setMinimumHeight(anchorView->getHeight());
  
    const int anchorIndex = anchorViewParent->indexOfChild(anchorView);
    anchorViewParent->removeViewAt(anchorIndex);
    anchorView->setLayoutParams(new LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
  
    frameLayout->addView(anchorView);
    anchorViewParent->addView(frameLayout, anchorIndex);
    mCustomBadgeParent = frameLayout;
  
    // Update the badge's coordinates after the FrameLayout has been added to the view hierarchy and
    // has a size.
    frameLayout->post([this,anchorView,frameLayout](){
            updateBadgeCoordinates(anchorView, frameLayout);
        });
}

void BadgeDrawable::updateAnchorParentToNotClip(View* anchorView) {
    ViewGroup* anchorViewParent = (ViewGroup*) anchorView->getParent();
    anchorViewParent->setClipChildren(false);
    anchorViewParent->setClipToPadding(false);
}

int BadgeDrawable::getBackgroundColor() const{
    return mShapeDrawable->getColor()->getDefaultColor();
}

void BadgeDrawable::setBackgroundColor(int backgroundColor) {
    mState->setBackgroundColor(backgroundColor);
    onBackgroundColorUpdated();
}

void BadgeDrawable::onBackgroundColorUpdated(){
    auto  backgroundColorStateList = ColorStateList::valueOf(mState->getBackgroundColor());
    if (mShapeDrawable->getColor()!=backgroundColorStateList){
        mShapeDrawable->setColor(backgroundColorStateList);
        invalidateSelf();
    }
}

int BadgeDrawable::getBadgeTextColor() const{
    return mState->getBadgeTextColor();
}

void BadgeDrawable::setBadgeTextColor(int badgeTextColor) {
    if (mState->getBadgeTextColor() != badgeTextColor){
        mState->setBadgeTextColor (badgeTextColor);
        mTextPaint.setColor(badgeTextColor);
        onBadgeTextColorUpdated();
    }
}

void BadgeDrawable::onBadgeTextColorUpdated() {
    //textDrawableHelper.getTextPaint().setColor(state.getBadgeTextColor());
    invalidateSelf();
}

bool BadgeDrawable::hasNumber() const{
    return !mState->hasText()&&mState->hasNumber();
}

int BadgeDrawable::getNumber() const{
    return mState->hasNumber()?mState->getNumber():0;
}

void BadgeDrawable::setNumber(int number) {
    number = std::max(0, number);
    if (mState->getNumber() != number) {
        mState->setNumber(number);
        mNumberBadgeTextDirty = true;
        updateCenterAndBounds();
        onNumberUpdated();
    }
}

/** Resets any badge number so that a numberless badge will be displayed. */
void BadgeDrawable::clearNumber() {
    if(mState->hasNumber()){
        mState->clearNumber();
        mNumberBadgeTextDirty = true;
        onNumberUpdated();
    }
}

void BadgeDrawable::onNumberUpdated() {
    // The text has priority over the number so when the number changes, the badge is updated
    // only if there is no text.
    if (!hasText()) {
        onBadgeContentUpdated();
    }
}

bool BadgeDrawable::hasText()const{
    return mState->hasText();
}

const std::u16string& BadgeDrawable::getTextU16()const{
    return mState->getTextU16();
}

std::string BadgeDrawable::getText()const{
    return mState->getText();   // boundary conversion
}

void BadgeDrawable::setText(const std::u16string& text) {
    if (mState->getTextU16()!= text) {
        mState->setText(text);
        onTextUpdated();
    }
}

void BadgeDrawable::setText(const std::string& text) {
    setText(TextUtils::utf8_utf16(text));   // boundary conversion
}

void BadgeDrawable::clearText(){
    if(mState->hasText()){
        mState->clearText();
        onTextUpdated();
    }
}

void BadgeDrawable::onTextUpdated() {
    // The text has priority over the number so any text change updates the badge content.
    onBadgeContentUpdated();
}

int BadgeDrawable::getMaxCharacterCount() const{
     return mState->getMaxCharacterCount();
}

void BadgeDrawable::setMaxCharacterCount(int maxCharacterCount) {
    if (mState->getMaxCharacterCount() != maxCharacterCount) {
       mState->setMaxCharacterCount(maxCharacterCount);
       onMaxBadgeLengthUpdated();
    }
}

int BadgeDrawable::getMaxNumber() const{
    return mState->getMaxNumber();
}

void BadgeDrawable::setMaxNumber(int maxNumber) {
    if (mState->getMaxNumber() != maxNumber) {
        mState->setMaxNumber(maxNumber);
        onMaxBadgeLengthUpdated();
    }
}

void BadgeDrawable::onMaxBadgeLengthUpdated() {
    updateMaxBadgeNumber();
    //textDrawableHelper.setTextSizeDirty(true);
    updateCenterAndBounds();
    invalidateSelf();
}

int BadgeDrawable::getBadgeGravity() const{
    return mState->getBadgeGravity();
}

void BadgeDrawable::setBadgeGravity(int gravity) {
    if (mState->getBadgeGravity() != gravity) {
        mState->setBadgeGravity(gravity);
         onBadgeGravityUpdated();
    }
}
void BadgeDrawable::onBadgeGravityUpdated(){
    if (mAnchorView != nullptr && mAnchorView != nullptr) {
        updateBadgeCoordinates(
            mAnchorView, mCustomBadgeParent != nullptr ? mCustomBadgeParent : nullptr);
    }
}

bool BadgeDrawable::isStateful() const{
    return false;
}

void BadgeDrawable::setColorFilter(const cdroid::RefPtr<ColorFilter>& colorFilter) {
    // Intentionally empty.
}

int BadgeDrawable::getAlpha()const {
    return mState->getAlpha();
}

void BadgeDrawable::setAlpha(int alpha) {
    mState->setAlpha(alpha);
    mTextPaint.setAlpha(alpha);
    invalidateSelf();
}

int BadgeDrawable::getOpacity() const{
    return PixelFormat::TRANSLUCENT;
}

/** Returns the height at which the badge would like to be laid out. */
int BadgeDrawable::getIntrinsicHeight() {
    return mBadgeBounds.height;
}

/** Returns the width at which the badge would like to be laid out. */
int BadgeDrawable::getIntrinsicWidth() {
    return mBadgeBounds.width;
}

void BadgeDrawable::draw(Canvas& canvas) {
    Rect bounds = getBounds();
    if (bounds.empty() || getAlpha() == 0 || !isVisible()) {
        return;
    }
    mShapeDrawable->draw(canvas);
    if (hasBadgeContent()) {
        drawBadgeContent(canvas);
    }
}

void BadgeDrawable::onTextSizeChange() {
    invalidateSelf();
}

bool BadgeDrawable::onStateChange(const std::vector<int>& state) {
    return Drawable::onStateChange(state);
}

void BadgeDrawable::setContentDescriptionNumberless(const std::string& charSequence) {
    mState->setContentDescriptionNumberless(charSequence);
}

/*void BadgeDrawable::setContentDescriptionQuantityStringsResource(int stringsResource) {
    mState->contentDescriptionQuantityStrings = stringsResource;
}*/

void BadgeDrawable::setContentDescriptionExceedsMaxBadgeNumberStringResource(int stringsResource) {
    //mState->setContentDescriptionExceedsMaxBadgeNumberRes(stringsResource);
}

std::string BadgeDrawable::getContentDescription() const{
    /*if (!isVisible()) {
        return null;
    }
    if (hasNumber()) {
        if (mState.contentDescriptionQuantityStrings > 0) {
          Context context = mContext.get();
          if (context == null) {
              return null;
          }
          if (getNumber() <= mMaxBadgeNumber) {
              return context
                  .getResources()
                  .getQuantityString(
                      mState.contentDescriptionQuantityStrings, getNumber(), getNumber());
          } else {
              return context.getString(
                  mState.contentDescriptionExceedsMaxBadgeNumberRes, mMaxBadgeNumber);
          }
        } else {
            return null;
        }
    } else {
        return mState->contentDescriptionNumberless;
    }*/
    return"";
}

void BadgeDrawable::setHorizontalOffset(int px) {
    setHorizontalOffsetWithoutText(px);
    setHorizontalOffsetWithText(px);
}

int BadgeDrawable::getHorizontalOffset() const{
    return mState->getHorizontalOffsetWithoutText();
}

void BadgeDrawable::setHorizontalOffsetWithoutText(int px) {
    mState->setHorizontalOffsetWithoutText(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getHorizontalOffsetWithoutText() const{
    return mState->getHorizontalOffsetWithoutText();
}

void BadgeDrawable::setHorizontalOffsetWithText(int px) {
    mState->setHorizontalOffsetWithText(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getHorizontalOffsetWithText() const{
    return mState->getHorizontalOffsetWithText();
}

void BadgeDrawable::setVerticalOffset(int px) {
    setVerticalOffsetWithoutText(px);
    setVerticalOffsetWithText(px);
}

int BadgeDrawable::getVerticalOffset() const{
    return mState->getVerticalOffsetWithoutText();
}

void BadgeDrawable::setVerticalOffsetWithoutText(int px) {
    mState->setVerticalOffsetWithoutText(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getVerticalOffsetWithoutText()const{
    return mState->getVerticalOffsetWithoutText();
}

void BadgeDrawable::setVerticalOffsetWithText(int px) {
    mState->setVerticalOffsetWithText(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getVerticalOffsetWithText() const{
    return mState->getVerticalOffsetWithText();
}

void BadgeDrawable::setLargeFontVerticalOffsetAdjustment(int px) {
    mState->setLargeFontVerticalOffsetAdjustment(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getLargeFontVerticalOffsetAdjustment() const{
    return mState->getLargeFontVerticalOffsetAdjustment();
}

void BadgeDrawable::setAdditionalVerticalOffset(int px) {
    mState->setAdditionalVerticalOffset(px);
    updateCenterAndBounds();
}

int BadgeDrawable::getAdditionalVerticalOffset() const{
    return mState->getAdditionalVerticalOffset();
}

void BadgeDrawable::setTextAppearance(int resId) {
    // AOSP resolves the @StyleRes id directly (TextAppearance helper); no
    // string→AttributeSet round-trip.
    auto ta = mContext->obtainStyledAttributes(resId, R::styleable::TextAppearance);
    if (!ta) return;
    const int textSize = ta->getDimensionPixelSize(R::styleable::TextAppearance_textSize, 12);
    Typeface* tf = Typeface::create(ta->getString(R::styleable::TextAppearance_fontFamily), 0);
    mTextPaint.setTypeface(tf);
    mTextPaint.setTextSize(textSize);
    ta->getColor(R::styleable::TextAppearance_textColor, 0);
}

void BadgeDrawable::onBadgeTextAppearanceUpdated() {
    if (mContext == nullptr) {
        return;
    }
    auto ta = mContext->obtainStyledAttributes(mState->getTextAppearanceResId(), R::styleable::TextAppearance);
    const int fontSize = ta->getDimensionPixelSize(R::styleable::TextAppearance_textSize, mTextPaint.getTextSize());
    mTextPaint.setTextSize(fontSize);
    /*TextAppearance textAppearance = new TextAppearance(context, state.getTextAppearanceResId());
    if (textDrawableHelper.getTextAppearance() == textAppearance) {
        return;
    }
    //textDrawableHelper.setTextAppearance(textAppearance, context);
    */
    onBadgeTextColorUpdated();
    updateCenterAndBounds();
    invalidateSelf();
}

void BadgeDrawable::setBadgeWithoutTextShapeAppearance(const std::string& id) {
    mState->setBadgeShapeAppearanceResId(id);
    onBadgeShapeAppearanceUpdated();
}

void BadgeDrawable::setBadgeWithoutTextShapeAppearanceOverlay(const std::string& id) {
    mState->setBadgeShapeAppearanceOverlayResId(id);
    onBadgeShapeAppearanceUpdated();
}

void BadgeDrawable::setBadgeWithTextShapeAppearance(const std::string& id) {
    mState->setBadgeWithTextShapeAppearanceResId(id);
    onBadgeShapeAppearanceUpdated();
}

void BadgeDrawable::setBadgeWithTextShapeAppearanceOverlay(const std::string& id) {
    mState->setBadgeWithTextShapeAppearanceOverlayResId(id);
    onBadgeShapeAppearanceUpdated();
}
void BadgeDrawable::onBadgeShapeAppearanceUpdated() {
    if (mContext == nullptr) {
        return;
    }
    /*shapeDrawable.setShapeAppearanceModel(
      ShapeAppearanceModel.builder(
              context,
              hasBadgeContent()
                  ? state.getBadgeWithTextShapeAppearanceResId()
                  : state.getBadgeShapeAppearanceResId(),
              hasBadgeContent()
                  ? state.getBadgeWithTextShapeAppearanceOverlayResId()
                  : state.getBadgeShapeAppearanceOverlayResId())
          .build());*/
    invalidateSelf();
}

void BadgeDrawable::updateCenterAndBounds() {
    View* anchorView = mAnchorView != nullptr ? mAnchorView : nullptr;
    if (mContext == nullptr || anchorView == nullptr) {
        return;
    }

    Rect anchorRect;
    Rect tmpRect = mBadgeBounds;
    // Retrieves the visible bounds of the anchor view.
    anchorView->getDrawingRect(anchorRect);
  
    ViewGroup* customBadgeParent = mCustomBadgeParent != nullptr ? mCustomBadgeParent : nullptr;
    if (customBadgeParent != nullptr) {
        // Calculates coordinates relative to the parent.
        customBadgeParent->offsetDescendantRectToMyCoords(anchorView, anchorRect);
    }
  
    calculateCenterAndBounds(anchorRect, anchorView);
  
    BadgeUtils::updateBadgeBounds(mBadgeBounds, mBadgeCenterX, mBadgeCenterY, mHalfBadgeWidth, mHalfBadgeHeight);
 
    if(mCornerRadius!=BADGE_RADIUS_NOT_SPECIFIED){
        mShapeDrawable->setCornerRadius(mCornerRadius);
    }
    if (tmpRect!=mBadgeBounds) {
        mShapeDrawable->setBounds(mBadgeBounds);
    }
}

int BadgeDrawable::getTotalVerticalOffsetForState() const{
    int vOffset = mState->getVerticalOffsetWithoutText();
    if (hasBadgeContent()) {
        vOffset = mState->getVerticalOffsetWithText();
        if (mContext != nullptr) {
             float progress =
              AnimationUtils::lerp(0.f, 1.f,FONT_SCALE_THRESHOLD, 1.f, 1.f/*MaterialResources.getFontScale(mContext)*/ - 1.f);
              vOffset = AnimationUtils::lerp(vOffset, vOffset - mState->getLargeFontVerticalOffsetAdjustment(), progress);
        }
    }

    // If the offset alignment mode is at the edge of the anchor, we want to move the badge
    // so that its origin is at the edge.
    if (mState->mOffsetAlignmentMode == OFFSET_ALIGNMENT_MODE_EDGE) {
        vOffset -= std::round(mHalfBadgeHeight);
    }
    return vOffset + mState->getAdditionalVerticalOffset();
}

int BadgeDrawable::getTotalHorizontalOffsetForState() const{
    int hOffset = hasBadgeContent()
          ? mState->getHorizontalOffsetWithText()
          : mState->getHorizontalOffsetWithoutText();
    // If the offset alignment mode is legacy, then we want to add the legacy inset to the offset.
    if (mState->mOffsetAlignmentMode == OFFSET_ALIGNMENT_MODE_LEGACY) {
        hOffset += hasBadgeContent() ? mState->mHorizontalInsetWithText : mState->mHorizontalInset;
    }
    return hOffset + mState->getAdditionalHorizontalOffset();
}

void BadgeDrawable::calculateCenterAndBounds(const Rect& anchorRect, View* anchorView) {
    mCornerRadius = hasBadgeContent()?mState->mBadgeWithTextRadius:mState->mBadgeRadius;
    if (mCornerRadius != BADGE_RADIUS_NOT_SPECIFIED) {
        mHalfBadgeWidth = mCornerRadius;
        mHalfBadgeHeight = mCornerRadius;
    } else {
        mHalfBadgeWidth =
          std::round(hasBadgeContent() ? mState->mBadgeWithTextWidth / 2 : mState->mBadgeWidth / 2);
        mHalfBadgeHeight =
          std::round(hasBadgeContent() ? mState->mBadgeWithTextHeight / 2 : mState->mBadgeHeight / 2);
    }

    // If the badge has a number, we want to make sure that the badge is at least tall/wide
    // enough to encompass the text with padding.
    if(hasBadgeContent()){
        const std::u16string badgeContent = getBadgeContentU16();
        const auto badgeTextWidth = mTextPaint.measureText(badgeContent.c_str(), 0, (int)badgeContent.length());
        const auto fm = mTextPaint.getFontMetricsInt();
        mHalfBadgeWidth = std::max(mHalfBadgeWidth,
              badgeTextWidth/2.f  + mState->getBadgeHorizontalPadding());

        mHalfBadgeHeight = std::max(mHalfBadgeHeight,
              float(fm.bottom-fm.top)/2.f + mState->getBadgeVerticalPadding());

        // If the badge has text, it should at least have the same width as it does height
        mHalfBadgeWidth = std::max(mHalfBadgeWidth, mHalfBadgeHeight);
    }

    const int totalVerticalOffset = getTotalVerticalOffsetForState();
    switch (mState->getBadgeGravity()) {
    case BOTTOM_END:
    case BOTTOM_START:
        mBadgeCenterY = anchorRect.bottom() - totalVerticalOffset;
        break;
    case TOP_END:
    case TOP_START:
    default:
        mBadgeCenterY = anchorRect.top + totalVerticalOffset;
        break;
    }
  
    const int totalHorizontalOffset = getTotalHorizontalOffsetForState();
    // Update the centerX based on the badge width and 'inset' from start or end boundary of anchor.
    switch (mState->getBadgeGravity()) {
    case BOTTOM_START:
    case TOP_START:
        mBadgeCenterX = mState->mBadgeFixedEdge == BADGE_FIXED_EDGE_START
            ? (anchorView->getLayoutDirection() == View::LAYOUT_DIRECTION_LTR
              ? anchorRect.left + mHalfBadgeWidth -(mHalfBadgeHeight*2 -totalHorizontalOffset)
              : anchorRect.right() - mHalfBadgeWidth +(mHalfBadgeHeight*2 - totalHorizontalOffset))
            : (anchorView->getLayoutDirection() == View::LAYOUT_DIRECTION_LTR
                ? anchorRect.left - mHalfBadgeWidth + totalHorizontalOffset
                : anchorRect.right() + mHalfBadgeWidth - totalHorizontalOffset);
      break;
    case BOTTOM_END:
    case TOP_END:
    default:
        mBadgeCenterX = mState->mBadgeFixedEdge ==BADGE_FIXED_EDGE_START
            ? (anchorView->getLayoutDirection() == View::LAYOUT_DIRECTION_LTR
              ? anchorRect.right() + mHalfBadgeWidth - totalHorizontalOffset
              : anchorRect.left - mHalfBadgeWidth + totalHorizontalOffset)
            : (anchorView->getLayoutDirection() == View::LAYOUT_DIRECTION_RTL
              ? anchorRect.right() - mHalfBadgeWidth + (mHalfBadgeHeight * 2 - totalHorizontalOffset)
              : anchorRect.left + mHalfBadgeWidth - (mHalfBadgeHeight * 2 - totalHorizontalOffset)); 

        break;
    }
    if (mState->isAutoAdjustedToGrandparentBounds()) {
        autoAdjustWithinGrandparentBounds(anchorView);
    } else {
        autoAdjustWithinViewBounds(anchorView, nullptr);
    }
}

void BadgeDrawable::autoAdjustWithinViewBounds(View* anchorView, View* ancestorView) {
    // The top of the badge may be cut off by the anchor view's ancestor view if clipChildren is
    // false (eg. in the case of the bottom navigation bar). If that is the case, we should adjust
    // the position of the badge.
  
    float totalAnchorYOffset;
    float totalAnchorXOffset;
    ViewGroup* anchorParent;
    // If there is a custom badge parent, we should use its coordinates instead of the anchor
    // view's parent.
    ViewGroup* customAnchorParent = getCustomBadgeParent();
    if (customAnchorParent == nullptr) {
        totalAnchorYOffset = anchorView->getY();
        totalAnchorXOffset = anchorView->getX();
        anchorParent = anchorView->getParent();
    } else {
        totalAnchorYOffset = 0;
        totalAnchorXOffset = 0;
        anchorParent = customAnchorParent;
    }
  
    ViewGroup* currentViewParent = anchorParent;
    while (/*currentViewParent instanceof View &&*/currentViewParent&& currentViewParent != ancestorView) {
        ViewGroup* viewGrandparent = currentViewParent->getParent();
        if (viewGrandparent==nullptr|| viewGrandparent->getClipChildren()) {
            break;
        }
        View* currentViewGroup = currentViewParent;
        totalAnchorYOffset += currentViewGroup->getY();
        totalAnchorXOffset += currentViewGroup->getX();
        currentViewParent = currentViewParent->getParent();
    }
  
    // If currentViewParent is not a View, all ancestor Views did not clip their children
    /*if (!(currentViewParent instanceof View)) {
        return;
    }*/
  
    float topCutOff = getTopCutOff(totalAnchorYOffset);
    float leftCutOff = getLeftCutOff(totalAnchorXOffset);
    float bottomCutOff = getBottomCutOff(currentViewParent->getHeight(), totalAnchorYOffset);
    float rightCutOff = getRightCutoff(currentViewParent->getWidth(), totalAnchorXOffset);
  
    // If there's any part of the badge that is cut off, we move the badge accordingly.
    if (topCutOff < 0) {
        mBadgeCenterY += std::abs(topCutOff);
    }
    if (leftCutOff < 0) {
        mBadgeCenterX += std::abs(leftCutOff);
    }
    if (bottomCutOff > 0) {
        mBadgeCenterY -= std::abs(bottomCutOff);
    }
    if (rightCutOff > 0) {
        mBadgeCenterX -= std::abs(rightCutOff);
    }
}

/** Adjust the badge placement so it is within its anchor's grandparent view. */
void BadgeDrawable::autoAdjustWithinGrandparentBounds(View* anchorView) {
    // If there is a custom badge parent, we should use its coordinates instead of the anchor
    // view's parent.
    ViewGroup* customAnchor = getCustomBadgeParent();
    ViewGroup* anchorParent = nullptr;
    if (customAnchor == nullptr) {
        anchorParent = anchorView->getParent();
    } else {
        anchorParent = customAnchor;
    }
    if (1/*anchorParent instanceof View && anchorParent.getParent() instanceof View*/) {
        autoAdjustWithinViewBounds(anchorView, anchorParent->getParent());
    }
}

float BadgeDrawable::getTopCutOff(float totalAnchorYOffset) const{
    return mBadgeCenterY - mHalfBadgeHeight + totalAnchorYOffset;
}

float BadgeDrawable::getLeftCutOff(float totalAnchorXOffset) const{
    return mBadgeCenterX - mHalfBadgeWidth + totalAnchorXOffset;
}

float BadgeDrawable::getBottomCutOff(float ancestorHeight, float totalAnchorYOffset) const{
    return mBadgeCenterY + mHalfBadgeHeight - ancestorHeight + totalAnchorYOffset;
}

float BadgeDrawable::getRightCutoff(float ancestorWidth, float totalAnchorXOffset) const{
    return mBadgeCenterX + mHalfBadgeWidth - ancestorWidth + totalAnchorXOffset;
}

void BadgeDrawable::drawBadgeContent(Canvas& canvas) {
    const std::u16string badgeContent = getBadgeContentU16();   // u16 end to end: the old path transcode+measure-convert ran on EVERY draw
    const auto fm = mTextPaint.getFontMetricsInt();
    const auto badgeTextWidth = mTextPaint.measureText(badgeContent.c_str(), 0, (int)badgeContent.length());
    const auto badgeTextHeight= fm.bottom - fm.top;
    canvas.set_color(mState->getBadgeTextColor());
    mTextPaint.drawTextRun(canvas,badgeContent.c_str(),0,badgeContent.length(),0,badgeContent.length(),
            mBadgeCenterX - badgeTextWidth/2.f,
            (float)mBadgeBounds.top + (mBadgeBounds.height-badgeTextHeight)/2.f - fm.ascent,
            getLayoutDirection()==LayoutDirection::RTL);
}

bool BadgeDrawable::hasBadgeContent() const{
    return hasText() || hasNumber();
}

std::u16string BadgeDrawable::getBadgeContentU16() const{
    if (hasText()) {
        return getTextBadgeTextU16();
    } else if (hasNumber()) {
        return getNumberBadgeTextU16();
    } else {
        return std::u16string();
    }
}

std::u16string BadgeDrawable::getTextBadgeTextU16() const{
    std::u16string text = getTextU16();
    const int maxCharacterCount = getMaxCharacterCount();
    if (maxCharacterCount == BADGE_CONTENT_NOT_TRUNCATED) {
        return text;
    }
    // Truncation counts UTF-16 CODE UNITS — Java's String.length semantics.
    // The old byte-domain substr could cut a multibyte UTF-8 codepoint in
    // half (mojibake tail for CJK text).
    if(text.length()>(size_t)maxCharacterCount){
        if(mContext==nullptr){
            return std::u16string();
        }
        text = text.substr(0,(size_t)maxCharacterCount-1);
        return text + u"\u2026";
    } else {
        return text;
    }
}

std::u16string BadgeDrawable::getNumberBadgeTextU16() const{
    if (!mNumberBadgeTextDirty)
        return mCachedNumberBadgeText;
    mNumberBadgeTextDirty = false;
    // If number exceeds max count, show badgeMaxCount+ instead of the number.
    if (mMaxBadgeNumber == BADGE_CONTENT_NOT_TRUNCATED || getNumber() <= mMaxBadgeNumber) {
        // material master: NumberFormat.getInstance(numberLocale).format —
        // the badge number localizes (localized digits are NOT plain ASCII —
        // decode properly, never widen). Constructed once per number/max
        // change, not per frame.
        mCachedNumberBadgeText = TextUtils::utf8_utf16(NumberFormat::getInstance(mNumberLocale)->format(getNumber()));
    } else {
        if(mContext==nullptr){
            mCachedNumberBadgeText.clear();
        } else {
            mCachedNumberBadgeText = TextUtils::utf8_utf16(std::to_string(mMaxBadgeNumber) + DEFAULT_EXCEED_MAX_BADGE_NUMBER_SUFFIX);
        }
        /*return String.format(
            state.getNumberLocale(),
            context.getString(R.string.mtrl_exceed_max_badge_number_suffix),
            maxBadgeNumber,DEFAULT_EXCEED_MAX_BADGE_NUMBER_SUFFIX);
        */
    }
    return mCachedNumberBadgeText;
}

void BadgeDrawable::onBadgeContentUpdated() {
    //textDrawableHelper.setTextSizeDirty(true);
    onBadgeShapeAppearanceUpdated();
    updateCenterAndBounds();
    invalidateSelf();
}

void BadgeDrawable::updateMaxBadgeNumber() {
    if(getMaxCharacterCount() != BADGE_CONTENT_NOT_TRUNCATED){
        /* 10.0d is the Java double-literal spelling — invalid C++ suffix */
        mMaxBadgeNumber = (int) std::pow(10.0, (double) getMaxCharacterCount() - 1) - 1;
    }else{
        mMaxBadgeNumber = getMaxNumber();
    }
    mNumberBadgeTextDirty = true;
}
}/*endof namespace*/
