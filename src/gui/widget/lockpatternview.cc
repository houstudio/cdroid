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
#include <widget/framework_styleable.h>
#include <widget/lockpatternview.h>
#include <core/systemclock.h>
#include <utils/mathutils.h>
#include <animation/interpolators.h>
#include <animation/animationutils.h>
#include <view/accessibility/accessibilitymanager.h>
#include <view/motionevent.h>
#include <content/typedvalue.h>
#include <cfloat>
#include <cmath>

using namespace cdroid::internal;

namespace cdroid {

// ---- Cell (LockPatternView.java:192-247) ----------------------------------

LockPatternView::Cell* LockPatternView::Cell::sCells[3][3] = {
    {nullptr, nullptr, nullptr},
    {nullptr, nullptr, nullptr},
    {nullptr, nullptr, nullptr},
};
LockPatternView::Cell::CellInitializer LockPatternView::Cell::sInitializer;

LockPatternView::Cell** LockPatternView::Cell::createCells() {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            sCells[i][j] = new Cell(i, j);
        }
    }
    return reinterpret_cast<Cell**>(sCells);
}

LockPatternView::Cell::Cell(int r, int c)
    : row(r), column(c) {
    checkRange(r, c);
}

LockPatternView::Cell* LockPatternView::Cell::of(int row, int column) {
    checkRange(row, column);
    return sCells[row][column];
}

void LockPatternView::Cell::checkRange(int row, int column) {
    if (row < 0 || row > 2) {
        throw std::invalid_argument("row must be in range 0-2");
    }
    if (column < 0 || column > 2) {
        throw std::invalid_argument("column must be in range 0-2");
    }
}

std::string LockPatternView::Cell::toString()const {
    return "(row=" + std::to_string(row) + ",clmn=" + std::to_string(column) + ")";
}

class LockPatternView::PatternExploreByTouchHelper : public ExploreByTouchHelper {
private:
    Rect mTempRect;
    struct VirtualViewContainer {
        std::string description;
        explicit VirtualViewContainer(const std::string& d) : description(d) {}
    };
    std::map<int, std::shared_ptr<VirtualViewContainer>> mItems;
    LockPatternView* mHost;

public:
    PatternExploreByTouchHelper(View* forView)
        : ExploreByTouchHelper(forView), mHost(static_cast<LockPatternView*>(forView)) {
        for (int i = LockPatternView::VIRTUAL_BASE_VIEW_ID;
                i < LockPatternView::VIRTUAL_BASE_VIEW_ID + 9; i++) {
            mItems[i] = std::make_shared<VirtualViewContainer>(getTextForVirtualView(i));
        }
    }

    int getVirtualViewAt(float x, float y) override {
        // This must use the same hit logic for the screen to ensure consistency
        // whether accessibility is on or off.
        return getVirtualViewIdForHit(x, y);
    }

    void getVisibleVirtualViews(std::vector<int>& virtualViewIds) override {
        if (!mHost->mPatternInProgress) {
            return;
        }
        for (int i = LockPatternView::VIRTUAL_BASE_VIEW_ID;
                i < LockPatternView::VIRTUAL_BASE_VIEW_ID + 9; i++) {
            // Add all views. As views are added to the pattern, we remove them
            // from notification by making them non-clickable below.
            virtualViewIds.push_back(i);
        }
    }

    void onPopulateEventForVirtualView(int virtualViewId, AccessibilityEvent& event) override {
        // Announce this view
        auto it = mItems.find(virtualViewId);
        if (it != mItems.end()) {
            event.getText().push_back(it->second->description);
        }
    }

    void onPopulateAccessibilityEvent(View& host, AccessibilityEvent& event) override {
        ExploreByTouchHelper::onPopulateAccessibilityEvent(host, event);
        if (!mHost->mPatternInProgress) {
            const std::string contentDescription = host.getContext()->getString(
                    R::string::lockscreen_access_pattern_area);
            event.getContentDescription() = contentDescription;
        }
    }

    void onPopulateNodeForVirtualView(int virtualViewId, AccessibilityNodeInfo& node) override {
        // Node and event text and content descriptions are usually identical,
        // so we'll use the exact same string as before.
        const std::string text = getTextForVirtualView(virtualViewId);
        node.setText(text);
        node.setContentDescription(text);

        if (mHost->mPatternInProgress) {
            node.setFocusable(true);

            if (isClickable(virtualViewId)) {
                // Mark this node of interest by making it clickable.
                node.addAction(AccessibilityNodeInfo::ACTION_CLICK);
                node.setClickable(isClickable(virtualViewId));
            }
        }

        // Compute bounds for this object
        const Rect bounds = getBoundsForVirtualView(virtualViewId);
        node.setBoundsInParent(bounds);
    }

    bool onPerformActionForVirtualView(int virtualViewId, int action,
            Bundle* arguments) override {
        switch (action) {
            case AccessibilityNodeInfo::ACTION_CLICK:
                // Click handling should be consistent with onTouchEvent(). This
                // ensures that the view works the same whether accessibility is
                // turned on or off.
                return onItemClicked(virtualViewId);
            default:
                break;
        }
        return false;
    }

private:
    bool onItemClicked(int index) {
        // Since the item's checked state is exposed to accessibility services
        // through its AccessibilityNodeInfo, we need to invalidate the item's
        // virtual view. At some point in the future, the framework will obtain
        // an updated version of the virtual view.
        invalidateVirtualView(index);

        // We need to let the framework know what type of event happened.
        // Accessibility services may use this event to provide appropriate
        // feedback to the user.
        sendEventForVirtualView(index, AccessibilityEvent::TYPE_VIEW_CLICKED);

        return true;
    }

    Rect getBoundsForVirtualView(int virtualViewId) {
        const int ordinal = virtualViewId - LockPatternView::VIRTUAL_BASE_VIEW_ID;
        const int row = ordinal / 3;
        const int col = ordinal % 3;
        const float centerX = mHost->getCenterXForColumn(col);
        const float centerY = mHost->getCenterYForRow(row);
        const float cellHitRadius = mHost->mDotHitRadius;
        mTempRect.set((int)(centerX - cellHitRadius), (int)(centerY - cellHitRadius),
                (int)(cellHitRadius * 2), (int)(cellHitRadius * 2));
        return mTempRect;
    }

    std::string getTextForVirtualView(int virtualViewId) {
        return mHost->getContext()->getString(
                R::string::lockscreen_access_pattern_cell_added_verbose,
                virtualViewId);
    }

    // Helper method to find which cell a point maps to; VIRTUAL_BASE_VIEW_ID+id
    // or INVALID_ID if no view was hit.
    int getVirtualViewIdForHit(float x, float y) {
        Cell* cellHit = mHost->detectCellHit(x, y);
        if (cellHit == nullptr) {
            return ExploreByTouchHelper::INVALID_ID;
        }
        const bool dotAvailable = mHost->mPatternDrawLookup[cellHit->row][cellHit->column];
        const int dotId = (cellHit->row * 3 + cellHit->column)
                + LockPatternView::VIRTUAL_BASE_VIEW_ID;
        return dotAvailable ? dotId : ExploreByTouchHelper::INVALID_ID;
    }

