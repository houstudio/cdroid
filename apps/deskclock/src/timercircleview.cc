#include <timercircleview.h>

#include <R.h>

#include <cmath>

#include <content/resources.h>
#include <core/context.h>

#include <timer.h>
#include <utils.h>

using namespace ::deskclock;

namespace cdroid {
namespace deskclock {

TimerCircleView::TimerCircleView(Context* context, const AttributeSet* attrs)
    : View(context, attrs) {
    Resources& resources = context->getResources();
    const float dotDiameter = resources.getDimension(::deskclock::R::dimen::circletimer_dot_size);

    mDotRadius = dotDiameter / 2.0f;
    mStrokeSize = resources.getDimension(::deskclock::R::dimen::circletimer_circle_size);
    mRadiusOffset = Utils::calculateRadiusOffset(mStrokeSize, dotDiameter, 0.0f);

    // Self re-arm of the running ring (see onDraw). The delayed message lives
    // on the tree's shared Handler and is NOT purged when this view goes
    // away, so it captures the view's alive flag and checks it the standard
    // way (lock() AND the flag value: ~View flips the flag FIRST, while the
    // memory is still there — expired() alone misses that window).
    mRedrawRunnable = [this, alive = getAliveFlag()]() {
        const std::shared_ptr<bool> flag = alive.lock();
        if (flag && *flag) postInvalidateOnAnimation();
    };
    mRemainderColor = 0xFFFFFFFF; // Color.WHITE
    // Upstream: ThemeUtils.resolveColor(context, R.attr.colorAccent). Like the
    // other DeskClock views, resolve through obtainStyledAttributes: the theme
    // colorAccent is a reference and Theme.resolveAttribute flattens references
    // to pool values (TypedValue.data with resourceId=0) that are transparent
    // when consumed as ARGB.
    mCompletedColor = 0xFFDA4336;
    {
        const uint32_t attrs[] = {0x01010435 /* android:colorAccent */, 0};
        auto ta = context->obtainStyledAttributes(attrs);
        if (ta != nullptr) {
            mCompletedColor = (int) ta->getColor(0, (uint32_t) mCompletedColor);
        }
    }
}

void TimerCircleView::update(const data::Timer& timer) {
    // Upstream invalidates when the Timer instance changes; the by-value model
    // hands out copies, so key the identity check on the timer id and refresh
    // the snapshot every call (onDraw advances the arc off the stored value).
    const bool changed = !mHasTimer || mTimer.id != timer.id;
    mTimer = timer;
    mHasTimer = true;
    if (changed) {
        postInvalidateOnAnimation();
    }
}

void TimerCircleView::onDraw(Canvas& canvas) {
    if (!mHasTimer) {
        return;
    }

    // Compute the size and location of the circle to be drawn.
    const float xCenter = getWidth() / 2.0f;
    const float yCenter = getHeight() / 2.0f;
    const float radius = std::min(xCenter, yCenter) - mRadiusOffset;

    canvas.set_line_width(mStrokeSize);
    const double toRad = M_PI / 180.0;

    // If the timer is reset, draw a simple white circle.
    float redPercent;
    if (mTimer.isReset()) {
        // Draw a complete white circle; no red arc required.
        canvas.set_color(mRemainderColor);
        canvas.arc(xCenter, yCenter, radius, 0.0, 2.0 * M_PI);
        canvas.stroke();

        // Red percent is 0 since no timer progress has been made.
        redPercent = 0.0f;
    } else if (mTimer.isExpired()) {
        canvas.set_color(mCompletedColor);

        // Draw a complete accent circle; no white arc required.
        canvas.arc(xCenter, yCenter, radius, 0.0, 2.0 * M_PI);
        canvas.stroke();

        // Red percent is 1 since the timer has expired.
        redPercent = 1.0f;
    } else {
        // Draw a combination of accent and white arcs to create a circle.
        redPercent = std::min(1.0f,
                (float) mTimer.getElapsedTime() / (float) mTimer.totalLength);
        const float whitePercent = 1.0f - redPercent;

        // Draw a white arc to indicate the amount of timer that remains.
        canvas.set_color(mRemainderColor);
        {
            const double start = (270.0 + redPercent * 360.0) * toRad;
            const double end = start + whitePercent * 360.0 * toRad;
            canvas.arc(xCenter, yCenter, radius, start, end);
            canvas.stroke();
        }

        // Draw an accent arc to indicate the amount of timer completed.
        canvas.set_color(mCompletedColor);
        {
            const double start = 270.0 * toRad;
            const double end = start + redPercent * 360.0 * toRad;
            canvas.arc(xCenter, yCenter, radius, start, end);
            canvas.stroke();
        }
    }

    // Draw an accent dot to indicate current progress through the timer.
    const double dotAngleDegrees = 270.0 - redPercent * 360.0;
    const double dotAngleRadians = dotAngleDegrees * toRad;
    const double dotX = xCenter + radius * cos(dotAngleRadians);
    const double dotY = yCenter + radius * sin(dotAngleRadians);
    canvas.set_color(mCompletedColor);
    canvas.arc(dotX, dotY, mDotRadius, 0.0, 2.0 * M_PI);
    canvas.fill();

    if (mTimer.isRunning()) {
        /* Port-tax (no display lists / no VSYNC compositor): upstream
         * re-invalidates this view on every animation frame and the framework
         * redraws only its display list. Here every frame is a full-window
         * traversal + compose (measured: this one self-driven view was 92%
         * of the idle traversals — ~7.6 full window redraws/s while the
         * timer page merely sits on screen). The ring shows a countdown of
         * minutes to hours: the dot covers a whole revolution in
         * totalLength, far under a degree per second, so once a second is
         * visually continuous motion. The re-arm is a delayed message on the
         * tree's shared Handler, which outlives this view (no GC): mRedrawRunnable
         * checks the view's alive flag before touching it. */
        postDelayed(mRedrawRunnable, REDRAW_PERIOD_RUNNING);
    }
}

} // namespace deskclock

typedef cdroid::deskclock::TimerCircleView TimerCircleView;
DECLARE_WIDGET2(TimerCircleView, "TimerCircleView");

} // namespace cdroid
