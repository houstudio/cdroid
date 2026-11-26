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

#ifndef __CANDIDATE_VIEW_H__
#define __CANDIDATE_VIEW_H__
#include <core/cdroidefs.h>
#include <view/view.h>
#include <text/paint.h>
#include <view/gesturedetector.h>
namespace cdroid{

class CDROID_PUBLIC_API CandidateView:public View{
public:
    DECLARE_UIEVENT(void,OnPredictChange,CandidateView&,const std::string&,int candidateId);
private:
    static constexpr int OUT_OF_BOUNDS = -1;
    static constexpr int MAX_SUGGESTION=32;
    static constexpr int SCROLL_PIXELS = 20;
    static constexpr int X_GAP = 10;
private:
    int mSelectedIndex;
    int mTouchX;
    int mColorNormal;
    int mColorRecommended;
    int mColorOther;
    int mColorCellIdle;      /* unselected cell wash */
    int mColorCellActive;    /* touched/selected cell fill */
    int mTargetScrollX;
    // Java field default (0). Only onMeasure assigns it; the ctor enables the
    // horizontal fading edge, so a draw between inflate and the first measure
    // read garbage through computeHorizontalScrollRange (valgrind: uninit in
    // getRightFadingEdgeStrength on the pref sweep, origin = makeView<CandidateView>).
    int mTotalWidth = 0;
    bool mScrolled;
    bool mTypedWordValid;
    std::vector<std::string>mSuggestions;
    // Draw-side u16 mirror of mSuggestions (Java String is UTF-16; AOSP's draw
    // loop transcodes nothing per frame) — filled at setSuggestions boundary.
    std::vector<std::u16string>mSuggestionTexts;
    Drawable*mSelectionHighlight;
    GestureDetector* mGestureDetector;
    Paint mPaint;
    OnPredictChange mOnPredict;
    Rect mBgPadding;
    std::vector<int>mWordWidth;
    std::vector<int>mWordX;
private:
    void initView();
    void scrollToTarget();
    void removeHighlight();
protected:
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onDrawInternal(Canvas* canvas);
    void onDraw(Canvas& canvas)override;
public:
    CandidateView(Context*ctx);   // AOSP CandidateView(Context)
    CandidateView(Context*ctx,const AttributeSet*atts);
    CandidateView(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~CandidateView()override;
    int computeHorizontalScrollRange()override;
    void setMaxSuggestion(int max);
    void setSuggestions(const std::vector<std::string>&suggestions, 
		    bool completions,bool typedWordValid);
    void clear();
    void setPredictListener(const OnPredictChange& ls);
    bool onTouchEvent(MotionEvent& me)override;
    void takeSuggestionAt(float x);
};
}/*endof namespace*/
#endif