    // Dots are clickable if they're not part of the current pattern.
    bool isClickable(int virtualViewId) {
        if (virtualViewId != ExploreByTouchHelper::INVALID_ID) {
            const int row = (virtualViewId - LockPatternView::VIRTUAL_BASE_VIEW_ID) / 3;
            const int col = (virtualViewId - LockPatternView::VIRTUAL_BASE_VIEW_ID) % 3;
            if (row < 3) {
                return !mHost->mPatternDrawLookup[row][col];
            }
        }
        return false;
    }
};

// ODR support for the class-scope constexpr members odr-used across TUs (C++14).
constexpr int LockPatternView::MILLIS_PER_CIRCLE_ANIMATING;
constexpr float LockPatternView::DRAG_THRESHHOLD;
constexpr int LockPatternView::VIRTUAL_BASE_VIEW_ID;
constexpr const char* LockPatternView::TAG;
constexpr int LockPatternView::ALPHA_MAX_VALUE;
constexpr float LockPatternView::MIN_DOT_HIT_FACTOR;
constexpr int LockPatternView::ASPECT_SQUARE;
constexpr int LockPatternView::ASPECT_LOCK_WIDTH;
constexpr int LockPatternView::ASPECT_LOCK_HEIGHT;

// ---- ctor (LockPatternView.java:328-428) -----------------------------------

LockPatternView::LockPatternView(Context* context)
    : LockPatternView(context, nullptr) {
}

LockPatternView::LockPatternView(Context* context, const AttributeSet* attrs)
    : View(context, attrs) {
    auto ta = context->obtainStyledAttributes(attrs,
            R::styleable::LockPatternView,
            R::attr::lockPatternStyle, R::style::Widget_LockPatternView);
    TypedArray* a = ta.get();

    const std::string aspect = a->getString(R::styleable::LockPatternView_aspect);
    if (aspect == "square") {
        mAspect = ASPECT_SQUARE;
    } else if (aspect == "lock_width") {
        mAspect = ASPECT_LOCK_WIDTH;
    } else if (aspect == "lock_height") {
        mAspect = ASPECT_LOCK_HEIGHT;
    } else {
        mAspect = ASPECT_SQUARE;
    }

    setClickable(true);

    mPathPaint.setAntiAlias(true);

    mRegularColor = a->getColor(R::styleable::LockPatternView_regularColor, 0);
    mErrorColor = a->getColor(R::styleable::LockPatternView_errorColor, 0);
    mSuccessColor = a->getColor(R::styleable::LockPatternView_successColor, 0);
    mDotColor = a->getColor(R::styleable::LockPatternView_dotColor, mRegularColor);
    mDotActivatedColor = a->getColor(R::styleable::LockPatternView_dotActivatedColor, mDotColor);
    mKeepDotActivated = a->getBoolean(R::styleable::LockPatternView_keepDotActivated, false);
    mEnlargeVertex = a->getBoolean(R::styleable::LockPatternView_enlargeVertexEntryArea, false);

    const int pathColor = a->getColor(R::styleable::LockPatternView_pathColor, mRegularColor);
    mPathPaint.setColor(pathColor);

    mPathPaint.setStyle(Paint::Style::STROKE);
    // Stroke join/cap are cairo draw-time state (Paint carries only width/style
    // in this port); applyPathPaint sets Cairo LineJoin/LineCap ROUND there.

    mPathWidth = context->getDimensionPixelSize(R::dimen::lock_pattern_dot_line_width);
    mPathPaint.setStrokeWidth(mPathWidth);

    mLineFadeOutAnimationDurationMs =
            context->getInteger(R::integer::lock_pattern_line_fade_out_duration);
    mLineFadeOutAnimationDelayMs =
            context->getInteger(R::integer::lock_pattern_line_fade_out_delay);

    mFadePatternAnimationDurationMs =
            context->getInteger(R::integer::lock_pattern_fade_pattern_duration);
    mFadePatternAnimationDelayMs =
            context->getInteger(R::integer::lock_pattern_fade_pattern_delay);

    mDotSize = context->getDimensionPixelSize(R::dimen::lock_pattern_dot_size);
    mDotSizeActivated = context->getDimensionPixelSize(R::dimen::lock_pattern_dot_size_activated);
    TypedValue outValue;
    context->getResources().getValue(R::dimen::lock_pattern_dot_hit_factor, &outValue, true);
    mDotHitFactor = std::max(std::min(outValue.getFloat(), 1.f), MIN_DOT_HIT_FACTOR);

    mUseLockPatternDrawable = context->getBoolean(R::boolean::use_lock_pattern_drawable);
    if (mUseLockPatternDrawable) {
        mSelectedDrawable = context->getDrawable(R::drawable::lockscreen_selected);
        mNotSelectedDrawable = context->getDrawable(R::drawable::lockscreen_notselected);
    }

    mPaint.setAntiAlias(true);

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            mCellStates[i][j].radius = mDotSize / 2.f;
            mCellStates[i][j].row = i;
            mCellStates[i][j].col = j;
        }
    }

    mFastOutSlowInInterpolator = const_cast<FastOutSlowInInterpolator*>(FastOutSlowInInterpolator::Instance);
    mLinearOutSlowInInterpolator = const_cast<LinearOutSlowInInterpolator*>(LinearOutSlowInInterpolator::Instance);
    mStandardAccelerateInterpolator = const_cast<FastOutLinearInInterpolator*>(FastOutLinearInInterpolator::Instance);
    mExploreByTouchHelper = new PatternExploreByTouchHelper(this);
    setAccessibilityDelegate(mExploreByTouchHelper);

    mFadeAwayGradientWidth = context->getDimensionPixelSize(R::dimen::lock_pattern_fade_away_gradient_width);
    // Set up gradient shader with the middle in point (0, 0) (java:423-425).
    // Color.TRANSPARENT and pathColor stops, CLAMP tiling.
    mFadeOutGradientShader = Cairo::LinearGradient::create(
            -mFadeAwayGradientWidth / 2.f, 0, mFadeAwayGradientWidth / 2.f, 0);
    mFadeOutGradientShader->add_color_stop_rgba(0, 0, 0, 0, 0);
    Color pathC(pathColor);
    mFadeOutGradientShader->add_color_stop_rgba(1, pathC.red(), pathC.green(), pathC.blue(),
            pathC.alpha());
}

LockPatternView::~LockPatternView() {
    delete mExploreByTouchHelper;
    delete mSelectedDrawable;
    delete mNotSelectedDrawable;
}


// ---- state accessors + setters (LockPatternView.java:430-478, 1329-1367) ----

LockPatternView::CellState (&LockPatternView::getCellStates())[3][3] {
    return mCellStates;
}

bool LockPatternView::isInStealthMode()const {
    return mInStealthMode;
}

void LockPatternView::setInStealthMode(bool inStealthMode) {
    mInStealthMode = inStealthMode;
}

void LockPatternView::setFadePattern(bool fadePattern) {
    mFadePattern = fadePattern;
}

void LockPatternView::setOnPatternListener(const OnPatternListener& onPatternListener) {
    mOnPatternListener = onPatternListener;
}

void LockPatternView::setExternalHapticsPlayer(const ExternalHapticsPlayer& player) {
    mExternalHapticsPlayer = player;
}

// ---- setPattern / setDisplayMode (LockPatternView.java:486-518) ------------

void LockPatternView::setPattern(DisplayMode displayMode, const std::vector<Cell*>& pattern) {
    mPattern.clear();
    mPattern.insert(mPattern.end(), pattern.begin(), pattern.end());
    clearPatternDrawLookup();
    for (Cell* cell : pattern) {
        mPatternDrawLookup[cell->row][cell->column] = true;
    }
    setDisplayMode(displayMode);
}

