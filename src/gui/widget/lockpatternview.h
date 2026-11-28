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
#ifndef __LOCK_PATTERN_VIEW_H__
#define __LOCK_PATTERN_VIEW_H__

#include <core/cdroidefs.h>
#include <core/color.h>
#include <view/view.h>
#include <text/paint.h>
#include <animation/animator.h>
#include <animation/valueanimator.h>
#include <animation/animatorset.h>
#include <animation/animatorset.h>
#include <animation/interpolators.h>
#include <widget/explorebytouchhelper.h>
#include <vector>

namespace cdroid {

/** AOSP com.android.internal.widget.LockPatternView, line-by-line port
 * (android-36 LockPatternView.java:72-1933). The old third-party skeleton
 * (PatternLockView) had zero consumers and a dead animation body — this is
 * the faithful replacement, same class shape and API surface.
 *
 * Scope notes (the port's standing divergences, each AOSP-anchored):
 *  - RenderNode/hardware- Accelerated animation arms (startCellStateAnimationHw,
 *    startRt*Animation, CanvasProperty fields) are not ported: CDROID has no
 *    RenderNode. AOSP keeps both branches behind isHardwareAccelerated(); the
 *    port always runs the SW branch — AOSP's software-rendering device profile.
 *  - LockPatternUtils/Checker (DevicePolicyManager/KeyStore dependency trees)
 *    stay out; the two byte-array pattern (de)serializers the view's saved
 *    state needs live here as static helpers (LockPatternUtils.java:1017/:1036).
 *  - setSystemGestureExclusionRects (onLayout) is stubbed — no gesture-exclusion
 *    region plumbing in the port's View.
 */
class CDROID_PUBLIC_API LockPatternView : public View {
public:
    // Aspect to use when rendering this view (LockPatternView.java:74-76)
    static constexpr int ASPECT_SQUARE = 0;     // minimum of width/height
    static constexpr int ASPECT_LOCK_WIDTH = 1; // fixed width; height = min(w,h)
    static constexpr int ASPECT_LOCK_HEIGHT = 2;// fixed height; width = min(w,h)

    static constexpr int MILLIS_PER_CIRCLE_ANIMATING = 700;
    // Avoid updating the display for very small motions or noisy panels (:117).
    static constexpr float DRAG_THRESHHOLD = 0.0f;
    static constexpr int VIRTUAL_BASE_VIEW_ID = 1;
    static constexpr bool DEBUG_A11Y = false;
    static constexpr const char* TAG = "LockPatternView";

    /** Represents a cell in the 3 X 3 matrix of the unlock pattern view (:192). */
    class CDROID_PUBLIC_API Cell {
    public:
        const int row;
        const int column;
        /** The 9 canonical instances (AOSP keeps the objects limited to 9). */
        static Cell* of(int row, int column);
        static void checkRange(int row, int column);
        std::string toString()const;
    private:
        Cell(int row, int column);
        static Cell* sCells[3][3];
        static Cell** createCells();
        class CellInitializer {
        public:
            CellInitializer() { Cell::createCells(); }
        };
        static CellInitializer sInitializer;
    };

    /** Per-cell visual state (:249). The hw* CanvasProperty fields are not
     * ported (no RenderNode); the SW animation path drives these fields. */
    struct CellState {
        int row;
        int col;
        float radius;
        float translationY;
        float alpha;
        float activationAnimationProgress;
        float lineEndX;
        float lineEndY;
        sp<Animator> activationAnimator;
        sp<Animator> deactivationAnimator;
        CellState()
            : row(0), col(0), radius(0), translationY(0), alpha(1.f),
              activationAnimationProgress(0.f),
              lineEndX(-3.402823466e+38f), lineEndY(-3.402823466e+38f) {}
    };

    /** How to display the current pattern (:272). */
    enum class DisplayMode {
        Correct, // drawn in a friendly color
        Animate, // animate the pattern (for demo, and help)
        Wrong   // drawn in a foreboding color
    };

    /** The call back interface for detecting patterns entered by the user (:296). */
    struct OnPatternListener {
        std::function<void()> onPatternStart;
        std::function<void()> onPatternCleared;
        std::function<void(const std::vector<Cell*>& pattern)> onPatternCellAdded;
        std::function<void(const std::vector<Cell*>& pattern)> onPatternDetected;
        operator bool() const {
            return onPatternStart || onPatternCleared || onPatternCellAdded || onPatternDetected;
        }
    };

    /** An external haptics player for pattern updates (:322). */
    struct ExternalHapticsPlayer {
        /** Perform haptic feedback when a cell is added to the pattern. */
        std::function<void()> performCellAddedFeedback;
        operator bool() const { return (bool)performCellAddedFeedback; }
    };

