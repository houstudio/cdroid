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
#include <text/textutils.h>
#include <widget/candidateview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
using namespace cdroid::internal;
namespace cdroid{

DECLARE_WIDGET(CandidateView)

CandidateView::CandidateView(Context*ctx)
    :CandidateView(ctx,nullptr){}

CandidateView::CandidateView(Context*ctx,const AttributeSet* atts)
    :CandidateView(ctx,atts,R::attr::textViewStyle){}

CandidateView::CandidateView(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr):View(ctx,pAttrs, defStyleAttr){
    /* Styled exactly like a TextView: textSize/textColor are the TextView-
     * family attrs resolved against the theme's textViewStyle default style
     * (View(Context, attrs, android.R.attr.textViewStyle) parity), so a
     * theme reskins this view with the stock TextView knobs. The explicit
     * layout values (the IME chrome) always win over the theme defaults. */
    static const uint32_t tvAttrs[] = {
        (uint32_t)R::attr::textSize, (uint32_t)R::attr::textColor, 0,
    };
    auto tv = ctx->obtainStyledAttributes(pAttrs, tvAttrs, defStyleAttr, 0);
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::CandidateView);
    mSelectionHighlight = mContext->getDrawable(R::drawable::list_selector_background);
    setBackgroundColor(ta->getColor(R::styleable::CandidateView_candidate_background, 0));
    mColorNormal = ta->getColor(R::styleable::CandidateView_candidate_normal, tv->getColor(1, 0));
    mColorRecommended = ta->getColor(R::styleable::CandidateView_candidate_recommand, tv->getColor(1, 0));
    mColorOther = ta->getColor(R::styleable::CandidateView_candidate_other, tv->getColor(1, 0));
    /* Two-state cell backgrounds ride the framework theme attrs
     * (colorControlHighlight / colorControlActivated), so a theme reskins
     * both states; the fallbacks are dark-strip-friendly constants. A bare 0
     * fallback would render cells/text fully TRANSPARENT (0 = alpha 0), the
     * "one visible candidate" trap. */
    static const uint32_t cellAttrs[] = {
        (uint32_t)R::attr::colorControlHighlight,
        (uint32_t)R::attr::colorControlActivated, 0,
    };
    auto cell = ctx->obtainStyledAttributes(cellAttrs);
    mColorCellIdle   = cell->getColor(0, 0x22FFFFFF);
    mColorCellActive = cell->getColor(1, 0x6600BCD4);
    // Vertical breathing comes from the plain View padding (android:paddingTop/
    // Bottom, already parsed by the base class). Fallback keeps the historical
    // hardcoded size when neither the layout nor the theme sets one.
    const int textSize = tv->getDimensionPixelSize(0, 20);
    setHorizontalFadingEdgeEnabled(true);
    setWillNotDraw(false);
    setHorizontalScrollBarEnabled(false);
    setVerticalScrollBarEnabled(false);
    setMaxSuggestion(MAX_SUGGESTION);
    mPaint.setTextSize(textSize);
    initView();
}

void CandidateView::initView(){
    mOnPredict = nullptr;
    GestureDetector::OnGestureListener gl;
    gl.onScroll=[this](MotionEvent* e1, MotionEvent& e2, float distanceX, float distanceY){
        mScrolled = true;
        int sx = getScrollX();
        sx += distanceX;
        if (sx < 0) {
            sx = 0;
        }
        if (sx + getWidth() > mTotalWidth) {
            sx -= distanceX;
        }
        mTargetScrollX = sx;
        scrollTo(sx, getScrollY());
        invalidate();
        return true;
    };
    mGestureDetector = new GestureDetector(mContext,gl);
    mPaint.setColor(mColorNormal);
    setMinimumHeight(mPaint.getTextSize()+8);

    setWillNotDraw(false);
    setHorizontalFadingEdgeEnabled(true);
    setHorizontalScrollBarEnabled(false);
    setVerticalScrollBarEnabled(false);
}

CandidateView::~CandidateView(){
    delete mSelectionHighlight;
    delete mGestureDetector;
}

int CandidateView::computeHorizontalScrollRange(){
    return mTotalWidth;
}