void LockPatternView::setDisplayMode(DisplayMode displayMode) {
    mPatternDisplayMode = displayMode;
    if (displayMode == DisplayMode::Animate) {
        if (mPattern.size() == 0) {
            throw std::logic_error("you must have a pattern to animate if you want to set the "
                    "display mode to animate");
        }
        mAnimatingPeriodStart = SystemClock::elapsedRealtime();
        Cell* first = mPattern[0];
        mInProgressX = getCenterXForColumn(first->column);
        mInProgressY = getCenterYForRow(first->row);
        clearPatternDrawLookup();
    }
    invalidate();
}

// ---- cell-state animation (SW arm; LockPatternView.java:520-566) --------------

void LockPatternView::startCellStateAnimation(CellState& cellState, float startAlpha,
        float endAlpha, float startTranslationY, float endTranslationY, float startScale,
        float endScale, int64_t delay, int64_t duration, Interpolator* interpolator,
        const Runnable& finishRunnable) {
    // No RenderNode in the port: always the software arm (AOSP's
    // isHardwareAccelerated()==false profile).
    startCellStateAnimationSw(cellState, startAlpha, endAlpha, startTranslationY, endTranslationY,
            startScale, endScale, delay, duration, interpolator, finishRunnable);
}

void LockPatternView::startCellStateAnimationSw(CellState& cellState, float startAlpha,
        float endAlpha, float startTranslationY, float endTranslationY, float startScale,
        float endScale, int64_t delay, int64_t duration, Interpolator* interpolator,
        const Runnable& finishRunnable) {
    cellState.alpha = startAlpha;
    cellState.translationY = startTranslationY;
    cellState.radius = mDotSize / 2.f * startScale;
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    animator->setDuration(duration);
    animator->setStartDelay(delay);
    animator->setInterpolator(interpolator);
    animator->addUpdateListener([this, &cellState, startAlpha, endAlpha, startTranslationY,
            endTranslationY, startScale, endScale](ValueAnimator& animation) {
        const float t = GET_VARIANT(animation.getAnimatedValue(), float);
        cellState.alpha = (1 - t) * startAlpha + t * endAlpha;
        cellState.translationY = (1 - t) * startTranslationY + t * endTranslationY;
        cellState.radius = mDotSize / 2.f * ((1 - t) * startScale + t * endScale);
        invalidate();
    });
    // The animator is test-framework owned by AOSP GC; the port keeps it
    // alive through the run and frees it at end.
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [this, finishRunnable](Animator&, bool) {
        (void)finishRunnable;   // CallbackBase copy captured; invoked below
        Runnable local = finishRunnable;
        local();
    };
    animator->addListener(listener);
    animator->start();
}

// ---- notify* family (LockPatternView.java:626-653) ---------------------------

void LockPatternView::notifyCellAdded() {
    if (mOnPatternListener) {
        if (mOnPatternListener.onPatternCellAdded) mOnPatternListener.onPatternCellAdded(mPattern);
    }
    mExploreByTouchHelper->invalidateRoot();
}

void LockPatternView::notifyPatternStarted() {
    if (mOnPatternListener && mOnPatternListener.onPatternStart) {
        mOnPatternListener.onPatternStart();
    }
}

void LockPatternView::notifyPatternDetected() {
    if (mOnPatternListener && mOnPatternListener.onPatternDetected) {
        mOnPatternListener.onPatternDetected(mPattern);
    }
}

void LockPatternView::notifyPatternCleared() {
    if (mOnPatternListener && mOnPatternListener.onPatternCleared) {
        mOnPatternListener.onPatternCleared();
    }
}

// ---- clear / fade / reset (LockPatternView.java:658-729) ----------------------

void LockPatternView::clearPattern() {
    resetPattern();
}

void LockPatternView::fadeClearPattern() {
    mFadeClear = true;
    startFadePatternAnimation();
}

void LockPatternView::resetPattern() {
    if (mKeepDotActivated && !mPattern.empty()) {
        resetPatternCellSize();
    }
    mPattern.clear();
    mPatternPath.reset();
    clearPatternDrawLookup();
    mPatternDisplayMode = DisplayMode::Correct;
    invalidate();
}

void LockPatternView::resetPatternCellSize() {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            CellState& cellState = mCellStates[i][j];
            if (cellState.activationAnimator) {
                cellState.activationAnimator->cancel();
                cellState.activationAnimator = nullptr;
            }
            if (cellState.deactivationAnimator) {
                cellState.deactivationAnimator->cancel();
                cellState.deactivationAnimator = nullptr;
            }
            cellState.activationAnimationProgress = 0.f;
            cellState.radius = mDotSize / 2.f;
        }
    }
}

bool LockPatternView::isEmpty()const {
    return mPattern.empty();
}

void LockPatternView::clearPatternDrawLookup() {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            mPatternDrawLookup[i][j] = false;
            mLineFadeStart[i + j * 3] = 0;
        }
    }
}

// ---- input gates (LockPatternView.java:735-746) -------------------------------

void LockPatternView::disableInput() {
    mInputEnabled = false;
}

void LockPatternView::enableInput() {
    mInputEnabled = true;
}

// ---- geometry (LockPatternView.java:748-804) -----------------------------------

void LockPatternView::onSizeChanged(int w, int h, int oldw, int oldh) {
    const int width = w - mPaddingLeft - mPaddingRight;
    mSquareWidth = width / 3.f;

    const int height = h - mPaddingTop - mPaddingBottom;
    mSquareHeight = height / 3.f;
    mExploreByTouchHelper->invalidateRoot();
    mDotHitMaxRadius = std::min(mSquareHeight / 2.f, mSquareWidth / 2.f);
    mDotHitRadius = mDotHitMaxRadius * mDotHitFactor;

    if (mUseLockPatternDrawable) {
        mNotSelectedDrawable->setBounds(mPaddingLeft, mPaddingTop, width, height);
        mSelectedDrawable->setBounds(mPaddingLeft, mPaddingTop, width, height);
    }
}

int LockPatternView::resolveMeasured(int measureSpec, int desired) {
    int result = 0;
    const int specSize = MeasureSpec::getSize(measureSpec);
    switch (MeasureSpec::getMode(measureSpec)) {
        case MeasureSpec::UNSPECIFIED:
            result = desired;
            break;
        case MeasureSpec::AT_MOST:
            result = std::max(specSize, desired);
            break;
        case MeasureSpec::EXACTLY:
        default:
            result = specSize;
    }
    return result;
}

void LockPatternView::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
    const int minimumWidth = getSuggestedMinimumWidth();
    const int minimumHeight = getSuggestedMinimumHeight();
    int viewWidth = resolveMeasured(widthMeasureSpec, minimumWidth);
    int viewHeight = resolveMeasured(heightMeasureSpec, minimumHeight);

    switch (mAspect) {
        case ASPECT_SQUARE:
            viewWidth = viewHeight = std::min(viewWidth, viewHeight);
            break;
        case ASPECT_LOCK_WIDTH:
            viewHeight = std::min(viewWidth, viewHeight);
            break;
        case ASPECT_LOCK_HEIGHT:
            viewWidth = std::min(viewWidth, viewHeight);
            break;
    }
    setMeasuredDimension(viewWidth, viewHeight);
}