    // The parcelable for saving and restoring a lock pattern view (:1687).
    // Port shape: BaseSavedState + Bundle (the saved-state house pattern).
    class CDROID_PUBLIC_API SavedState : public BaseSavedState {
    public:
        std::string mSerializedPattern;
        int mDisplayMode;
        bool mInputEnabled;
        bool mInStealthMode;
        SavedState(Parcelable* superState, const std::string& serializedPattern,
                int displayMode, bool inputEnabled, bool inStealthMode);
        void writeToParcel(Parcel& parcel,int flags);
        static constexpr const char* CREATOR = "LockPatternView.SavedState";
        std::string getSerializedPattern()const;
        int getDisplayMode()const;
        bool isInputEnabled()const;
        bool isInStealthMode()const;
    };

private:
    static constexpr bool PROFILE_DRAWING = false;
    static constexpr int LINE_END_ANIMATION_DURATION_MILLIS = 50;
    static constexpr int DOT_ACTIVATION_DURATION_MILLIS = 50;
    static constexpr int DOT_RADIUS_INCREASE_DURATION_MILLIS = 96;
    static constexpr int DOT_RADIUS_DECREASE_DURATION_MILLIS = 192;
    static constexpr int ALPHA_MAX_VALUE = 255;
    static constexpr float MIN_DOT_HIT_FACTOR = 0.2f;
    static constexpr int CELL_ACTIVATE = 0;
    static constexpr int CELL_DEACTIVATE = 1;

    CellState mCellStates[3][3];

    int mDotSize;
    int mDotSizeActivated;
    float mDotHitFactor;
    int mPathWidth;
    int mLineFadeOutAnimationDurationMs;
    int mLineFadeOutAnimationDelayMs;
    int mFadePatternAnimationDurationMs;
    int mFadePatternAnimationDelayMs;

    bool mDrawingProfilingStarted = false;

    Paint mPaint;
    Paint mPathPaint;

    OnPatternListener mOnPatternListener;
    ExternalHapticsPlayer mExternalHapticsPlayer;
    std::vector<Cell*> mPattern;

    /** Lookup table for the circles of the pattern we are currently drawing. */
    bool mPatternDrawLookup[3][3] = {{false,false,false},{false,false,false},{false,false,false}};

    // The in progress point: the user's finger during interaction; the current
    // tip of the animating line during animation (:140-141).
    float mInProgressX = -1;
    float mInProgressY = -1;

    int64_t mAnimatingPeriodStart = 0;
    int64_t mLineFadeStart[9] = {0,0,0,0,0,0,0,0,0};

    // Java field defaults (LockPatternView.java:147-156).
    DisplayMode mPatternDisplayMode = DisplayMode::Correct;
    bool mInputEnabled = true;
    bool mInStealthMode = false;
    bool mPatternInProgress = false;
    bool mFadePattern = true;
    bool mFadeClear = false;
    int mFadeAnimationAlpha = ALPHA_MAX_VALUE;
    sp<Animator> mFadePatternAnimation;   // AOSP: fire-and-forget, GC-owned; we hold it
    Path mPatternPath;

    float mSquareWidth = 0;
    float mSquareHeight = 0;
    float mDotHitRadius = 0;
    float mDotHitMaxRadius = 0;
    // Immutable-coordinates fade shader centered at (0,0) (ctor :423).
    RefPtr<Cairo::LinearGradient> mFadeOutGradientShader;
    int mFadeAwayGradientWidth;

    Path mCurrentPath;
    Rect mInvalidate;
    Rect mTmpInvalidateRect;

    int mAspect;
    int mRegularColor;
    int mErrorColor;
    int mSuccessColor;
    int mDotColor;
    int mDotActivatedColor;
    bool mKeepDotActivated;
    bool mEnlargeVertex;

    Interpolator* mFastOutSlowInInterpolator;
    Interpolator* mLinearOutSlowInInterpolator;
    Interpolator* mStandardAccelerateInterpolator;
    class PatternExploreByTouchHelper;
    friend class PatternExploreByTouchHelper;
    PatternExploreByTouchHelper* mExploreByTouchHelper;

    Drawable* mSelectedDrawable;
    Drawable* mNotSelectedDrawable;
    bool mUseLockPatternDrawable;

    // gesture-exclusion stub (onLayout, :1681) — no region plumbing in port View.
    bool mGestureExclusionStubbed;

public:
    LockPatternView(Context* context);
    LockPatternView(Context* context, const AttributeSet* attrs);
    ~LockPatternView() override;