void CandidateView::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
    const int measuredWidth = resolveSize(50, widthMeasureSpec);
        
    // Get the desired height of the icon menu view (last row of items does
    // not have a divider below)
    Rect padding={0,0,0,0};
    if(mSelectionHighlight)
        mSelectionHighlight->getPadding(padding);
    int desiredHeight = (int)mPaint.getTextSize() + getPaddingTop() + getPaddingBottom()
                      + padding.top + padding.height;   // .height slot = bottom padding
    if(getBackground())desiredHeight =std::max(desiredHeight,getSuggestedMinimumHeight());
    // Maximum possible width and desired height
    LOGV("size=%dx%d",measuredWidth,resolveSize(desiredHeight, heightMeasureSpec));
    setMeasuredDimension(measuredWidth, resolveSize(desiredHeight, heightMeasureSpec));
}

static void drawText(Canvas& canvas,const std::u16string& text,const Rect&r,Paint&paint) {
    auto fm = paint.getFontMetricsInt();
    /* Center on the em box (ascent..descent): pairing the full font extents
     * (top..bottom) with a -ascent baseline lands CJK glyphs ~0.2em above
     * center, the "text hugs the top" look. */
    auto textHeight = (fm.descent - fm.ascent);
    // Measure the same u16 we draw — the std::string overload would transcode
    // the text a second time internally (paint.cc measure path).
    auto textWidth = paint.measureText(text.c_str(),0,(int)text.length());
    int x = r.left + (r.width - textWidth)/2;
    int y = r.top + (r.height - textHeight)/2;
    y-=fm.ascent;
    paint.drawTextRun(canvas,text.c_str(),0,text.length(),0,0,x,y,false);
}

void CandidateView::onDrawInternal(Canvas* canvas) {
    if(canvas!=nullptr){
        View::onDraw(*canvas);
    }
    mTotalWidth = 0;
    if (mSuggestions.empty()) return;
    LOGV("%d suggestion canvas=%p",mSuggestions.size(),canvas);

    if (mBgPadding.empty()&&(getBackground()!=nullptr)) {
        getBackground()->getPadding(mBgPadding);
    }
    int  x = 0;
    int  count  = mSuggestions.size();
    int  height = getHeight();
    Rect bgPadding = mBgPadding;
    int  touchX  = mTouchX;
    int  scrollX = getScrollX();
    bool scrolled = mScrolled;
    bool typedWordValid = mTypedWordValid;
    Rect suggestionRect;
    for (int i = 0; i < count; i++) {
        // Cache-borrowed u16: zero copy, zero per-draw transcode (AOSP draws
        // its String suggestions directly).
        const std::u16string& suggestion = mSuggestionTexts[i];
        const int wordWidth = mPaint.measureText(suggestion.c_str(),0,(int)suggestion.length()) + X_GAP * 2;

        mWordX[i] = x;
        mWordWidth[i] = wordWidth;
	    if((x + wordWidth) < scrollX)continue;
	    if(x >= (scrollX+getWidth()))break;
	    suggestionRect.set(x,getPaddingTop(),wordWidth,
                height - getPaddingTop() - getPaddingBottom());
        const bool active = (touchX + scrollX >= x) && (touchX + scrollX < x + wordWidth) && !scrolled;
        if (active) mSelectedIndex = i;
        if (canvas) {
            /* Two-state cell background: an idle wash on every cell, an
             * activated fill on the touched one (retires the list-selector
             * highlight; both colors ride the framework theme attrs). */
            canvas->set_color(active ? mColorCellActive : mColorCellIdle);
            canvas->rectangle(x + 1, getPaddingTop(), wordWidth - 2,
                              height - getPaddingTop() - getPaddingBottom());
            canvas->fill();
        }
	    if(canvas){
            bool fakeBold = false;
	        canvas->set_color(mColorNormal);
            if ((i == 1 && !typedWordValid) || (i == 0 && typedWordValid)) {
		        fakeBold = true;
                mPaint.setColor(mColorRecommended);
            } else if (i != 0) {
                mPaint.setColor(mColorOther);
            }
	        drawText(*canvas,suggestion,suggestionRect,mPaint);
	        if(fakeBold){
                canvas->translate(.5f,.5f);
                drawText(*canvas,suggestion,suggestionRect,mPaint);
                canvas->translate(-.5f,-.5f);
	        }
            canvas->set_color(mColorOther);
	        canvas->move_to(x + wordWidth + 0.5f, bgPadding.top);
            canvas->line_to(x + wordWidth + 0.5f, height + 1);
        }
        x += wordWidth;
    }
    mTotalWidth = x;
    if (mTargetScrollX != getScrollX()) {
         scrollToTarget();
    }
}