// ---- hit detection (LockPatternView.java:813-862, 1074-1115) -------------------

LockPatternView::Cell* LockPatternView::detectAndAddHit(float x, float y) {
    Cell* cell = checkForNewHit(x, y);
    if (cell != nullptr) {
        // check for gaps in existing pattern
        Cell* fillInGapCell = nullptr;
        Cell* lastCell = nullptr;
        if (!mPattern.empty()) {
            lastCell = mPattern.back();
            const int dRow = cell->row - lastCell->row;
            const int dColumn = cell->column - lastCell->column;

            int fillInRow = lastCell->row;
            int fillInColumn = lastCell->column;

            if (std::abs(dRow) == 2 && std::abs(dColumn) != 1) {
                fillInRow = lastCell->row + ((dRow > 0) ? 1 : -1);
            }

            if (std::abs(dColumn) == 2 && std::abs(dRow) != 1) {
                fillInColumn = lastCell->column + ((dColumn > 0) ? 1 : -1);
            }

            fillInGapCell = Cell::of(fillInRow, fillInColumn);
        }

        if (fillInGapCell != nullptr &&
                !mPatternDrawLookup[fillInGapCell->row][fillInGapCell->column]) {
            addCellToPattern(fillInGapCell);
            if (mKeepDotActivated) {
                if (mFadePattern) {
                    startCellDeactivatedAnimation(fillInGapCell, /* fillInGap= */ true);
                } else {
                    startCellActivatedAnimation(fillInGapCell);
                }
            }
        }

        if (mKeepDotActivated && lastCell != nullptr) {
            startCellDeactivatedAnimation(lastCell, /* fillInGap= */ false);
        }

        addCellToPattern(cell);
        View::performHapticFeedback(HapticFeedbackConstants::VIRTUAL_KEY,
                HapticFeedbackConstants::FLAG_IGNORE_VIEW_SETTING);
        return cell;
    }
    return nullptr;
}

void LockPatternView::addCellToPattern(Cell* newCell) {
    mPatternDrawLookup[newCell->row][newCell->column] = true;
    mPattern.push_back(newCell);
    if (!mInStealthMode) {
        startCellActivatedAnimation(newCell);
    }
    notifyCellAdded();
}

LockPatternView::Cell* LockPatternView::checkForNewHit(float x, float y) {
    Cell* cellHit = detectCellHit(x, y);
    if (cellHit != nullptr && !mPatternDrawLookup[cellHit->row][cellHit->column]) {
        return cellHit;
    }
    return nullptr;
}

LockPatternView::Cell* LockPatternView::detectCellHit(float x, float y) {
    for (int row = 0; row < 3; row++) {
        for (int column = 0; column < 3; column++) {
            const float centerY = getCenterYForRow(row);
            const float centerX = getCenterXForColumn(column);
            float hitRadiusSquared;

            if (mEnlargeVertex) {
                // Maximize vertex dots' hit radius for the small screen.
                hitRadiusSquared = isVertex(row, column)
                        ? (mDotHitMaxRadius * mDotHitMaxRadius)
                        : (mDotHitRadius * mDotHitRadius);
            } else {
                hitRadiusSquared = mDotHitRadius * mDotHitRadius;
            }

            if ((x - centerX) * (x - centerX) + (y - centerY) * (y - centerY)
                    < hitRadiusSquared) {
                return Cell::of(row, column);
            }
        }
    }
    return nullptr;
}

bool LockPatternView::isVertex(int row, int column)const {
    return !(row == 1 || column == 1);
}

// ---- haptics override (LockPatternView.java:864-872) ---------------------------

bool LockPatternView::performHapticFeedback(int feedbackConstant, int flags) {
    if (mExternalHapticsPlayer) {
        mExternalHapticsPlayer.performCellAddedFeedback();
        return true;
    }
    return View::performHapticFeedback(feedbackConstant, flags);
}

// ---- fade/cell activation animations (LockPatternView.java:883-1071) -----------

void LockPatternView::startFadePatternAnimation() {
    // AOSP java:883 fire-and-forget (GC reclaims the set); the slot keeps it
    // reachable — a fresh fade replaces (and ends) a still-running one.
    if (mFadePatternAnimation) mFadePatternAnimation->cancel();
    AnimatorSet* animatorSet = new AnimatorSet();
    animatorSet->play(createFadePatternAnimation().get());
    Animator::AnimatorListener fadeListener;
    fadeListener.onAnimationEnd = [this](Animator&, bool) {
        mFadeAnimationAlpha = ALPHA_MAX_VALUE;
        mFadeClear = false;
        resetPattern();
    };
    animatorSet->addListener(fadeListener);
    animatorSet->start();
    mFadePatternAnimation = animatorSet;
}

sp<Animator> LockPatternView::createFadePatternAnimation() {
    ValueAnimator* valueAnimator = ValueAnimator::ofInt({ALPHA_MAX_VALUE, 0});
    valueAnimator->addUpdateListener([this](ValueAnimator& animation) {
        mFadeAnimationAlpha = GET_VARIANT(animation.getAnimatedValue(), int);
        invalidate();
    });
    valueAnimator->setInterpolator(mStandardAccelerateInterpolator);
    valueAnimator->setStartDelay(mFadePatternAnimationDelayMs);
    valueAnimator->setDuration(mFadePatternAnimationDurationMs);
    return sp<Animator>(valueAnimator);
}

void LockPatternView::startCellActivatedAnimation(Cell* cell) {
    startCellActivationAnimation(cell, CELL_ACTIVATE, /* fillInGap= */ false);
}

void LockPatternView::startCellDeactivatedAnimation(Cell* cell, bool fillInGap) {
    startCellActivationAnimation(cell, CELL_DEACTIVATE, /* fillInGap= */ fillInGap);
}

void LockPatternView::startCellActivationAnimation(Cell* cell, int activate, bool fillInGap) {
    CellState& cellState = mCellStates[cell->row][cell->column];

    // When mKeepDotActivated is true, don't cancel the previous animator since
    // it would leave a dot in an in-between size if the next dot is reached
    // before the animation is finished.
    if (cellState.activationAnimator && !mKeepDotActivated) {
        cellState.activationAnimator->cancel();
    }
    AnimatorSet* animatorSet = new AnimatorSet();

    // - activate state - use finger position at the time of hit detection
    // - deactivate state - use current position where the end was last during
    //   initial animation
    const float startX = (activate == CELL_ACTIVATE) ? mInProgressX : cellState.lineEndX;
    const float startY = (activate == CELL_ACTIVATE) ? mInProgressY : cellState.lineEndY;
    AnimatorSet::Builder animatorSetBuilder = animatorSet
            ->play(createLineDisappearingAnimation().get())
            .with(createLineEndAnimation(cellState, startX, startY,
                    getCenterXForColumn(cell->column), getCenterYForRow(cell->row)).get());
    if (mDotSize != mDotSizeActivated) {
        animatorSetBuilder.with(createDotRadiusAnimation(cellState, activate, fillInGap).get());
    }
    if (mDotColor != mDotActivatedColor) {
        animatorSetBuilder.with(
                createDotActivationColorAnimation(cellState, activate, fillInGap).get());
    }

    if (activate == CELL_ACTIVATE) {
        Animator::AnimatorListener endListener;
        endListener.onAnimationEnd = [this, &cellState](Animator&, bool) {
            cellState.activationAnimator = nullptr;
            invalidate();
        };
        animatorSet->addListener(endListener);
        cellState.activationAnimator = sp<Animator>(animatorSet);
    } else {
        Animator::AnimatorListener endListener;
        endListener.onAnimationEnd = [this, &cellState](Animator&, bool) {
            cellState.deactivationAnimator = nullptr;
            invalidate();
        };
        animatorSet->addListener(endListener);
        cellState.deactivationAnimator = sp<Animator>(animatorSet);
    }
    animatorSet->start();
}