    CellState (&getCellStates() )[3][3];
    bool isInStealthMode()const;
    void setInStealthMode(bool inStealthMode);
    void setFadePattern(bool fadePattern);
    void setOnPatternListener(const OnPatternListener& onPatternListener);
    void setExternalHapticsPlayer(const ExternalHapticsPlayer& player);
    void setPattern(DisplayMode displayMode, const std::vector<Cell*>& pattern);
    void setDisplayMode(DisplayMode displayMode);
    void startCellStateAnimation(CellState& cellState, float startAlpha, float endAlpha,
            float startTranslationY, float endTranslationY, float startScale, float endScale,
            int64_t delay, int64_t duration, Interpolator* interpolator,
            const Runnable& finishRunnable);
    void clearPattern();
    void fadeClearPattern();
    bool isEmpty()const;
    void disableInput();
    void enableInput();
    void setColors(int regularColor, int successColor, int errorColor);
    void setDotColors(int dotColor, int dotActivatedColor);
    void setKeepDotActivated(bool keepDotActivated);
    void setDotSizes(int dotSizeDp, int dotSizeActivatedDp);
    void setPathWidth(int pathWidthDp);

    bool performHapticFeedback(int feedbackConstant, int flags);

    // LockPatternUtils.java:1036 — serialize a pattern (byte per cell, '1'-based).
    static std::string patternToByteArray(const std::vector<Cell*>& pattern);
    // LockPatternUtils.java:1017 — deserialize back. Returns empty on null.
    static std::vector<Cell*> byteArrayToPattern(const std::string& bytes);

protected:
    void onSizeChanged(int w, int h, int oldw, int oldh) override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override;
    bool onTouchEvent(MotionEvent& event) override;
    bool onHoverEvent(MotionEvent& event) override;
    bool dispatchHoverEvent(MotionEvent& event) override;
    void onDraw(Canvas& canvas) override;
    void onLayout(bool changed, int left, int top, int right, int bottom) override;
    Parcelable* onSaveInstanceState() override;
    void onRestoreInstanceState(Parcelable& state) override;

private:
    int resolveMeasured(int measureSpec, int desired);
    void notifyCellAdded();
    void notifyPatternStarted();
    void notifyPatternDetected();
    void notifyPatternCleared();
    void resetPattern();
    void resetPatternCellSize();
    void clearPatternDrawLookup();
    void setPatternInProgress(bool progress);
    Cell* detectAndAddHit(float x, float y);
    void addCellToPattern(Cell* newCell);
    void startFadePatternAnimation();
    sp<Animator> createFadePatternAnimation();
    void startCellActivatedAnimation(Cell* cell);
    void startCellDeactivatedAnimation(Cell* cell, bool fillInGap);
    void startCellActivationAnimation(Cell* cell, int activate, bool fillInGap);
    sp<Animator> createDotActivationColorAnimation(CellState& cellState, int activate, bool fillInGap);
    sp<Animator> createLineEndAnimation(CellState& state, float startX, float startY,
            float targetX, float targetY);
    sp<Animator> createLineDisappearingAnimation();
    sp<Animator> createDotRadiusAnimation(CellState& state, int activate, bool fillInGap);
    void startCellStateAnimationSw(CellState& cellState, float startAlpha, float endAlpha,
            float startTranslationY, float endTranslationY, float startScale, float endScale,
            int64_t delay, int64_t duration, Interpolator* interpolator,
            const Runnable& finishRunnable);
    Cell* checkForNewHit(float x, float y);
    Cell* detectCellHit(float x, float y);
    bool isVertex(int row, int column)const;
    void handleActionDown(MotionEvent& event);
    void handleActionMove(MotionEvent& event);
    void handleActionUp();
    void deactivateLastCell();
    void cancelLineAnimations();
    float getCenterXForColumn(int column)const;
    float getCenterYForRow(int row)const;
    void drawLineSegment(Canvas& canvas, float startX, float startY, float endX, float endY,
            int64_t lineFadeStart, int64_t elapsedRealtime);
    void drawFadingAwayLineSegment(Canvas& canvas, float startX, float startY, float endX,
            float endY, float fadeAwayProgress);
    float calculateLastSegmentAlpha(float x, float y, float lastX, float lastY)const;
    int getDotColor()const;
    int getCurrentColor(bool partOfPattern)const;
    void applyPathPaint(Canvas& canvas);
    void drawCircle(Canvas& canvas, float centerX, float centerY, float radius,
            bool partOfPattern, float alpha, float activationAnimationProgress);
    void drawCellDrawable(Canvas& canvas, int i, int j, float radius, bool partOfPattern);

};

DECLARE_WIDGET(LockPatternView)

} // namespace cdroid
#endif/*__LOCK_PATTERN_VIEW_H__*/
