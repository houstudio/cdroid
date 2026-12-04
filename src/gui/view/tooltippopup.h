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
#ifndef __TOOLTIPPOPUP_H__
#define __TOOLTIPPOPUP_H__
#include <core/cdroidefs.h>
#include <widget/popupwindow.h>
#include <widget/textview.h>
#include <core/rect.h>

namespace cdroid {

/* AOSP com.android.internal.view.TooltipPopup (TooltipPopup.java, android-36
 * reviewed: 170 lines). Standalone tooltip bubble; the View-side triggers
 * (View.setTooltipText / long-press / hover dispatch) are deliberately NOT
 * wired in this port yet — construct and show()/hide() directly.
 *
 * Vehicle note: AOSP attaches the content with WindowManager.addView in a
 * TYPE_APPLICATION_ABOVE_SUB_PANEL window; the port's equivalent floating
 * window is PopupWindow (NOT_FOCUSABLE | NOT_TOUCHABLE), same as the rest of
 * the port's above-app surfaces. */
class CDROID_PUBLIC_API TooltipPopup {
public:
    explicit TooltipPopup(Context* context);
    ~TooltipPopup();

    /* AOSP :60-72. */
    void show(View* anchorView, int anchorX, int anchorY, bool fromTouch,
              const std::string& tooltipText);
    /* AOSP :74-82. */
    void hide();
    View* getContentView();
    bool isShowing() const;

private:
    /* AOSP :91-168 — anchor math, verbatim. */
    void computePosition(View* anchorView, int anchorX, int anchorY, bool fromTouch,
                         WindowManager::LayoutParams& outParams);

    Context* mContext;      // borrowed (AOSP final field)
    View* mContentView;     // owned here, borrowed into the popup per show
    TextView* mMessageView; // alias into mContentView
    PopupWindow mPopup;

    WindowManager::LayoutParams mLayoutParams;   // AOSP :40

    Rect mTmpDisplayFrame;
    int mTmpAnchorPos[2];
    int mTmpAppPos[2];
};

} //endof namespace cdroid

#endif//__TOOLTIPPOPUP_H__