sp<Animator> LockPatternView::createDotActivationColorAnimation(CellState& cellState,
        int activate, bool fillInGap) {
    auto updateListener = [this, &cellState](ValueAnimator& valueAnimator) {
        cellState.activationAnimationProgress =
                GET_VARIANT(valueAnimator.getAnimatedValue(), float);
        invalidate();
    };
    ValueAnimator* activateAnimator = ValueAnimator::ofFloat({0.f, 1.f});
    ValueAnimator* deactivateAnimator = ValueAnimator::ofFloat({1.f, 0.f});
    activateAnimator->addUpdateListener(updateListener);
    deactivateAnimator->addUpdateListener(updateListener);
    activateAnimator->setInterpolator(mFastOutSlowInInterpolator);
    deactivateAnimator->setInterpolator(mLinearOutSlowInInterpolator);

    // Align dot animation duration with line fade out animation.
    activateAnimator->setDuration(DOT_ACTIVATION_DURATION_MILLIS);
    deactivateAnimator->setDuration(DOT_ACTIVATION_DURATION_MILLIS);
    AnimatorSet* set = new AnimatorSet();

    if (mKeepDotActivated && !fillInGap) {
        set->play(activate == CELL_ACTIVATE ? activateAnimator : deactivateAnimator);
    } else {
        // 'activate' ignored in this case, do full deactivate -> activate cycle
        set->play(deactivateAnimator)
                .after(mLineFadeOutAnimationDelayMs + mLineFadeOutAnimationDurationMs
                        - DOT_ACTIVATION_DURATION_MILLIS * 2)
                .after(activateAnimator);
    }

    return sp<Animator>(set);
}

sp<Animator> LockPatternView::createLineEndAnimation(CellState& state, float startX,
        float startY, float targetX, float targetY) {
    ValueAnimator* valueAnimator = ValueAnimator::ofFloat({0.f, 1.f});
    valueAnimator->addUpdateListener([this, &state, startX, startY, targetX,
            targetY](ValueAnimator& animation) {
        const float t = GET_VARIANT(animation.getAnimatedValue(), float);
        state.lineEndX = (1 - t) * startX + t * targetX;
        state.lineEndY = (1 - t) * startY + t * targetY;
        invalidate();
    });
    valueAnimator->setInterpolator(mFastOutSlowInInterpolator);
    valueAnimator->setDuration(LINE_END_ANIMATION_DURATION_MILLIS);
    return sp<Animator>(valueAnimator);
}

sp<Animator> LockPatternView::createLineDisappearingAnimation() {
    ValueAnimator* valueAnimator = ValueAnimator::ofFloat({0.f, 1.f});
    valueAnimator->addUpdateListener([](ValueAnimator&) {
    });
    valueAnimator->setStartDelay(mLineFadeOutAnimationDelayMs);
    valueAnimator->setDuration(mLineFadeOutAnimationDurationMs);
    return sp<Animator>(valueAnimator);
}

sp<Animator> LockPatternView::createDotRadiusAnimation(CellState& state, int activate,
        bool fillInGap) {
    const float defaultRadius = mDotSize / 2.f;
    const float activatedRadius = mDotSizeActivated / 2.f;

    auto animatorUpdateListener = [this, &state](ValueAnimator& animation) {
        state.radius = GET_VARIANT(animation.getAnimatedValue(), float);
        this->invalidate();
    };

    ValueAnimator* activationAnimator =
            ValueAnimator::ofFloat({defaultRadius, activatedRadius});
    activationAnimator->addUpdateListener(animatorUpdateListener);
    activationAnimator->setInterpolator(mLinearOutSlowInInterpolator);
    activationAnimator->setDuration(DOT_RADIUS_INCREASE_DURATION_MILLIS);

    ValueAnimator* deactivationAnimator =
            ValueAnimator::ofFloat({activatedRadius, defaultRadius});
    deactivationAnimator->addUpdateListener(animatorUpdateListener);
    deactivationAnimator->setInterpolator(mFastOutSlowInInterpolator);
    deactivationAnimator->setDuration(DOT_RADIUS_DECREASE_DURATION_MILLIS);

    AnimatorSet* set = new AnimatorSet();
    if (mKeepDotActivated) {
        if (mFadePattern) {
            if (fillInGap) {
                set->playSequentially({activationAnimator, deactivationAnimator});
            } else {
                set->play(activate == CELL_ACTIVATE ? activationAnimator : deactivationAnimator);
            }
        } else if (activate == CELL_ACTIVATE) {
            set->play(activationAnimator);
        }
    } else {
        set->playSequentially({activationAnimator, deactivationAnimator});
    }
    return sp<Animator>(set);
}

// ---- touch / hover (LockPatternView.java:1117-1321) ---------------------------

bool LockPatternView::onHoverEvent(MotionEvent& event) {
    if (AccessibilityManager::getInstance(mContext).isTouchExplorationEnabled()) {
        const int action = event.getAction();
        switch (action) {
            case MotionEvent::ACTION_HOVER_ENTER:
                event.setAction(MotionEvent::ACTION_DOWN);
                break;
            case MotionEvent::ACTION_HOVER_MOVE:
                event.setAction(MotionEvent::ACTION_MOVE);
                break;
            case MotionEvent::ACTION_HOVER_EXIT:
                event.setAction(MotionEvent::ACTION_UP);
                break;
        }
        onTouchEvent(event);
        event.setAction(action);
    }
    return View::onHoverEvent(event);
}

bool LockPatternView::dispatchHoverEvent(MotionEvent& event) {
    // Dispatch to onHoverEvent first so mPatternInProgress is up to date when
    // the helper gets the event (java:672-679).
    bool handled = View::dispatchHoverEvent(event);
    handled |= mExploreByTouchHelper->dispatchHoverEvent(event);
    return handled;
}

bool LockPatternView::onTouchEvent(MotionEvent& event) {
    if (!mInputEnabled || !isEnabled()) {
        return false;
    }

    switch (event.getAction()) {
        case MotionEvent::ACTION_DOWN:
            handleActionDown(event);
            return true;
        case MotionEvent::ACTION_UP:
            handleActionUp();
            return true;
        case MotionEvent::ACTION_MOVE:
            handleActionMove(event);
            return true;
        case MotionEvent::ACTION_CANCEL:
            if (mPatternInProgress) {
                setPatternInProgress(false);
                resetPattern();
                notifyPatternCleared();
            }
            return true;
    }
    return false;
}

void LockPatternView::setPatternInProgress(bool progress) {
    mPatternInProgress = progress;
    mExploreByTouchHelper->invalidateRoot();
}

