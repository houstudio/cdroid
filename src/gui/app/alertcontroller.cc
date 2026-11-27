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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <widget/linearlayout.h>
#include <view/viewstub.h>
#include <app/alertcontroller.h>
#include <app/alertdialog.h>
#include <core/handler.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>

namespace cdroid{
using namespace cdroid::internal;

bool AlertController::shouldCenterSingleButton(Context* context){
    return true;
}

AlertController* AlertController::create(Context* context, Dialog* di, Window* window){
    return new AlertController(context, di, window);
}

AlertController::AlertController(Context* context, Dialog* di, Window* window){
    mContext = context;
    mDialogInterface = di;
    mWindow = window;
    mView   = nullptr;
    mIcon   = nullptr;
    mIconView  = nullptr;
    mTitleView = nullptr;
    mAdapter   = nullptr;
    mMessageView     = nullptr;
    mListView        = nullptr;
    mScrollView      = nullptr;
    mCustomTitleView = nullptr;
    mButtonPositive  = nullptr;
    mButtonNegative  = nullptr;
    mButtonNeutral   = nullptr;
    mViewSpacingTop  = 0;
    mViewSpacingBottom=0;
    mViewSpacingLeft = 0;
    mViewSpacingRight= 0;
    mForceInverseBackground = false;
    mButtonPanelLayoutHint  = AlertDialog::LAYOUT_HINT_NONE;
    // AOSP: obtainStyledAttributes(null, R.styleable.AlertDialog, R.attr.alertDialogStyle, 0).
    auto atts = context->obtainStyledAttributes(nullptr, R::styleable::AlertDialog, R::attr::alertDialogStyle, 0);

    mAlertDialogLayout = atts->getResourceId(R::styleable::AlertDialog_layout, R::layout::alert_dialog);
    mButtonPanelSideLayout = atts->getResourceId(R::styleable::AlertDialog_buttonPanelSideLayout, 0);
    mListLayout = atts->getResourceId(R::styleable::AlertDialog_listLayout, R::layout::select_dialog);

    mMultiChoiceItemLayout = atts->getResourceId(R::styleable::AlertDialog_multiChoiceItemLayout, R::layout::select_dialog_multichoice);
    mSingleChoiceItemLayout = atts->getResourceId(R::styleable::AlertDialog_singleChoiceItemLayout, R::layout::select_dialog_singlechoice);
    mListItemLayout = atts->getResourceId(R::styleable::AlertDialog_listItemLayout, R::layout::select_dialog_item);
    mShowTitle = atts->getBoolean(R::styleable::AlertDialog_showTitle, true);

    //mDialogInterface.OnCancelListener=nullptr;
    /* We use a custom title so never request a window title */
    //window.requestFeature(Window.FEATURE_NO_TITLE);
}

bool AlertController::canTextInput(View* v) {
    if (dynamic_cast<EditText*>(v)){//v->onCheckIsTextEditor()) {
        return true;
    }

    if (dynamic_cast<ViewGroup*>(v)==nullptr) {
        return false;
    }

    ViewGroup* vg = (ViewGroup*)v;
    int i = vg->getChildCount();
    while (i > 0) {
        i--;
        v = vg->getChildAt(i);
        if (canTextInput(v)) {
            return true;
        }
    }
    return false;
}

void AlertController::installContent(AlertParams* params) {
    params->apply(this);
    installContent();
}

void AlertController::installContent() {
    int contentView = selectContentView();
    //mWindow->setContentView(contentView);
    LayoutInflater::from(mContext)->inflate(contentView,mWindow,true);
    setupView();
}

int AlertController::selectContentView() {
    if (mButtonPanelSideLayout == 0) {
        return mAlertDialogLayout;
    }
    if (mButtonPanelLayoutHint == (int)AlertDialog::LAYOUT_HINT_SIDE) {
        return mButtonPanelSideLayout;
    }
    // TODO: use layout hint side for long messages/lists
    return mAlertDialogLayout;

}

void AlertController::setTitle(const std::string& title) {
    mTitle = title;
    if (mTitleView ) {
        mTitleView->setText(title);
    }
}

/**@see AlertDialog.Builder#setCustomTitle(View)*/
void AlertController::setCustomTitle(View* customTitleView) {
    // Same pending-only invariant as setView: setupTitle nulls the field on
    // transfer, so a non-null old value never entered the window tree.
    // Same-pointer guard as setView(View*): re-setting the identical view is
    // a no-op ref change under Java GC, not a transfer of a new object.
    if (mCustomTitleView != customTitleView) delete mCustomTitleView;
    mCustomTitleView = customTitleView;
}

void AlertController::setMessage(const std::string& message) {
    mMessage = message;
    if (mMessageView) {
        mMessageView->setText(message);
    }
}

void AlertController::setView(int layoutResId) {
    // AOSP keeps the previous custom view alive for GC to reclaim. In this
    // port the transfer point (setupCustomContent) nulls mView, so a non-null
    // value here is a view that never reached the window tree — free it.
    delete mView;
    mView = nullptr;
    mViewLayoutResId = layoutResId;
    mViewSpacingSpecified = false;
}


/**
  * Set the view to display in the dialog.
 */
void AlertController::setView(View* view) {
    // Same-pointer guard: AOSP apps legitimately setView the SAME view twice
    // (deskclock LabelDialogFragment does builder.setView(box) then
    // dialog.setView(box, padding,...) — one object, two calls). Java's GC
    // semantics make the second call a no-op ref change; the pending-owning
    // delete below must not free what is being handed back in (the crash:
    // second setView deleted the first's pointer, re-hung it dangling, and
    // show()'s addView aborted with "child already has a parent").
    if (mView != view) delete mView;  // see setView(int): non-null means still pending
    mView = view;
    mViewLayoutResId = 0;
    mViewSpacingSpecified = false;
}

void AlertController::setView(View* view, int viewSpacingLeft, int viewSpacingTop, int viewSpacingRight,int viewSpacingBottom){
    if (mView != view) delete mView;  // same-pointer guard: see setView(View*)
    mView = view;
    mViewLayoutResId = 0;
    mViewSpacingSpecified = true;
    mViewSpacingLeft = viewSpacingLeft;
    mViewSpacingTop = viewSpacingTop;
    mViewSpacingRight = viewSpacingRight;
    mViewSpacingBottom = viewSpacingBottom;
}

void AlertController::setButtonPanelLayoutHint(int hint) {
    mButtonPanelLayoutHint = hint;
}

void AlertController::setButton(int whichButton,const std::string&text,const DialogInterface::OnClickListener& listener){
    switch (whichButton) {

    case DialogInterface::BUTTON_POSITIVE:
         mButtonPositiveText = text;
         mButtonPositiveListener = std::bind(&AlertController::onButtonClick,this,listener,std::placeholders::_1);
         break;

    case DialogInterface::BUTTON_NEGATIVE:
         mButtonNegativeText = text;
         mButtonNegativeListener = std::bind(&AlertController::onButtonClick,this,listener,std::placeholders::_1);
         break;

    case DialogInterface::BUTTON_NEUTRAL:
         mButtonNeutralText = text;
         mButtonNeutralListener = std::bind(&AlertController::onButtonClick,this,listener,std::placeholders::_1);
         break;

    default: LOGE("Button %d does not exist",whichButton);
    }
}

void AlertController::setIcon(int resId){
    mIcon = nullptr;
    mIconId = resId;

    if (mIconView != nullptr) {
        if (resId) {
            mIconView->setVisibility(View::VISIBLE);
            mIconView->setImageResource(mIconId);
        } else {
            mIconView->setVisibility(View::GONE);
        }
    }
}

void AlertController::setIcon(Drawable* icon) {
    mIcon = icon;
    mIconId = 0;

    if (mIconView != nullptr) {
        if (icon != nullptr) {
            mIconView->setVisibility(View::VISIBLE);
            mIconView->setImageDrawable(icon);
        } else {
            mIconView->setVisibility(View::GONE);
        }
    }
}

// AOSP: resolve the theme attribute (R.attr.dialogIcon etc.) to its icon res id.
int AlertController::getIconAttributeResId(int attrId){
    static const uint32_t kAttr[] = { (uint32_t)attrId, 0 };
    auto ta = mContext->obtainStyledAttributes(kAttr);
    return ta->getResourceId(0, 0);
}

void AlertController::setInverseBackgroundForced(bool forceInverseBackground){
}

ListView* AlertController::getListView() {
    return mListView;
}

Button* AlertController::getButton(int whichButton) {
    switch (whichButton) {
    case DialogInterface::BUTTON_POSITIVE: return mButtonPositive;
    case DialogInterface::BUTTON_NEGATIVE: return mButtonNegative;
    case DialogInterface::BUTTON_NEUTRAL:  return mButtonNeutral;
    default:   return nullptr;
    }
}

bool AlertController::onKeyDown(int keyCode, KeyEvent& event){
    return mScrollView && mScrollView->executeKeyEvent(event);
}

bool AlertController::onKeyUp(int keyCode, KeyEvent& event){
    return mScrollView && mScrollView->executeKeyEvent(event);
}

ViewGroup* AlertController::resolvePanel(View* customPanel,View* defaultPanel){
    // AOSP AlertController.resolvePanel: panels in the material alert layout are
    // ViewStubs (button bar / title) that must be inflated here before use.
    if(customPanel==nullptr){
        // Inflate the default panel, if needed.
        if(auto* stub = dynamic_cast<ViewStub*>(defaultPanel)){
            defaultPanel = stub->inflate();
            /* AOSP relies on GC to reclaim the replaced stub; the port owns
             * it — delete it here, like the default-panel branch below. */
            delete stub;
        }
        return (ViewGroup*)defaultPanel;
    }
    if(defaultPanel){
        ViewGroup*parent=defaultPanel->getParent();
        if(parent){
            parent->removeView(defaultPanel);
            mWindow->removeSendWindowContentChangedCallback();  // same flush rule
            delete defaultPanel;  // AOSP relies on GC for the replaced default panel
        }
    }
    // Inflate the custom panel, if needed.
    if(auto* stub = dynamic_cast<ViewStub*>(customPanel)){
        customPanel = stub->inflate();
        /* AOSP relies on GC for the replaced stub; the port owns it. This is
         * the deskclock TimePicker path — one stub leaked per dialog open
         * (vg rounds: 5-6 blocks of ~6.4KB each). */
        delete stub;
    }
    return (ViewGroup*)customPanel;
}

void AlertController::setupView() {
    View* parentPanel = mWindow->findViewById(R::id::parentPanel);
    View* defaultTopPanel = parentPanel->findViewById(R::id::topPanel);
    View* defaultContentPanel= parentPanel->findViewById(R::id::contentPanel);
    View* defaultButtonPanel = parentPanel->findViewById(R::id::buttonPanel);

    // Install custom content before setting up the title or buttons so
    // that we can handle panel overrides.
    ViewGroup* customPanel = (ViewGroup*) parentPanel->findViewById(R::id::customPanel);
    setupCustomContent(customPanel);

    View* customTopPanel    = customPanel->findViewById(R::id::topPanel);
    View* customContentPanel= customPanel->findViewById(R::id::contentPanel);
    View* customButtonPanel = customPanel->findViewById(R::id::buttonPanel);

    // Resolve the correct panels and remove the defaults, if needed.
    ViewGroup* topPanel    = resolvePanel(customTopPanel , defaultTopPanel);
    ViewGroup* contentPanel= resolvePanel(customContentPanel, defaultContentPanel);
    ViewGroup* buttonPanel = resolvePanel(customButtonPanel , defaultButtonPanel);

    setupContent(contentPanel);
    setupButtons(buttonPanel);
    setupTitle(topPanel);

    const bool hasCustomPanel = customPanel && customPanel->getVisibility()!= View::GONE;
    const bool hasTopPanel    = topPanel    && topPanel->getVisibility()   != View::GONE;
    const bool hasButtonPanel = buttonPanel && buttonPanel->getVisibility()!= View::GONE;

    // Only display the text spacer if we don't have buttons.
    if (!hasButtonPanel) {
        if (contentPanel != nullptr) {
            View* spacer = contentPanel->findViewById(R::id::textSpacerNoButtons);
            if (spacer != nullptr) {
                spacer->setVisibility(View::VISIBLE);
            }
        }
        //mWindow->setCloseOnTouchOutsideIfNotSet(true);
    }

    if (hasTopPanel) {
        // Only clip scrolling content to padding if we have a title.
        if (mScrollView != nullptr) {
            mScrollView->setClipToPadding(true);
        }

        // Only show the divider if we have a title.
        View* divider = nullptr;
        if (mMessage.size() || mListView != nullptr || hasCustomPanel) {
            if (!hasCustomPanel) {
                divider = topPanel->findViewById(R::id::titleDividerNoCustom);
            }
            if (divider == nullptr) {
                divider = topPanel->findViewById(R::id::titleDivider);
            }

        } else {
            divider = topPanel->findViewById(R::id::titleDividerTop);
        }

        if (divider != nullptr) {
            divider->setVisibility(View::VISIBLE);
        }
    } else {
        if (contentPanel != nullptr) {
            View* spacer = contentPanel->findViewById(R::id::textSpacerNoTitle);
            if (spacer != nullptr) {
                spacer->setVisibility(View::VISIBLE);
            }
        }
    }

    if (dynamic_cast<ListView*>(mListView)) {
        //((ListView*)mListView)->setHasDecor(hasTopPanel, hasButtonPanel);
    }

    // Update scroll indicators as needed.
    if (!hasCustomPanel) {
        View* content = mListView != nullptr ? (View*)mListView : (View*)mScrollView;
        if (content != nullptr) {
            int indicators = (hasTopPanel ? View::SCROLL_INDICATOR_TOP : 0)
                    | (hasButtonPanel ? View::SCROLL_INDICATOR_BOTTOM : 0);
            content->setScrollIndicators(indicators,View::SCROLL_INDICATOR_TOP | View::SCROLL_INDICATOR_BOTTOM);
        }
    }

    // AOSP: obtainStyledAttributes(null, R.styleable.AlertDialog, R.attr.alertDialogStyle, 0).
    auto atts = mContext->obtainStyledAttributes(nullptr, R::styleable::AlertDialog, R::attr::alertDialogStyle, 0);
    setBackground(atts.get(), topPanel, contentPanel, customPanel, buttonPanel,
            hasTopPanel, hasCustomPanel, hasButtonPanel);
}

void AlertController::setupCustomContent(ViewGroup* customPanel){
    View* customView=nullptr;
    if (mView != nullptr) {
        customView = mView;
    } else if (mViewLayoutResId != 0) {
        LayoutInflater* inflater = LayoutInflater::from(mContext);
        customView = inflater->inflate(mViewLayoutResId,customPanel,false);
    } 
    bool hasCustomView = customView != nullptr;
    if (!hasCustomView || !canTextInput(customView)) {
        //mWindow->setFlags(WindowManager::LayoutParams::FLAG_ALT_FOCUSABLE_IM,WindowManager::LayoutParams::FLAG_ALT_FOCUSABLE_IM);
    }

    if (hasCustomView) {
        FrameLayout* custom = (FrameLayout*) mWindow->findViewById(R::id::custom);
        /* FrameLayout container: a plain LayoutParams would be converted
         * (clone installed, this original left caller-owned = leaked 24B per
         * dialog). Pass the accepted type — the params ride the view. */
        custom->addView(customView, new FrameLayout::LayoutParams(
                LayoutParams::MATCH_PARENT, LayoutParams::MATCH_PARENT));
        // Transferred: from here the window's content tree owns customView
        // (AOSP keeps mView pointing at the installed view and lets GC sort
        // it out; nulling here makes "pending" observable for the dtor).
        mView = nullptr;

        if (mViewSpacingSpecified) {
            custom->setPadding(mViewSpacingLeft, mViewSpacingTop, mViewSpacingRight, mViewSpacingBottom);
        }

        if (mListView != nullptr) {
            ((LinearLayout::LayoutParams*) customPanel->getLayoutParams())->weight = 0;
        }
    } else {
        customPanel->setVisibility(View::GONE);
    }
}

void AlertController::setupTitle(ViewGroup* topPanel) {
    if (mCustomTitleView && mShowTitle) {
        // Add the custom title view directly to the topPanel layout
        LayoutParams* lp = new LayoutParams(LayoutParams::MATCH_PARENT, LayoutParams::WRAP_CONTENT);

        topPanel->addView(mCustomTitleView, 0, lp);
        // addViewInner no longer frees a converted-away params (the
        // consumptive delete was removed - reviewer 56); when the host
        // generated its own copy (LinearLayout rejects a plain LayoutParams)
        // this lp is unreferenced - free it here (AOSP relies on GC).
        if (mCustomTitleView->getLayoutParams() != lp) {
            delete lp;
        }
        // Transferred: the topPanel tree owns the custom title from here
        // (see the pending note in setupCustomContent).
        mCustomTitleView = nullptr;

            // Hide the title template
        View* titleTemplate = mWindow->findViewById(R::id::title_template);
            titleTemplate->setVisibility(View::GONE);
    } else {
        mIconView = (ImageView*) mWindow->findViewById(R::id::icon);

        const bool hasTextTitle = mTitle.length();//!TextUtils.isEmpty(mTitle);
        if (hasTextTitle && mShowTitle) {
            // Display the title if a title is supplied, else hide it.
            mTitleView = (TextView*) mWindow->findViewById(R::id::alertTitle);
            mTitleView->setText(mTitle);

            // Do this last so that if the user has supplied any icons we
            // use them instead of the default ones. If the user has
            // specified 0 then make it disappear.
            if (mIconId != 0) {
                 mIconView->setImageResource(mIconId);
            } else if (mIcon) {
                 // Ownership contract (AOSP shares via GC): the ImageView owns
                 // what it displays — ~AlertController never frees mIcon, and
                 // callers must not free a drawable after setIcon hands it
                 // here. The install happens once (mIconView is created with
                 // the dialog's window).
                 mIconView->setImageDrawable(mIcon);
            } else {
                // Apply the padding from the icon to ensure the title is
                // aligned correctly.
                mTitleView->setPadding(mIconView->getPaddingLeft(), mIconView->getPaddingTop(),
                            mIconView->getPaddingRight(), mIconView->getPaddingBottom());
                mIconView->setVisibility(View::GONE);
            }
        } else {
            // Hide the title template
            View* titleTemplate = mWindow->findViewById(R::id::title_template);
            titleTemplate->setVisibility(View::GONE);
            mIconView->setVisibility(View::GONE);
            topPanel->setVisibility(View::GONE);
        }
    }
}

void AlertController::setupContent(ViewGroup* contentPanel){
    mScrollView = (ScrollView*) contentPanel->findViewById(R::id::scrollView);
    mScrollView->setFocusable(false);

    // Special case for users that only want to display a String
    mMessageView = (TextView*) contentPanel->findViewById(R::id::message);
    if (mMessageView == nullptr) {
        return;
    }

    if (mMessage.length()) {
        mMessageView->setText(mMessage);
    } else {
        mMessageView->setVisibility(View::GONE);
        mScrollView->removeView(mMessageView);
        mWindow->removeSendWindowContentChangedCallback();  // same flush rule
        delete mMessageView;    // AOSP relies on GC after the detach
        mMessageView = nullptr;

        if (mListView != nullptr) {
            ViewGroup* scrollParent = (ViewGroup*) mScrollView->getParent();
            const int childIndex = scrollParent->indexOfChild(mScrollView);
            scrollParent->removeViewAt(childIndex);
            delete mScrollView; // AOSP relies on GC; frees the detached subtree
            mScrollView = nullptr;
            mListView->setMinimumHeight(200);
            // The panel type is theme-dependent (material contentPanel is a
            // FrameLayout, the classic variant a LinearLayout) — follow the
            // setupTitle contract: if the host generated its own copy this lp
            // is unreferenced, free it here (AOSP relies on GC).
            LayoutParams* lp = new LayoutParams(LayoutParams::MATCH_PARENT,
                                                LayoutParams::MATCH_PARENT);
            scrollParent->addView(mListView, childIndex, lp);
            if (mListView->getLayoutParams() != lp) {
                delete lp;
            }
            //scrollParent->requestLayout();
        } else {
            contentPanel->setVisibility(View::GONE);
        }
    }
}

void AlertController::onButtonClick(DialogInterface::OnClickListener listener,View&v){
    switch (v.getId()) {
    case R::id::button1: if(listener)listener(*mDialogInterface,DialogInterface::BUTTON_POSITIVE) ; break;
    case R::id::button2: if(listener)listener(*mDialogInterface,DialogInterface::BUTTON_NEGATIVE) ; break;
    case R::id::button3: if(listener)listener(*mDialogInterface,DialogInterface::BUTTON_NEUTRAL)  ; break;
    default :break;
    }
    // AOSP mButtonHandler (AlertController.java:134) posts MSG_DISMISS_DIALOG after the
    // click listener ran: "Post a message so we dismiss after the above handlers are
    // executed". The posted dismiss keeps the window teardown (Window::close runs
    // removeWindow inline) off the button's click dispatch stack. Dialog::dismiss is
    // mShowing-guarded, so a listener that already dismissed makes this a no-op.
    // Standalone heap Handler, NOT View::post — mirrors Window::finishClose: the dialog's
    // teardown purges view queues that would drop this very post.
    Handler* handler = new Handler();
    Dialog* dialog = mDialogInterface;
    handler->post([handler, dialog](){
        dialog->dismiss();
        delete handler;
    });
}

void AlertController::setupButtons(cdroid::ViewGroup*buttonPanel){
    constexpr int BIT_BUTTON_POSITIVE = 1;
    constexpr int BIT_BUTTON_NEGATIVE = 2;
    constexpr int BIT_BUTTON_NEUTRAL = 4;
    int whichButtons = 0;
    mButtonPositive = (Button*) buttonPanel->findViewById(R::id::button1);
    mButtonPositive->setOnClickListener(mButtonPositiveListener);

    if (mButtonPositiveText.empty()) {
        mButtonPositive->setVisibility(View::GONE);
    } else {
        mButtonPositive->setText(mButtonPositiveText);
        mButtonPositive->setVisibility(View::VISIBLE);
        whichButtons = whichButtons | BIT_BUTTON_POSITIVE;
    }

    mButtonNegative = (Button*) buttonPanel->findViewById(R::id::button2);
    mButtonNegative->setOnClickListener(mButtonNegativeListener);
    if (mButtonNegativeText.empty()) {
        mButtonNegative->setVisibility(View::GONE);
    } else {
        mButtonNegative->setText(mButtonNegativeText);
        mButtonNegative->setVisibility(View::VISIBLE);
        whichButtons = whichButtons | BIT_BUTTON_NEGATIVE;
    }

    mButtonNeutral = (Button*) buttonPanel->findViewById(R::id::button3);
    mButtonNeutral->setOnClickListener(mButtonNeutralListener);
    if (mButtonNeutralText.empty()) {
        mButtonNeutral->setVisibility(View::GONE);
    } else {
        mButtonNeutral->setText(mButtonNeutralText);
        mButtonNeutral->setVisibility(View::VISIBLE);
        whichButtons = whichButtons | BIT_BUTTON_NEUTRAL;
    }

    LOGD("Positive=%p:%s Negative:%p:%s Neutral:%p:%s whichButtons=%d",mButtonPositive,mButtonPositiveText.c_str(),
         mButtonNegative,mButtonNegativeText.c_str(), mButtonNeutral,mButtonNeutralText.c_str(),whichButtons);
    if (shouldCenterSingleButton(mContext)) {
        /* If we only have 1 button it should be centered on the layout and
         * expand to fill 50% of the available space.*/
        if (whichButtons == BIT_BUTTON_POSITIVE) {
            centerButton(mButtonPositive);
        } else if (whichButtons == BIT_BUTTON_NEGATIVE) {
            centerButton(mButtonNegative);
        } else if (whichButtons == BIT_BUTTON_NEUTRAL) {
            centerButton(mButtonNeutral);
        }
    }

    if (0==whichButtons) {//no buttons
        buttonPanel->setVisibility(View::GONE);
    }
}

void AlertController::centerButton(Button* button) {
    LinearLayout::LayoutParams* params = (LinearLayout::LayoutParams*) button->getLayoutParams();
    params->gravity = Gravity::CENTER_HORIZONTAL;
    params->weight = 0.5f;
    button->setLayoutParams(params);
    View* leftSpacer = mWindow->findViewById(R::id::leftSpacer);
    if (leftSpacer) {
        leftSpacer->setVisibility(View::VISIBLE);
    }
    View* rightSpacer = mWindow->findViewById(R::id::rightSpacer);
    if (rightSpacer) {
        rightSpacer->setVisibility(View::VISIBLE);
    }
}

void AlertController::setBackground(TypedArray* a,View* topPanel, View* contentPanel, View* customPanel,
    View* buttonPanel, bool hasTitle, bool hasCustomView, bool hasButtons){
    int fullDark = 0;
    int topDark = 0;
    int centerDark = 0;
    int bottomDark = 0;
    int fullBright = 0;
    int topBright = 0;
    int centerBright = 0;
    int bottomBright = 0;
    int bottomMedium = 0;

    // If the needsDefaultBackgrounds attribute is set, we know we're
    // inheriting from a framework style.
    bool needsDefaultBackgrounds = a->getBoolean(R::styleable::AlertDialog_needsDefaultBackgrounds, true);
    if (needsDefaultBackgrounds) {
        fullDark = R::drawable::popup_full_dark;
        topDark = R::drawable::popup_top_dark;
        centerDark = R::drawable::popup_center_dark;
        bottomDark = R::drawable::popup_bottom_dark;
        fullBright = R::drawable::popup_full_bright;
        topBright = R::drawable::popup_top_bright;
        centerBright = R::drawable::popup_center_bright;
        bottomBright = R::drawable::popup_bottom_bright;
        bottomMedium = R::drawable::popup_bottom_medium;
    }

    topBright = a->getResourceId(R::styleable::AlertDialog_topBright, topBright);
    topDark   = a->getResourceId(R::styleable::AlertDialog_topDark, topDark);
    centerBright = a->getResourceId(R::styleable::AlertDialog_centerBright, centerBright);
    centerDark   = a->getResourceId(R::styleable::AlertDialog_centerDark, centerDark);

    /* We now set the background of all of the sections of the alert.
     * First collect together each section that is being displayed along
     * with whether it is on a light or dark background, then run through
     * them setting their backgrounds.  This is complicated because we need
     * to correctly use the full, top, middle, and bottom graphics depending
     * on how many views they are and where they appear.
     */

    View* views[4]={nullptr};
    bool light[4]={false};
    View* lastView = nullptr;
    bool lastLight = false;

    int pos = 0;
    if (hasTitle) {
        views[pos] = topPanel;
        light[pos] = false;
        pos++;
    }

    /* The contentPanel displays either a custom text message or
     * a ListView. If it's text we should use the dark background
     * for ListView we should use the light background. If neither
     * are there the contentPanel will be hidden so set it as null.
     */
    views[pos] = contentPanel->getVisibility() == View::GONE ? nullptr : contentPanel;
    light[pos] = mListView != nullptr;
    pos++;

    if (hasCustomView) {
        views[pos] = customPanel;
        light[pos] = mForceInverseBackground;
        pos++;
    }

    if (hasButtons) {
        views[pos] = buttonPanel;
        light[pos] = true;
    }

    bool setView = false;
    for (pos = 0; pos < 4; pos++) {
        View* v = views[pos];
        if (v == nullptr) continue;

        if (lastView) {
            if (!setView) {
                lastView->setBackgroundResource(lastLight ? topBright : topDark);
            } else {
                lastView->setBackgroundResource(lastLight ? centerBright : centerDark);
            }
            setView = true;
        }

        lastView = v;
        lastLight = light[pos];
    }

    if (lastView) {
        if (setView) {
            bottomBright = a->getResourceId(R::styleable::AlertDialog_bottomBright, bottomBright);
            bottomMedium = a->getResourceId(R::styleable::AlertDialog_bottomMedium, bottomMedium);
            bottomDark   = a->getResourceId(R::styleable::AlertDialog_bottomDark, bottomDark);

            // ListViews will use the Bright background, but buttons use the
            // Medium background.
            lastView->setBackgroundResource(
                    lastLight ? (hasButtons ? bottomMedium : bottomBright) : bottomDark);
        } else {
            fullBright = a->getResourceId(R::styleable::AlertDialog_fullBright, fullBright);
            fullDark   = a->getResourceId(R::styleable::AlertDialog_fullDark, fullDark);

            lastView->setBackgroundResource(lastLight ? fullBright : fullDark);
        }
    }

    if (mListView && mAdapter ) {
        mListView->setAdapter(mAdapter);
        mAdapter->notifyDataSetChanged();
        if (mCheckedItem > -1) {
            mListView->setItemChecked(mCheckedItem, true);
            mListView->setSelectionFromTop(mCheckedItem,
                    a->getDimensionPixelSize(R::styleable::AlertDialog_selectionScrollOffset, 0));
        }
    }
}


AlertController::~AlertController() {
    // The adapter's lifetime vs. the window's view tree is arbitrated by
    // ~AlertDialog (window teardown happens there, before this runs), so this
    // destructor must not touch mListView — on the dismiss path the tree is
    // already deleted and the pointer is dangling.
    if (mOwnsAdapter) delete mAdapter;  // AOSP relies on GC for the list adapter

    // AOSP lets GC reclaim the pending custom view/title of a dialog that was
    // constructed but never shown: installContent only runs from onCreate,
    // i.e. at show time (AlertDialog.java:436-439), so an unshown dialog's
    // setView payload stays unreferenced by any tree. The transfer points
    // (setupCustomContent / setupTitle) null these fields, so anything still
    // set here never left the controller — free it now. After a real show the
    // fields are null and the window's tree teardown (see ~AlertDialog) owns
    // the installed views; deleting them there would be a double-free.
    delete mView;
    delete mCustomTitleView;
}

void AlertController::unbindListAdapter() {
    // Runs synchronously inside dismissDialog() (via AlertDialog::onStop),
    // while the window and its view tree are unquestionably alive: the
    // ListView drops the adapter reference here, so the window's later posted
    // teardown cannot reach through mAdapter after ~AlertController freed it
    // (AbsListView::onDetachedFromWindow unregisters its DataSetObserver).
    if (mListView != nullptr && mAdapter != nullptr) {
        mListView->setAdapter(nullptr);
    }
}

AlertController::AlertParams::AlertParams(Context*context){
    mContext = context;
    mCancelable = true;
    mIsMultiChoice  = false;
    mIsSingleChoice = false;
    mIcon    = nullptr;
    mView    = nullptr;
    mAdapter = nullptr;
    mCursor  = nullptr;
    mCustomTitleView= nullptr;
    mForceInverseBackground = false;
    mInflater= LayoutInflater::from(mContext);
    LOGD("%p",this);
}

AlertController::AlertParams::~AlertParams(){
    if (mOwnsContext) delete mContext;
}

void AlertController::AlertParams::apply(AlertController* dialog){
    if (mCustomTitleView) {
        dialog->setCustomTitle(mCustomTitleView);
    } else {
        if (mTitle.length())dialog->setTitle(mTitle);
        if (mIcon) dialog->setIcon(mIcon);
        if (mIconId != 0)dialog->setIcon(mIconId);
        
        if (mIconAttrId != 0)
            dialog->setIcon(dialog->getIconAttributeResId(mIconAttrId));
        if (mMessage.length())dialog->setMessage(mMessage);
            
        if (mPositiveButtonText.length()) 
            dialog->setButton(DialogInterface::BUTTON_POSITIVE, mPositiveButtonText,
                    mPositiveButtonListener);
        }
        if (mNegativeButtonText.length()) {
            dialog->setButton(DialogInterface::BUTTON_NEGATIVE, mNegativeButtonText,
                    mNegativeButtonListener);
        }
        if (mNeutralButtonText.length()) {
            dialog->setButton(DialogInterface::BUTTON_NEUTRAL, mNeutralButtonText,
                    mNeutralButtonListener);
        }
        if (mForceInverseBackground) {
            dialog->setInverseBackgroundForced(true);
        }
        // For a list, the client can either supply an array of items or an
        // adapter or a cursor
        if (mItems.size() || mCursor || mAdapter) {
            createListView(dialog);
        }
        if (mView) {
            if (mViewSpacingSpecified) {
                dialog->setView(mView, mViewSpacingLeft, mViewSpacingTop, mViewSpacingRight,
                         mViewSpacingBottom);
            } else {
                dialog->setView(mView);
            }
        } else if (mViewLayoutResId != 0) {
            dialog->setView(mViewLayoutResId);
        }
}

class AlertListAdapter:public ArrayAdapter<std::string>{
private:
    AlertController::AlertParams*mParams;
    ListView*LV;
    int mLayoutResource;
public:
    AlertListAdapter(Context*ctx,int resource,int field)
       :ArrayAdapter<std::string>::ArrayAdapter(ctx,0,field),mParams(nullptr),LV(nullptr),mLayoutResource(resource){
    }
    void setParams(AlertController::AlertParams*param,ListView*lv){
        mParams=param;
        LV=lv;
    }
    View*getView(int position, View* convertView, ViewGroup* parent)override{
        if(convertView==nullptr){
            convertView=LayoutInflater::from(mContext)->inflate(mLayoutResource,nullptr,false);
        }
        if ( (position<mParams->mCheckedItems.size()) && mParams->mCheckedItems[position]){
            LV->setItemChecked(position, true);
        }
        TextView*tv=(TextView*)convertView->findViewById(mFieldId);
        if(tv)tv->setText(getItemAt(position));
        return convertView;
    }
};

void AlertController::AlertParams::createListView(AlertController* dialog){
    RecycleListView* listView =(RecycleListView*)LayoutInflater::from(mContext)->inflate(dialog->mListLayout, nullptr,false);
    ListAdapter* adapter;

    if (mIsMultiChoice) {
        if (mCursor == nullptr) {
            AlertListAdapter*alertadapter = new AlertListAdapter(mContext, dialog->mMultiChoiceItemLayout, R::id::text1);
            dialog->mOwnsAdapter = true;
            alertadapter->setParams(this,listView);
            alertadapter->addAll(mItems);
            adapter=alertadapter; 
        } else {
             /*adapter = new CursorAdapter(mContext, mCursor, false) {
                 int mLabelIndex;
                 int mIsCheckedIndex;
                 {
                      Cursor cursor = getCursor();
                      mLabelIndex = cursor.getColumnIndexOrThrow(mLabelColumn);
                      mIsCheckedIndex = cursor.getColumnIndexOrThrow(mIsCheckedColumn);
                 }
                 void bindView(View view, Context context, Cursor cursor) {
                      CheckedTextView text = (CheckedTextView) view->findViewById(R::id::text1);
                      text.setText(cursor.getString(mLabelIndex));
                      listView.setItemChecked(cursor.getPosition(), cursor.getInt(mIsCheckedIndex) == 1);
                 }
                 View* newView(Context context, Cursor cursor, ViewGroup parent) {
                     return mInflater.inflate(dialog.mMultiChoiceItemLayout,parent, false);
                 }
             };*/
        }
    } else {
        const int layout=mIsSingleChoice?dialog->mSingleChoiceItemLayout:dialog->mListItemLayout;

        if (mCursor) {
            //adapter = new SimpleCursorAdapter(mContext, layout, mCursor,
            //        new String[] { mLabelColumn }, new int[] { R::id::text1 });
        } else if (mAdapter != nullptr) {
            adapter = mAdapter;
        } else {
            AlertListAdapter*alertadapter =new AlertListAdapter(mContext, layout, R::id::text1);
            dialog->mOwnsAdapter = true;
            alertadapter->setParams(this,listView);
            alertadapter->addAll(mItems);
            adapter = alertadapter;
        }
    }

    if (mOnPrepareListViewListener) mOnPrepareListViewListener(*listView);

    /* Don't directly set the adapter on the ListView as we might
     * want to add a footer to the ListView later.*/
    dialog->mAdapter = adapter;
    dialog->mCheckedItem = mCheckedItem;

    AlertDialog* IDlg = (AlertDialog*)dialog->mDialogInterface;
    if (mOnClickListener) {
        listView->setOnItemClickListener([this,IDlg](AdapterView& parent, View& v, int position, long id) {
            mOnClickListener(*IDlg, position);
            if (!mIsSingleChoice) {
                IDlg->dismiss();
            }
        });
    } else if (mOnCheckboxClickListener) {
        listView->setOnItemClickListener([this,IDlg](AdapterView& parent, View& v, int position, long id) {
	    AbsListView*listView=dynamic_cast<AbsListView*>(&parent);
            if (mCheckedItems.size()) {
                mCheckedItems[position] = listView->isItemChecked(position);
            }
            mOnCheckboxClickListener(*IDlg, position, listView->isItemChecked(position));
        });
    }

    // Attach a given OnItemSelectedListener to the ListView
    if (mOnItemSelectedListener.onItemSelected||mOnItemSelectedListener.onNothingSelected)
        listView->setOnItemSelectedListener(mOnItemSelectedListener);

    if (mIsSingleChoice) {
        listView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    } else if (mIsMultiChoice) {
        listView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    }
    listView->mRecycleOnMeasure = mRecycleOnMeasure;
    dialog->mListView = listView;
}

/////////////////////////////////////////////////////////////////////////////////
typedef AlertController::RecycleListView RecycleListView;
DECLARE_WIDGET2(RecycleListView, "androidx.appcompat.app.AlertController$RecycleListView");

bool AlertController::RecycleListView::recycleOnMeasure() {
    return mRecycleOnMeasure;
}

AlertController::RecycleListView::RecycleListView(Context* context,const AttributeSet* attrs)
    :ListView(context, attrs){
    // AOSP: obtainStyledAttributes(attrs, R.styleable.RecycleListView) — the
    // padding attrs carry no generated styleable; resolve them by attr id directly.
    static const uint32_t RECYCLE_LIST_VIEW_ATTRS[] = {
        (uint32_t)R::attr::paddingBottomNoButtons, (uint32_t)R::attr::paddingTopNoTitle, 0 };
    auto ta = context->obtainStyledAttributes(attrs, RECYCLE_LIST_VIEW_ATTRS);
    mPaddingBottomNoButtons = ta->getDimensionPixelOffset(0, -1);
    mPaddingTopNoTitle = ta->getDimensionPixelOffset(1, -1);
}

void AlertController::RecycleListView::setHasDecor(bool hasTitle, bool hasButtons) {
    if (!hasButtons || !hasTitle) {
        const int paddingLeft = getPaddingLeft();
        const int paddingTop = hasTitle ? getPaddingTop() : mPaddingTopNoTitle;
        const int paddingRight = getPaddingRight();
        const int paddingBottom = hasButtons ? getPaddingBottom() : mPaddingBottomNoButtons;
        setPadding(paddingLeft, paddingTop, paddingRight, paddingBottom);
    }
}
}//namespace

