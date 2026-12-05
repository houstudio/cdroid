/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License
 * as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 *********************************************************************************/
#include <view/tooltippopup.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <core/context.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>

#include <core/rect.h>

namespace cdroid {

/* AOSP anchor dimens (frameworks/base/core/res/res/values/dimens.xml:725-742,
 * stable since the tooltip feature landed in N):
 *   tooltip_precise_anchor_threshold      96dp
 *   tooltip_precise_anchor_extra_offset    8dp
 *   tooltip_y_offset_touch                16dp
 *   tooltip_y_offset_non_touch             0dp
 * The framework res does not carry them yet (they arrive with the View-side
 * tooltip wiring batch); px conversion via the context's density. */
static int tooltipDimenDp(Context* ctx, float dp) {
    return (int) (dp * ctx->getResources().getDisplayMetrics().density + 0.5f);
}

TooltipPopup::TooltipPopup(Context* context)
    : mContext(context), mPopup(context) {
    /* AOSP :43-58 inflates com.android.internal.R.layout.tooltip (a styled
     * TextView). The port builds the equivalent view directly from the
     * framework's material tooltip dims (dimens_material.xml:208-210); the
     * exact style/background hookup lands with the View-wiring batch. */
    mMessageView = new TextView(mContext);
    mContentView = mMessageView;
    const int hPad = mContext->getResources().getDimensionPixelSize(
            internal::R::dimen::tooltip_horizontal_padding_material);
    const int vPad = mContext->getResources().getDimensionPixelSize(
            internal::R::dimen::tooltip_vertical_padding_material);
    mMessageView->setPadding(hPad, vPad, hPad, vPad);

    mPopup.setWidth(ViewGroup::LayoutParams::WRAP_CONTENT);
    mPopup.setHeight(ViewGroup::LayoutParams::WRAP_CONTENT);
    mPopup.setFocusable(false);   // FLAG_NOT_FOCUSABLE (AOSP :56-57)
    mPopup.setTouchable(false);   // FLAG_NOT_TOUCHABLE
    mPopup.setContentView(mContentView);
}

TooltipPopup::~TooltipPopup() {
    hide();
    delete mContentView;
}

/* AOSP :60-72. */
void TooltipPopup::show(View* anchorView, int anchorX, int anchorY, bool fromTouch,
                        const std::string& tooltipText) {
    if (isShowing()) {
        hide();
    }

    mMessageView->setText(tooltipText);

    computePosition(anchorView, anchorX, anchorY, fromTouch, mLayoutParams);

    mPopup.showAtLocation(anchorView, mLayoutParams.gravity, mLayoutParams.x, mLayoutParams.y);
}

/* AOSP :74-82 — wm.removeView becomes the popup's dismiss; the borrowed
 * content view survives it (PopupWindow dismiss leaves a borrowed
 * contentView alive, exactly the reuse AOSP's addView/removeView had). */
void TooltipPopup::hide() {
    if (!isShowing()) {
        return;
    }
    mPopup.dismiss();
}

View* TooltipPopup::getContentView() {
    return mContentView;
}

bool TooltipPopup::isShowing() const {
    /* AOSP :90 tests mContentView.getParent() != null; the popup's window
     * state is the port's equivalent. */
    return mPopup.isShowing();
}

/* AOSP :91-168, verbatim math. */
void TooltipPopup::computePosition(View* anchorView, int anchorX, int anchorY, bool fromTouch,
                                   WindowManager::LayoutParams& outParams) {
    

    const int tooltipPreciseAnchorThreshold = tooltipDimenDp(mContext, 96.f);

    int offsetX;
    if (anchorView->getWidth() >= tooltipPreciseAnchorThreshold) {
        // Wide view. Align the tooltip horizontally to the precise X position.
        offsetX = anchorX;
    } else {
        // Otherwise anchor the tooltip to the view center.
        offsetX = anchorView->getWidth() / 2;
    }

    int offsetBelow;
    int offsetAbove;
    if (anchorView->getHeight() >= tooltipPreciseAnchorThreshold) {
        // Tall view. Align the tooltip vertically to the precise Y position.
        const int offsetExtra = tooltipDimenDp(mContext, 8.f);
        offsetBelow = anchorY + offsetExtra;
        offsetAbove = anchorY - offsetExtra;
    } else {
        // Otherwise anchor the tooltip to the view center.
        offsetBelow = anchorView->getHeight();
        offsetAbove = 0;
    }

    const int tooltipOffset = tooltipDimenDp(mContext, fromTouch ? 16.f : 0.f);

    /* Find the main app window. The popup will be positioned relative to it.
     * AOSP resolves it via WindowManagerGlobal.getWindowView(token); the
     * port's equivalent is the anchor's root view. */
    View* appView = anchorView->getRootView();
    if (appView == nullptr) {
        return;
    }
    appView->getWindowVisibleDisplayFrame(mTmpDisplayFrame);
    appView->getLocationOnScreen(mTmpAppPos);

    anchorView->getLocationOnScreen(mTmpAnchorPos);
    mTmpAnchorPos[0] -= mTmpAppPos[0];
    mTmpAnchorPos[1] -= mTmpAppPos[1];
    // mTmpAnchorPos is now relative to the main app window.

    const int x = mTmpAnchorPos[0] + offsetX - appView->getWidth() / 2;

    const int spec = MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED);
    mContentView->measure(spec, spec);
    const int tooltipHeight = mContentView->getMeasuredHeight();

    const int yAbove = mTmpAnchorPos[1] + offsetAbove - tooltipOffset - tooltipHeight;
    const int yBelow = mTmpAnchorPos[1] + offsetBelow + tooltipOffset;
    int y;
    if (fromTouch) {
        if (yAbove >= 0) {
            y = yAbove;
        } else {
            y = yBelow;
        }
    } else {
        // Use mTmpDisplayFrame.height as the lower boundary instead of
        // appView.getHeight() — tooltips do not look good over the nav bar.
        if (yBelow + tooltipHeight <= mTmpDisplayFrame.height) {
            y = yBelow;
        } else {
            y = yAbove;
        }
    }

    /* AOSP writes outParams.gravity/x/y; the port carries them on the popup
     * window params so show() can feed showAtLocation. */
    outParams.gravity = Gravity::CENTER_HORIZONTAL | Gravity::TOP;
    outParams.x = x;
    outParams.y = y;
}

}//endof namespace cdroid