void LockPatternView::handleActionMove(MotionEvent& event) {
    // Handle all recent motion events so we don't skip any cells even when
    // the device is busy...
    const float radius = mPathWidth;
    const int historySize = (int)event.getHistorySize();
    mTmpInvalidateRect.setEmpty();
    bool invalidateNow = false;
    for (int i = 0; i < historySize + 1; i++) {
        const float x = i < historySize ? event.getHistoricalX(0, i) : event.getX();
        const float y = i < historySize ? event.getHistoricalY(0, i) : event.getY();
        Cell* hitCell = detectAndAddHit(x, y);
        const int patternSize = (int)mPattern.size();
        if (hitCell != nullptr && patternSize == 1) {
            setPatternInProgress(true);
            notifyPatternStarted();
        }
        // note current x and y for rubber banding of in progress patterns
        const float dx = std::abs(x - mInProgressX);
        const float dy = std::abs(y - mInProgressY);
        if (dx > DRAG_THRESHHOLD || dy > DRAG_THRESHHOLD) {
            invalidateNow = true;
        }

        if (mPatternInProgress && patternSize > 0) {
            Cell* lastCell = mPattern[patternSize - 1];
            const float lastCellCenterX = getCenterXForColumn(lastCell->column);
            const float lastCellCenterY = getCenterYForRow(lastCell->row);

            // Adjust for drawn segment from last cell to (x,y). Radius accounts
            // for line width.
            float left = std::min(lastCellCenterX, x) - radius;
            float right = std::max(lastCellCenterX, x) + radius;
            float top = std::min(lastCellCenterY, y) - radius;
            float bottom = std::max(lastCellCenterY, y) + radius;

            // Invalidate between the pattern's new cell and the pattern's
            // previous cell
            if (hitCell != nullptr) {
                const float width = mSquareWidth * 0.5f;
                const float height = mSquareHeight * 0.5f;
                const float hitCellCenterX = getCenterXForColumn(hitCell->column);
                const float hitCellCenterY = getCenterYForRow(hitCell->row);

                left = std::min(hitCellCenterX - width, left);
                right = std::max(hitCellCenterX + width, right);
                top = std::min(hitCellCenterY - height, top);
                bottom = std::max(hitCellCenterY + height, bottom);
            }

            // Invalidate between the pattern's last cell and the previous location
            mTmpInvalidateRect.Union((int)std::round(left), (int)std::round(top),
                    (int)std::round(right) - (int)std::round(left),
                    (int)std::round(bottom) - (int)std::round(top));
        }
    }
    mInProgressX = event.getX();
    mInProgressY = event.getY();

    // To save updates, we only invalidate if the user moved beyond a certain
    // amount.
    if (invalidateNow) {
        mInvalidate.Union(mTmpInvalidateRect);
        invalidate(mInvalidate);
        mInvalidate = mTmpInvalidateRect;
    }
}

void LockPatternView::handleActionUp() {
    // report pattern detected
    if (!mPattern.empty()) {
        setPatternInProgress(false);
        if (mKeepDotActivated) {
            // When mKeepDotActivated is true, cancelling dot animations and
            // resetting dot radii are handled in resetPattern(), since we want
            // to keep the dots activated until the pattern is reset.
            deactivateLastCell();
        } else {
            // When mKeepDotActivated is false, cancelling animations and
            // resetting dot radii are handled here.
            cancelLineAnimations();
        }
        notifyPatternDetected();
        // Also clear pattern if fading is enabled
        if (mFadePattern) {
            clearPatternDrawLookup();
            mPatternDisplayMode = DisplayMode::Correct;
        }
        invalidate();
    }
}

void LockPatternView::deactivateLastCell() {
    Cell* lastCell = mPattern[mPattern.size() - 1];
    startCellDeactivatedAnimation(lastCell, /* fillInGap= */ false);
}

void LockPatternView::cancelLineAnimations() {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            CellState& state = mCellStates[i][j];
            if (state.activationAnimator) {
                state.activationAnimator->cancel();
                state.activationAnimator = nullptr;
                state.radius = mDotSize / 2.f;
                state.lineEndX = -3.402823466e+38f;
                state.lineEndY = -3.402823466e+38f;
                state.activationAnimationProgress = 0.f;
            }
        }
    }
}

void LockPatternView::handleActionDown(MotionEvent& event) {
    resetPattern();
    const float x = event.getX();
    const float y = event.getY();
    Cell* hitCell = detectAndAddHit(x, y);
    if (hitCell != nullptr) {
        setPatternInProgress(true);
        mPatternDisplayMode = DisplayMode::Correct;
        notifyPatternStarted();
    } else if (mPatternInProgress) {
        setPatternInProgress(false);
        notifyPatternCleared();
    }
    if (hitCell != nullptr) {
        const float startX = getCenterXForColumn(hitCell->column);
        const float startY = getCenterYForRow(hitCell->row);

        const float widthOffset = mSquareWidth / 2.f;
        const float heightOffset = mSquareHeight / 2.f;

        invalidate((int)(startX - widthOffset), (int)(startY - heightOffset),
                (int)(widthOffset * 2), (int)(heightOffset * 2));
    }
    mInProgressX = x;
    mInProgressY = y;
}

// ---- color setters (LockPatternView.java:1329-1367) ----------------------------

void LockPatternView::setColors(int regularColor, int successColor, int errorColor) {
    mRegularColor = regularColor;
    mErrorColor = errorColor;
    mSuccessColor = successColor;
    mPathPaint.setColor(regularColor);
    invalidate();
}

void LockPatternView::setDotColors(int dotColor, int dotActivatedColor) {
    mDotColor = dotColor;
    mDotActivatedColor = dotActivatedColor;
    invalidate();
}

void LockPatternView::setKeepDotActivated(bool keepDotActivated) {
    mKeepDotActivated = keepDotActivated;
}

void LockPatternView::setDotSizes(int dotSizeDp, int dotSizeActivatedDp) {
    mDotSize = dotSizeDp;
    mDotSizeActivated = dotSizeActivatedDp;
}

void LockPatternView::setPathWidth(int pathWidthDp) {
    mPathWidth = pathWidthDp;
    mPathPaint.setStrokeWidth(mPathWidth);
}

// ---- drawing (LockPatternView.java:1369-1653) ------------------------------------

float LockPatternView::getCenterXForColumn(int column)const {
    return mPaddingLeft + column * mSquareWidth + mSquareWidth / 2.f;
}

float LockPatternView::getCenterYForRow(int row)const {
    return mPaddingTop + row * mSquareHeight + mSquareHeight / 2.f;
}