void CandidateView::onDraw(Canvas&canvas){
    View::onDraw(canvas);
    onDrawInternal(&canvas);
}

void CandidateView::scrollToTarget() {
    int sx = getScrollX();
    if (mTargetScrollX > sx) {
        sx += SCROLL_PIXELS;
        if (sx >= mTargetScrollX) {
            sx = mTargetScrollX;
            requestLayout();
        }
    } else {
        sx -= SCROLL_PIXELS;
        if (sx <= mTargetScrollX) {
            sx = mTargetScrollX;
            requestLayout();
        }
    }
    scrollTo(sx, getScrollY());
    invalidate();
}

void CandidateView::setMaxSuggestion(int max){
    mWordWidth.resize(max);
    mWordX.resize(max);
}

void CandidateView::setSuggestions(const std::vector<std::string>& suggestions, bool completions,
       bool typedWordValid) {
    clear();
    mTypedWordValid = typedWordValid;
    scrollTo(0, 0);
    setMaxSuggestion(suggestions.size());
    mSuggestions = suggestions;
    // Fill the draw-side u16 mirror once per update (the per-draw transcode
    // chain was the churn source).
    mSuggestionTexts.resize(mSuggestions.size());
    for (size_t k = 0; k < mSuggestions.size(); ++k) {
        mSuggestionTexts[k] = TextUtils::utf8_utf16(mSuggestions[k]);
    }
    mTargetScrollX = 0;
    // Compute the total width
    onDrawInternal(nullptr);
    invalidate();
    requestLayout();
}

void CandidateView::clear() {
    mSuggestions.clear();
    mSuggestionTexts.clear();// keep the u16 mirror in lockstep
    mTouchX = OUT_OF_BOUNDS;
    mSelectedIndex = -1;
    invalidate(true);
}

void CandidateView::setPredictListener(const OnPredictChange& ls){
    mOnPredict = ls;
}

bool CandidateView::onTouchEvent(MotionEvent& me) {
    const int action = me.getAction();
    const int x = (int) me.getX();
    const int y = (int) me.getY();
    if(mGestureDetector->onTouchEvent(me)){
        return true;
    }
    mTouchX = x;

    switch (action) {
    case MotionEvent::ACTION_DOWN:
        mScrolled = false;
        invalidate();
        break;
    case MotionEvent::ACTION_MOVE:
        if (y <= 0) {
            // Fling up!?
            if (mSelectedIndex >= 0) {
                mOnPredict(*this,mSuggestions[mSelectedIndex],mSelectedIndex);
                //mService.pickSuggestionManually(mSelectedIndex);
                mSelectedIndex = -1;
            }
        }
        invalidate();
        break;
    case MotionEvent::ACTION_UP:
        if (!mScrolled) {
            if (mSelectedIndex >= 0) {
                mOnPredict(*this,mSuggestions[mSelectedIndex],mSelectedIndex);
                //mService.pickSuggestionManually(mSelectedIndex);
            }
        }
        mSelectedIndex = -1;
        removeHighlight();
        requestLayout();
        break;
    }
    return true;
}

void CandidateView::takeSuggestionAt(float x) {
    mTouchX = (int) x;
    // To detect candidate
    onDrawInternal(nullptr);
    if (mSelectedIndex >= 0) {
        mOnPredict(*this,mSuggestions[mSelectedIndex],mSelectedIndex);
        //mService.pickSuggestionManually(mSelectedIndex);
    }
    invalidate();
}

void CandidateView::removeHighlight() {
    mTouchX = OUT_OF_BOUNDS;
    invalidate();
}

}