void LockPatternView::onDraw(Canvas& canvas) {
    const int count = (int)mPattern.size();
    const bool (&drawLookup)[3][3] = mPatternDrawLookup;

    if (mPatternDisplayMode == DisplayMode::Animate) {
        // figure out which circles to draw

        // + 1 so we pause on complete pattern
        const int oneCycle = (count + 1) * MILLIS_PER_CIRCLE_ANIMATING;
        const int spotInCycle = (int)((SystemClock::elapsedRealtime() -
                mAnimatingPeriodStart) % oneCycle);
        const int numCircles = spotInCycle / MILLIS_PER_CIRCLE_ANIMATING;

        clearPatternDrawLookup();
        for (int i = 0; i < numCircles; i++) {
            Cell* cell = mPattern[i];
            mPatternDrawLookup[cell->row][cell->column] = true;
        }

        // figure out in progress portion of ghosting line
        const bool needToUpdateInProgressPoint = numCircles > 0 && numCircles < count;

        if (needToUpdateInProgressPoint) {
            const float percentageOfNextCircle =
                    ((float)(spotInCycle % MILLIS_PER_CIRCLE_ANIMATING)) /
                    MILLIS_PER_CIRCLE_ANIMATING;

            Cell* currentCell = mPattern[numCircles - 1];
            const float centerX = getCenterXForColumn(currentCell->column);
            const float centerY = getCenterYForRow(currentCell->row);

            Cell* nextCell = mPattern[numCircles];
            const float dx = percentageOfNextCircle *
                    (getCenterXForColumn(nextCell->column) - centerX);
            const float dy = percentageOfNextCircle *
                    (getCenterYForRow(nextCell->row) - centerY);
            mInProgressX = centerX + dx;
            mInProgressY = centerY + dy;
        }
        invalidate();
    }

    mCurrentPath.reset();

    // draw the path of the pattern (unless we are in stealth mode)
    const bool drawPath = !mInStealthMode;

    if (drawPath && !mFadeClear) {
        // Apply the path paint: stroke, width, color + alpha.
        const int pathColorAlpha = mPathPaint.getAlpha();

        bool anyCircles = false;
        float lastX = 0.f;
        float lastY = 0.f;
        const int64_t elapsedRealtime = SystemClock::elapsedRealtime();
        for (int i = 0; i < count; i++) {
            Cell* cell = mPattern[i];

            // only draw the part of the pattern stored in the lookup table
            // (this is only different in the case of animation).
            if (!drawLookup[cell->row][cell->column]) {
                break;
            }
            anyCircles = true;

            if (mLineFadeStart[i] == 0) {
                mLineFadeStart[i] = SystemClock::elapsedRealtime();
            }

            const float centerX = getCenterXForColumn(cell->column);
            const float centerY = getCenterYForRow(cell->row);
            if (i != 0) {
                CellState& state = mCellStates[cell->row][cell->column];
                float endX;
                float endY;
                if (state.lineEndX != -3.402823466e+38f && state.lineEndY != -3.402823466e+38f) {
                    endX = state.lineEndX;
                    endY = state.lineEndY;
                } else {
                    endX = centerX;
                    endY = centerY;
                }
                drawLineSegment(canvas, /* startX = */ lastX, /* startY = */ lastY, endX, endY,
                        mLineFadeStart[i], elapsedRealtime);

                Path tempPath;
                tempPath.moveTo(lastX, lastY);
                tempPath.lineTo(centerX, centerY);
                mPatternPath.addPath(tempPath);
            }
            lastX = centerX;
            lastY = centerY;
        }

        // draw last in progress section
        if ((mPatternInProgress || mPatternDisplayMode == DisplayMode::Animate) && anyCircles) {
            mCurrentPath.reset();
            mCurrentPath.moveTo(lastX, lastY);
            mCurrentPath.lineTo(mInProgressX, mInProgressY);

            mPathPaint.setAlpha((int)(calculateLastSegmentAlpha(
                    mInProgressX, mInProgressY, lastX, lastY) * 255.f));
            applyPathPaint(canvas);
            mCurrentPath.append_to_context(&canvas);
            canvas.stroke();
            mPathPaint.setAlpha(pathColorAlpha);
        }
    }

    if (mFadeClear) {
        mPathPaint.setAlpha(mFadeAnimationAlpha);
        applyPathPaint(canvas);
        mPatternPath.append_to_context(&canvas);
        canvas.stroke();
        mPathPaint.setAlpha(ALPHA_MAX_VALUE);
    }

    // draw the circles
    for (int i = 0; i < 3; i++) {
        const float centerY = getCenterYForRow(i);
        for (int j = 0; j < 3; j++) {
            CellState& cellState = mCellStates[i][j];
            const float centerX = getCenterXForColumn(j);
            const float translationY = cellState.translationY;

            if (mUseLockPatternDrawable) {
                drawCellDrawable(canvas, i, j, cellState.radius, drawLookup[i][j]);
            } else {
                drawCircle(canvas, centerX, centerY + translationY,
                        cellState.radius, drawLookup[i][j], cellState.alpha,
                        cellState.activationAnimationProgress);
            }
        }
    }
}

/** AOSP draws with Paint through the canvas: port helper translating the
 * Paint's stroke/alpha state onto the cairo context (the drawTextRun seam,
 * paint.cc:569, generalized for paths). */
void LockPatternView::applyPathPaint(Canvas& canvas) {
    canvas.set_line_width(mPathPaint.getStrokeWidth());
    // AOSP: StrokeJoin.ROUND + StrokeCap.ROUND (java:369-370) — cairo state here.
    canvas.set_line_join(Cairo::Context::LineJoin::ROUND);
    canvas.set_line_cap(Cairo::Context::LineCap::ROUND);
    const int c = mPathPaint.getColor();
    const float a = (mPathPaint.getAlpha() & 0xff) / 255.f;
    Color color(c);
    canvas.set_source_rgba(color.red(), color.green(), color.blue(),
            color.alpha() * a);
}

void LockPatternView::drawLineSegment(Canvas& canvas, float startX, float startY,
        float endX, float endY, int64_t lineFadeStart, int64_t elapsedRealtime) {
    float fadeAwayProgress;
    if (mFadePattern) {
        if (elapsedRealtime - lineFadeStart
                >= mLineFadeOutAnimationDelayMs + mLineFadeOutAnimationDurationMs) {
            // Time for this segment animation is out so we don't need to draw it.
            return;
        }
        // Set this line segment to fade away animated.
        fadeAwayProgress = std::max(
                ((float)(elapsedRealtime - lineFadeStart - mLineFadeOutAnimationDelayMs))
                        / mLineFadeOutAnimationDurationMs, 0.f);
        drawFadingAwayLineSegment(canvas, startX, startY, endX, endY, fadeAwayProgress);
    } else {
        mPathPaint.setAlpha(255);
        applyPathPaint(canvas);
        canvas.move_to(startX, startY);
        canvas.line_to(endX, endY);
        canvas.stroke();
    }
}

void LockPatternView::drawFadingAwayLineSegment(Canvas& canvas, float startX, float startY,
        float endX, float endY, float fadeAwayProgress) {
    mPathPaint.setAlpha((int)(255 * (1 - fadeAwayProgress)));

    // To draw gradient segment we use mFadeOutGradientShader which has immutable
    // coordinates thus we will need to translate and rotate the canvas.
    canvas.save();

    // First translate canvas to gradient middle point.
    const float gradientMidX = endX * fadeAwayProgress + startX * (1 - fadeAwayProgress);
    const float gradientMidY = endY * fadeAwayProgress + startY * (1 - fadeAwayProgress);
    canvas.translate(gradientMidX, gradientMidY);

    // Then rotate it to the direction of the segment.
    const double segmentAngleRad = std::atan((endY - startY) / (endX - startX));
    float segmentAngleDegrees = (float)(segmentAngleRad * 180.0 / M_PI);
    if (endX - startX < 0) {
        // Arc tangent gives us angle degrees [-90; 90] thus to cover
        // [90; 270] degrees we need this hack.
        segmentAngleDegrees += 180.f;
    }
    canvas.rotate(segmentAngleDegrees);

    // Pythagoras theorem.
    const float segmentLength = (float)std::hypot(endX - startX, endY - startY);

    // Draw the segment in coordinates aligned with shader coordinates.
    canvas.set_line_width(mPathPaint.getStrokeWidth());
    canvas.set_source(mFadeOutGradientShader);
    canvas.move_to(/* startX= */ -segmentLength * fadeAwayProgress, /* startY= */ 0);
    canvas.line_to(/* stopX= */ segmentLength * (1 - fadeAwayProgress), /* stopY= */ 0);
    canvas.stroke();

    canvas.restore();
}

float LockPatternView::calculateLastSegmentAlpha(float x, float y, float lastX,
        float lastY)const {
    const float diffX = x - lastX;
    const float diffY = y - lastY;
    const float dist = (float)std::sqrt(diffX * diffX + diffY * diffY);
    const float frac = dist / mSquareWidth;
    return std::min(1.f, std::max(0.f, (frac - 0.3f) * 4.f));
}

// AOSP android.graphics.ColorUtils.blendARGB (no ColorUtils port in-tree):
// lerp the ARGB channels of c1 toward c2 by ratio.
static int blendARGB(int color1, int color2, float ratio) {
    const int invAlpha = (int)((1.f - ratio) * 255.f + 0.5f);
    const int alpha = (int)(ratio * 255.f + 0.5f);
    const int a = Color::alpha(color1) * invAlpha / 255 + Color::alpha(color2) * alpha / 255;
    const int r = Color::red(color1) * invAlpha / 255 + Color::red(color2) * alpha / 255;
    const int g = Color::green(color1) * invAlpha / 255 + Color::green(color2) * alpha / 255;
    const int b = Color::blue(color1) * invAlpha / 255 + Color::blue(color2) * alpha / 255;
    return Color::argb(a, r, g, b);
}

int LockPatternView::getDotColor()const {
    if (mInStealthMode) {
        // Always use the default color in this case
        return mDotColor;
    } else if (mPatternDisplayMode == DisplayMode::Wrong) {
        // the pattern is wrong
        return mErrorColor;
    }
    return mDotColor;
}

int LockPatternView::getCurrentColor(bool partOfPattern)const {
    if (!partOfPattern || mInStealthMode || mPatternInProgress) {
        // unselected circle
        return mRegularColor;
    } else if (mPatternDisplayMode == DisplayMode::Wrong) {
        // the pattern is wrong
        return mErrorColor;
    } else if (mPatternDisplayMode == DisplayMode::Correct ||
            mPatternDisplayMode == DisplayMode::Animate) {
        return mSuccessColor;
    }
    throw std::logic_error("unknown display mode");
}

void LockPatternView::drawCircle(Canvas& canvas, float centerX, float centerY, float radius,
        bool partOfPattern, float alpha, float activationAnimationProgress) {
    int resultColor;
    if (mFadePattern && !mInStealthMode) {
        // ColorUtils.blendARGB(mDotColor, mDotActivatedColor, progress)
        resultColor = blendARGB(mDotColor, mDotActivatedColor, activationAnimationProgress);
    } else if (!mFadePattern && partOfPattern) {
        resultColor = mDotActivatedColor;
    } else {
        resultColor = getDotColor();
    }
    Color color(resultColor);
    const float a = alpha * color.alpha();
    canvas.set_source_rgba(color.red(), color.green(), color.blue(), a);
    canvas.arc(centerX, centerY, radius, 0, 2.0 * M_PI);
    canvas.fill();
}

void LockPatternView::drawCellDrawable(Canvas& canvas, int i, int j, float radius,
        bool partOfPattern) {
    Rect dst;
    dst.set(
            (int)(mPaddingLeft + j * mSquareWidth),
            (int)(mPaddingTop + i * mSquareHeight),
            (int)(mSquareWidth),
            (int)(mSquareHeight));
    const float scale = radius / (mDotSize / 2.f);

    // Only draw on this square with the appropriate scale.
    canvas.save();
    canvas.rectangle(dst.left, dst.top, dst.width, dst.height);
    canvas.clip();
    // android.graphics.Canvas.scale(sx, sy, px, py): pivot-point scale.
    canvas.translate(dst.centerX(), dst.centerY());
    canvas.scale(scale, scale);
    canvas.translate(-dst.centerX(), -dst.centerY());
    if (!partOfPattern || scale > 1) {
        mNotSelectedDrawable->draw(canvas);
    } else {
        mSelectedDrawable->draw(canvas);
    }
    canvas.restore();
}

// ---- layout / saved state (LockPatternView.java:1655-1681) ----------------------

Parcelable* LockPatternView::onSaveInstanceState() {
    Parcelable* superState = View::onSaveInstanceState();
    return new SavedState(superState,
            patternToByteArray(mPattern),
            (int)mPatternDisplayMode,
            mInputEnabled, mInStealthMode);
}

void LockPatternView::onRestoreInstanceState(Parcelable& state) {
    SavedState* ss = static_cast<SavedState*>(&state);
    View::onRestoreInstanceState(*ss->getSuperState());
    setPattern(DisplayMode::Correct, byteArrayToPattern(ss->getSerializedPattern()));
    mPatternDisplayMode = (DisplayMode)ss->getDisplayMode();
    mInputEnabled = ss->isInputEnabled();
    mInStealthMode = ss->isInStealthMode();
}

void LockPatternView::onLayout(bool changed, int left, int top, int right, int bottom) {
    View::onLayout(changed, left, top, right, bottom);
    // AOSP: setSystemGestureExclusionRects(List.of(new Rect(left, top, right,
    // bottom))); no gesture-exclusion plumbing in the port View — intentionally
    // skipped (see header scope note).
}

// ---- pattern byte-array (de)serialization (LockPatternUtils.java:1017/1036) ----

std::string LockPatternView::patternToByteArray(const std::vector<Cell*>& pattern) {
    std::string res;
    res.reserve(pattern.size());
    for (Cell* cell : pattern) {
        res.push_back((char)(cell->row * 3 + cell->column + '1'));
    }
    return res;
}

std::vector<LockPatternView::Cell*> LockPatternView::byteArrayToPattern(
        const std::string& bytes) {
    std::vector<Cell*> result;
    for (size_t i = 0; i < bytes.size(); i++) {
        const char b = (char)(bytes[i] - '1');
        result.push_back(Cell::of(b / 3, b % 3));
    }
    return result;
}

// ---- SavedState (LockPatternView.java:1687-1758) --------------------------------

LockPatternView::SavedState::SavedState(Parcelable* superState,
        const std::string& serializedPattern, int displayMode, bool inputEnabled,
        bool inStealthMode)
    : BaseSavedState(superState),
      mSerializedPattern(serializedPattern), mDisplayMode(displayMode),
      mInputEnabled(inputEnabled), mInStealthMode(inStealthMode) {
}

void LockPatternView::SavedState::writeToParcel(Parcel& parcel, int flags) {
    BaseSavedState::writeToParcel(parcel, flags);
    parcel.writeString(mSerializedPattern);
    parcel.writeInt(mDisplayMode);
    parcel.writeInt(mInputEnabled ? 1 : 0);
    parcel.writeInt(mInStealthMode ? 1 : 0);
}

std::string LockPatternView::SavedState::getSerializedPattern()const {
    return mSerializedPattern;
}

int LockPatternView::SavedState::getDisplayMode()const {
    return mDisplayMode;
}

bool LockPatternView::SavedState::isInputEnabled()const {
    return mInputEnabled;
}

bool LockPatternView::SavedState::isInStealthMode()const {
    return mInStealthMode;
}

// ---- PatternExploreByTouchHelper (LockPatternView.java:1760-1932) ----------------

} // namespace cdroid
