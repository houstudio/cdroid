/*********************************************************************************
 * Legacy transform animations — ports of the four android.view.animation.cts
 * transform suites (CTS root: tests/tests/view/src/android/view/animation/cts/):
 *
 *   AlphaAnimationTest.java     (testConstructor, testWillChangeBounds,
 *                                testWillChangeTransformationMatrix,
 *                                testApplyTransformation)
 *   RotateAnimationTest.java    (testConstructors, testRotateAgainstOrigin,
 *                                testRotateAgainstPoint)
 *   ScaleAnimationTest.java     (testConstructors, testApplyTransformation,
 *                                testApplyTransformationIndirectly)
 *   TranslateAnimationTest.java (testConstructors, testApplyTransformation,
 *                                testInitialize, testComplexNumbers)
 *
 * Fixture tier: every case is pure accessor / matrix math — detached. The CTS
 * ActivityTestRule legs contribute only two things:
 *   - the anim_window / anim_window_parent layout (res/layout/anim_layout.xml:
 *     a match_parent LinearLayout wrapping a 100dip x 20dip TextView). Only
 *     the resolved view dimensions feed Animation.initialize() and the
 *     expected pivots, so the port lays the same tree out at fixed pixel
 *     sizes, detached (density- and frame-clock-independent; dip at the
 *     runtime density would rescale both sides of every assert equally).
 *   - AnimationTestUtils.assertRunAnimation (view.startAnimation +
 *     PollingCheck until hasEnded). Its only lasting effect on the asserts is
 *     latching a real mStartTime; the view-driven run cannot be replayed in
 *     the port because CDROID views OWN and free their current animation once
 *     it ends (ViewGroup::finishAnimatingView -> View::clearAnimation), which
 *     would turn the CTS's post-run getTransformation() sampling into a
 *     use-after-free. The AOSP-visible equivalent — Animation.setStartTime() —
 *     pins the same timeline deterministically (View.startAnimation ->
 *     Animation.start() -> setStartTime(START_ON_FIRST_FRAME); the first drawn
 *     getTransformation() then latches that frame). Every CTS sampling point
 *     (startTime, startTime + DURATION/2, startTime + DURATION) is replayd
 *     1:1, and every transformation.clear() the CTS makes (or omits) is kept.
 *
 * Matrix asserts read Transformation::getMatrix() (Cairo::Matrix = the affine
 * six): AOSP Matrix MSCALE_X/MSKEW_X/MSKEW_Y/MSCALE_Y/MTRANS_X/MTRANS_Y map to
 * xx/xy/yx/yy/x0/y0 (Matrix.getValues' trailing perspective constants
 * 0/0/1 have no affine counterpart). Expected matrices are computed from
 * android.graphics.Matrix.setRotate / setSinCos semantics, independent of the
 * code under test.
 *
 * EXPECTED REDS — do not "fix" by adjusting expectations; they pin port
 * divergences from AOSP's overwrite-semantics Matrix.setRotate/setScale:
 *   - RotateAnimationTest.RotateAgainstOrigin / RotateAgainstPoint: the port
 *     feeds raw degrees into Cairo::Matrix::rotate (a RADIANS api; AOSP's
 *     setRotate takes degrees — cf. RotateDrawable, which converts with
 *     MathUtils::toRadians), and pre-concats instead of overwriting, so the
 *     mid/end samples land at 45/90 radians, not degrees.
 *   - ScaleAnimationTest.ApplyTransformation / .ApplyTransformationIndirectly:
 *     the port pre-concats translate/scale/translate instead of AOSP's setScale
 *     overwrite, so back-to-back samples on one Transformation accumulate
 *     (yy after the 0.5 sample is 3.3 * 3.0, not 3.3).
 * The t=0 / start-time samples of the red cases do pass; AOSP expectations are
 * asserted throughout.
 *********************************************************************************/
#include <gtest/gtest.h>
#include <cmath>
#include <memory>

#include <core/app.h>
#include <core/attributeset.h>
#include <core/systemclock.h>
#include <core/xmlpullparser.h>
#include <animation/animation.h>
#include <animation/animationutils.h>
#include <animation/alphaanimation.h>
#include <animation/rotateanimation.h>
#include <animation/scaleanimation.h>
#include <animation/translateanimation.h>
#include <animation/transformation.h>
#include <animation/interpolators.h>
#include <content/resources.h>
#include <content/typedvalue.h>
#include <view/view.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include "guienvironment.h"
#include "R.h"

using namespace cdroid;

namespace {

constexpr int64_t DURATION = 1000;   // CTS Rotate/Scale/TranslateAnimationTest

// XmlUtils.beginDocument(parser, expectedRoot): walk to the first START_TAG so
// the parser's attribute view (the CTS's Xml.asAttributeSet(parser)) is live.
int beginDocument(XmlPullParser& parser) {
    int type;
    while (((type = parser.next()) != XmlPullParser::START_TAG)
            && (type != XmlPullParser::END_DOCUMENT)) {}
    return type;
}

// The CTS activity layout: R.id.anim_window_parent (match_parent LinearLayout)
// wrapping R.id.anim_window (100dip x 20dip TextView). Fixed pixel sizes; see
// the file header. Heap-allocated so the teardown order (detach child, free
// parent, free child) is explicit — CDROID parents delete the children they
// still hold at destruction.
class AnimWindowLayout {
public:
    LinearLayout* parent;   // anim_window_parent
    TextView* animWindow;   // anim_window
    explicit AnimWindowLayout(Context* ctx, int parentWidth = 240, int parentHeight = 320) {
        parent = new LinearLayout(ctx);
        animWindow = new TextView(ctx);
        parent->addView(animWindow, new ViewGroup::LayoutParams(100, 20));
        parent->measure(View::MeasureSpec::makeMeasureSpec(parentWidth, View::MeasureSpec::EXACTLY),
                        View::MeasureSpec::makeMeasureSpec(parentHeight, View::MeasureSpec::EXACTLY));
        parent->layout(0, 0, parentWidth, parentHeight);
    }
    ~AnimWindowLayout() {
        parent->removeAllViews();
        delete parent;
        delete animWindow;
    }
};

// CTS My*Animation pattern: expose the protected applyTransformation by
// overriding it public and forwarding to super.
class MyAlphaAnimation : public AlphaAnimation {
public:
    MyAlphaAnimation(float fromAlpha, float toAlpha) : AlphaAnimation(fromAlpha, toAlpha) {}
    void applyTransformation(float interpolatedTime, Transformation& t) override {
        AlphaAnimation::applyTransformation(interpolatedTime, t);
    }
};

class MyRotateAnimation : public RotateAnimation {
public:
    MyRotateAnimation(float fromDegrees, float toDegrees)
        : RotateAnimation(fromDegrees, toDegrees) {}
    MyRotateAnimation(float fromDegrees, float toDegrees, float pivotX, float pivotY)
        : RotateAnimation(fromDegrees, toDegrees, pivotX, pivotY) {}
    MyRotateAnimation(float fromDegrees, float toDegrees, int pivotXType, float pivotXValue,
            int pivotYType, float pivotYValue)
        : RotateAnimation(fromDegrees, toDegrees, pivotXType, pivotXValue, pivotYType, pivotYValue) {}
    void applyTransformation(float interpolatedTime, Transformation& t) override {
        RotateAnimation::applyTransformation(interpolatedTime, t);
    }
};

class MyScaleAnimation : public ScaleAnimation {
public:
    MyScaleAnimation(float fromX, float toX, float fromY, float toY,
            float pivotXValue, float pivotYValue)
        : ScaleAnimation(fromX, toX, fromY, toY, pivotXValue, pivotYValue) {}
    void applyTransformation(float interpolatedTime, Transformation& t) override {
        ScaleAnimation::applyTransformation(interpolatedTime, t);
    }
};

class MyTranslateAnimation : public TranslateAnimation {
public:
    MyTranslateAnimation(float fromXDelta, float toXDelta, float fromYDelta, float toYDelta)
        : TranslateAnimation(fromXDelta, toXDelta, fromYDelta, toYDelta) {}
    void applyTransformation(float interpolatedTime, Transformation& t) override {
        TranslateAnimation::applyTransformation(interpolatedTime, t);
    }
};

// android.graphics.Matrix.setRotate(degrees[, px, py]) via setSinCos: the
// reference the CTS builds its expected matrices with (Matrix.java).
Cairo::Matrix matrixSetRotate(float degrees, float px = 0.f, float py = 0.f) {
    const float rad = degrees * static_cast<float>(M_PI) / 180.f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    Cairo::Matrix m;
    m.xx = c;   // MSCALE_X
    m.yx = s;   // MSKEW_Y
    m.xy = -s;  // MSKEW_X
    m.yy = c;   // MSCALE_Y
    m.x0 = px - c * px + s * py;    // MTRANS_X
    m.y0 = py - s * px - c * py;    // MTRANS_Y
    return m;
}

// CTS assertMatrixEquals: compare the full Matrix (9 values; the affine six
// here — see the file header for the field mapping).
void assertMatrixEquals(const Cairo::Matrix& expected, const Cairo::Matrix& actual, float delta) {
    EXPECT_NEAR(expected.xx, actual.xx, delta);
    EXPECT_NEAR(expected.yx, actual.yx, delta);
    EXPECT_NEAR(expected.xy, actual.xy, delta);
    EXPECT_NEAR(expected.yy, actual.yy, delta);
    EXPECT_NEAR(expected.x0, actual.x0, delta);
    EXPECT_NEAR(expected.y0, actual.y0, delta);
}

} // namespace

// ---------------------------------------------------------------------------
// AlphaAnimationTest
// ---------------------------------------------------------------------------
class AlphaAnimationTest : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    App& app() { return App::getInstance(); }
};

// CTS testConstructor.
TEST_F(AlphaAnimationTest, Constructor) {
    // mContext.getResources().getAnimation(R.anim.alpha) + Xml.asAttributeSet
    auto parser = app().getResources().getAnimation(gui_test::R::anim::alpha);
    ASSERT_NE(parser, nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));
    const AttributeSet& attrs = *parser;
    AlphaAnimation a(&app(), attrs);

    AlphaAnimation b(0.0f, 1.0f);
}

// CTS testWillChangeBounds (null AttributeSet arm: the port's animation ctors
// take const AttributeSet&, and the framework's own AOSP-null convention is a
// default-constructed base — every lookup returns the empty default).
TEST_F(AlphaAnimationTest, WillChangeBounds) {
    AttributeSet noAttrs;
    AlphaAnimation animation(&app(), noAttrs);
    EXPECT_FALSE(animation.willChangeBounds());
}

// CTS testWillChangeTransformationMatrix.
TEST_F(AlphaAnimationTest, WillChangeTransformationMatrix) {
    AlphaAnimation animation(0.0f, 0.5f);
    EXPECT_FALSE(animation.willChangeTransformationMatrix());
}

// CTS testApplyTransformation.
TEST_F(AlphaAnimationTest, ApplyTransformation) {
    MyAlphaAnimation animation(0.0f, 1.0f);
    Transformation transformation;
    EXPECT_NEAR(1.0f, transformation.getAlpha(), 0.0001f);

    animation.applyTransformation(0.0f, transformation);
    EXPECT_NEAR(0.0f, transformation.getAlpha(), 0.0001f);

    animation.applyTransformation(0.5f, transformation);
    EXPECT_NEAR(0.5f, transformation.getAlpha(), 0.0001f);

    animation.applyTransformation(1.0f, transformation);
    EXPECT_NEAR(1.0f, transformation.getAlpha(), 0.0001f);

    // AOSP reassigns the reference here (animation = new MyAlphaAnimation);
    // an Animation has no value-assign semantics (Java never did, and the
    // refcount base deletes the implicit operator=), so the second phase
    // gets its own stack instance.
    MyAlphaAnimation secondAnimation(0.2f, 0.9f);
    transformation = Transformation();
    EXPECT_NEAR(1.0f, transformation.getAlpha(), 0.0001f);

    secondAnimation.applyTransformation(0.0f, transformation);
    EXPECT_NEAR(0.2f, transformation.getAlpha(), 0.0001f);

    secondAnimation.applyTransformation(0.5f, transformation);
    EXPECT_NEAR(0.55f, transformation.getAlpha(), 0.0001f);

    secondAnimation.applyTransformation(1.0f, transformation);
    EXPECT_NEAR(0.9f, transformation.getAlpha(), 0.0001f);
}

// ---------------------------------------------------------------------------
// RotateAnimationTest
// ---------------------------------------------------------------------------
namespace rotate_consts {
constexpr float ROTATE_DELTA = 0.001f;
constexpr float FROM_DEGREE = 0.0f;
constexpr float TO_DEGREE = 90.0f;
} // namespace rotate_consts

class RotateAnimationTest : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    App& app() { return App::getInstance(); }
};

// CTS testConstructors.
TEST_F(RotateAnimationTest, Constructors) {
    using namespace rotate_consts;
    // Test with null AttributeSet
    AttributeSet noAttrs;
    RotateAnimation nullArms(&app(), noAttrs);

    auto parser = app().getResources().getAnimation(gui_test::R::anim::anim_rotate);
    ASSERT_NE(parser, nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));   // assertNotNull(attr)
    // Test with real AttributeSet
    const AttributeSet& attrs = *parser;
    RotateAnimation xmlArms(&app(), attrs);

    // RotateAnimation(float, float), plus negative input values
    RotateAnimation c(0.6f, 0.6f);
    RotateAnimation d(-0.6f, -0.6f);

    // RotateAnimation(float, float, float, float), plus negative input values
    RotateAnimation e(0.6f, 0.6f, 0.6f, 0.6f);
    RotateAnimation f(-0.6f, -0.6f, -0.6f, -0.6f);

    // RotateAnimation(float, float, int, float, int, float), plus negatives
    RotateAnimation g(0.6f, 0.6f, Animation::ABSOLUTE, 0.6f,
            Animation::ABSOLUTE, 0.6f);
    RotateAnimation h(-0.6f, -0.6f, Animation::ABSOLUTE, -0.6f,
            Animation::ABSOLUTE, -0.6f);
}

// CTS testRotateAgainstOrigin. EXPECTED RED at the mid/end samples (port
// degrees/radians + preconcat divergences — see the file header).
TEST_F(RotateAnimationTest, RotateAgainstOrigin) {
    using namespace rotate_consts;
    AnimWindowLayout f(&app());
    Transformation transformation;
    // Test when mPivot x and y equal to 0.
    MyRotateAnimation rotateAnimation(FROM_DEGREE, TO_DEGREE);
    rotateAnimation.setDuration(DURATION);
    LinearInterpolator linear;
    rotateAnimation.setInterpolator(&linear);

    EXPECT_FALSE(rotateAnimation.isInitialized());
    rotateAnimation.initialize(f.animWindow->getWidth(), f.animWindow->getHeight(),
            f.parent->getWidth(), f.parent->getHeight());
    EXPECT_TRUE(rotateAnimation.isInitialized());

    // assertRunAnimation -> deterministic start-time latch (file header).
    rotateAnimation.setStartTime(SystemClock::uptimeMillis());
    const int64_t startTime = rotateAnimation.getStartTime();

    Cairo::Matrix expectedMatrix = matrixSetRotate(FROM_DEGREE);
    rotateAnimation.getTransformation(startTime, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    transformation.clear();
    rotateAnimation.applyTransformation(0.0f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);

    expectedMatrix = matrixSetRotate((FROM_DEGREE + TO_DEGREE) / 2);
    rotateAnimation.getTransformation(startTime + DURATION / 2, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    transformation.clear();
    rotateAnimation.applyTransformation(0.5f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);

    expectedMatrix = matrixSetRotate(TO_DEGREE);
    rotateAnimation.getTransformation(startTime + DURATION, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    rotateAnimation.applyTransformation(1.0f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
}

// CTS testRotateAgainstPoint. EXPECTED RED at the mid/end samples (same port
// divergences — see the file header).
TEST_F(RotateAnimationTest, RotateAgainstPoint) {
    using namespace rotate_consts;
    AnimWindowLayout f(&app());
    Transformation transformation;
    const float pivotX = 0.2f;
    const float pivotY = 0.2f;
    const float actualPivotX = pivotX * f.parent->getWidth();
    const float actualPivotY = pivotY * f.animWindow->getHeight();
    // Test when mPivot x and y are not origin
    MyRotateAnimation rotateAnimation(FROM_DEGREE, TO_DEGREE,
            Animation::RELATIVE_TO_PARENT, pivotX, Animation::RELATIVE_TO_SELF, pivotY);
    rotateAnimation.setDuration(DURATION);
    LinearInterpolator linear;
    rotateAnimation.setInterpolator(&linear);

    EXPECT_FALSE(rotateAnimation.isInitialized());
    rotateAnimation.initialize(f.animWindow->getWidth(), f.animWindow->getHeight(),
            f.parent->getWidth(), f.parent->getHeight());
    EXPECT_TRUE(rotateAnimation.isInitialized());

    rotateAnimation.setStartTime(SystemClock::uptimeMillis());
    const int64_t startTime = rotateAnimation.getStartTime();

    Cairo::Matrix expectedMatrix = matrixSetRotate(FROM_DEGREE, actualPivotX, actualPivotY);
    rotateAnimation.getTransformation(startTime, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    transformation.clear();
    rotateAnimation.applyTransformation(0.0f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);

    expectedMatrix = matrixSetRotate((FROM_DEGREE + TO_DEGREE) / 2, actualPivotX, actualPivotY);
    rotateAnimation.getTransformation(startTime + DURATION / 2, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    transformation.clear();
    rotateAnimation.applyTransformation(0.5f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);

    expectedMatrix = matrixSetRotate(TO_DEGREE, actualPivotX, actualPivotY);
    rotateAnimation.getTransformation(startTime + DURATION, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
    transformation.clear();
    rotateAnimation.applyTransformation(1.0f, transformation);
    assertMatrixEquals(expectedMatrix, transformation.getMatrix(), ROTATE_DELTA);
}

// ---------------------------------------------------------------------------
// ScaleAnimationTest
// ---------------------------------------------------------------------------
namespace scale_consts {
constexpr float DELTA = 0.001f;
constexpr float FROM_X = 1.0f;
constexpr float TO_X = 0.6f;
constexpr float FROM_Y = 3.0f;
constexpr float TO_Y = 3.6f;
constexpr float PIVOT_X = 0.6f;
constexpr float PIVOT_Y = 0.6f;
constexpr float MID_X = 0.8f;
constexpr float MID_Y = 3.3f;
} // namespace scale_consts

class ScaleAnimationTest : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    App& app() { return App::getInstance(); }
};

// CTS testConstructors.
TEST_F(ScaleAnimationTest, Constructors) {
    using namespace scale_consts;
    auto parser = app().getResources().getAnimation(gui_test::R::anim::anim_scale);
    ASSERT_NE(parser, nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));   // assertNotNull(attr)
    const AttributeSet& attrs = *parser;
    ScaleAnimation a(&app(), attrs);

    ScaleAnimation b(FROM_X, TO_X, FROM_Y, TO_Y);

    ScaleAnimation c(FROM_X, TO_X, FROM_Y, TO_Y, Animation::RELATIVE_TO_SELF, PIVOT_X,
            Animation::RELATIVE_TO_SELF, PIVOT_Y);

    ScaleAnimation d(FROM_X, TO_X, FROM_Y, TO_Y, PIVOT_X, PIVOT_Y);
}

namespace {
// CTS assertMatrixValue: MSCALE_X/MSCALE_Y within DELTA (xx/yy in Cairo).
void assertMatrixScale(float expectedX, float expectedY, const Cairo::Matrix& m) {
    constexpr float DELTA = scale_consts::DELTA;
    EXPECT_NEAR(expectedX, m.xx, DELTA);
    EXPECT_NEAR(expectedY, m.yy, DELTA);
}
} // namespace

// CTS testApplyTransformation. EXPECTED RED at the 0.5/1.0 samples (port
// preconcats instead of AOSP setScale's overwrite, so the un-cleared samples
// accumulate — see the file header).
TEST_F(ScaleAnimationTest, ApplyTransformation) {
    using namespace scale_consts;
    Transformation transformation;
    transformation.setTransformationType(Transformation::TYPE_MATRIX);

    MyScaleAnimation scaleAnimation(FROM_X, TO_X, FROM_Y, TO_Y, PIVOT_X, PIVOT_Y);

    scaleAnimation.initialize(50, 50, 100, 100);
    // interpolatedTime == 0.0
    scaleAnimation.applyTransformation(0.0f, transformation);
    assertMatrixScale(FROM_X, FROM_Y, transformation.getMatrix());
    const float trans1X = transformation.getMatrix().x0;   // Matrix.MTRANS_X
    const float trans1Y = transformation.getMatrix().y0;   // Matrix.MTRANS_Y
    // interpolatedTime == 0.5
    scaleAnimation.applyTransformation(0.5f, transformation);
    assertMatrixScale(MID_X, MID_Y, transformation.getMatrix());
    const float trans2X = transformation.getMatrix().x0;
    const float trans2Y = transformation.getMatrix().y0;
    // interpolatedTime == 1.0
    scaleAnimation.applyTransformation(1.0f, transformation);
    assertMatrixScale(TO_X, TO_Y, transformation.getMatrix());
    const float trans3X = transformation.getMatrix().x0;
    const float trans3Y = transformation.getMatrix().y0;
    // Transaction will be more larger when time goes by
    EXPECT_LT(std::fabs(trans1X), std::fabs(trans2X));
    EXPECT_LT(std::fabs(trans2X), std::fabs(trans3X));
    EXPECT_LT(std::fabs(trans1Y), std::fabs(trans2Y));
    EXPECT_LT(std::fabs(trans2Y), std::fabs(trans3Y));
}

// CTS testApplyTransformationIndirectly. EXPECTED RED at the mid/end samples
// (same accumulation divergence — the CTS never clears between the
// getTransformation samples because AOSP setScale overwrites).
TEST_F(ScaleAnimationTest, ApplyTransformationIndirectly) {
    using namespace scale_consts;
    Transformation transformation;
    transformation.setTransformationType(Transformation::TYPE_MATRIX);

    MyScaleAnimation scaleAnimation(FROM_X, TO_X, FROM_Y, TO_Y, PIVOT_X, PIVOT_Y);
    scaleAnimation.setDuration(DURATION);
    scaleAnimation.initialize(50, 50, 100, 100);
    // assertRunAnimation -> deterministic start-time latch (file header).
    scaleAnimation.setStartTime(SystemClock::uptimeMillis());
    const int64_t startTime = scaleAnimation.getStartTime();

    // interpolatedTime == startTime
    scaleAnimation.getTransformation(startTime, transformation);
    EXPECT_NE(scaleAnimation.getInterpolator(), nullptr);
    // The scale value will equal to the set value in scaleAnimation's ctor
    assertMatrixScale(FROM_X, FROM_Y, transformation.getMatrix());
    const float trans1X = transformation.getMatrix().x0;
    const float trans1Y = transformation.getMatrix().y0;
    // interpolatedTime == startTime + (DURATION / 2)
    scaleAnimation.getTransformation(startTime + (DURATION / 2), transformation);
    assertMatrixScale(MID_X, MID_Y, transformation.getMatrix());
    const float trans2X = transformation.getMatrix().x0;
    const float trans2Y = transformation.getMatrix().y0;
    // interpolatedTime == startTime + DURATION
    scaleAnimation.getTransformation(startTime + DURATION, transformation);
    assertMatrixScale(TO_X, TO_Y, transformation.getMatrix());
    const float trans3X = transformation.getMatrix().x0;
    const float trans3Y = transformation.getMatrix().y0;
    // Transaction will be more larger when time goes by
    EXPECT_LT(std::fabs(trans1X), std::fabs(trans2X));
    EXPECT_LT(std::fabs(trans2X), std::fabs(trans3X));
    EXPECT_LT(std::fabs(trans1Y), std::fabs(trans2Y));
    EXPECT_LT(std::fabs(trans2Y), std::fabs(trans3Y));
}

// ---------------------------------------------------------------------------
// TranslateAnimationTest
// ---------------------------------------------------------------------------
namespace translate_consts {
constexpr float POSITION_DELTA = 0.001f;
constexpr float FROM_X_DELTA = 0.0f;
constexpr float TO_X_DELTA = 10.0f;
constexpr float FROM_Y_DELTA = 0.0f;
constexpr float TO_Y_DELTA = 20.0f;
constexpr float RELATIVE_FROM_X_DELTA = 0.0f;
constexpr float RELATIVE_TO_X_DELTA = 0.2f;
constexpr float RELATIVE_FROM_Y_DELTA = 0.0f;
constexpr float RELATIVE_TO_Y_DELTA = 0.4f;
} // namespace translate_consts

class TranslateAnimationTest : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    App& app() { return App::getInstance(); }
};

// CTS testConstructors.
TEST_F(TranslateAnimationTest, Constructors) {
    // Test with null AttributeSet
    AttributeSet noAttrs;
    TranslateAnimation nullArms(&app(), noAttrs);

    auto parser = app().getResources().getAnimation(gui_test::R::anim::anim_translate);
    ASSERT_NE(parser, nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));   // assertNotNull(attr)
    // Test with real AttributeSet
    const AttributeSet& attrs = *parser;
    TranslateAnimation xmlArms(&app(), attrs);

    // TranslateAnimation(float, float, float, float), plus negative input values
    TranslateAnimation c(0.6f, 0.6f, 0.6f, 0.6f);
    TranslateAnimation d(-0.6f, -0.6f, -0.6f, -0.6f);

    // TranslateAnimation(int, float, int, float, int, float, int, float),
    // plus negative input values
    TranslateAnimation e(Animation::RELATIVE_TO_SELF, 0.6f, Animation::RELATIVE_TO_SELF, 0.6f,
            Animation::RELATIVE_TO_SELF, 0.6f, Animation::RELATIVE_TO_SELF, 0.6f);
    TranslateAnimation f(Animation::RELATIVE_TO_SELF, -0.6f, Animation::RELATIVE_TO_SELF, -0.6f,
            Animation::RELATIVE_TO_SELF, -0.6f, Animation::RELATIVE_TO_SELF, -0.6f);
}

// CTS testApplyTransformation.
TEST_F(TranslateAnimationTest, ApplyTransformation) {
    using namespace translate_consts;
    Transformation transformation;
    MyTranslateAnimation translateAnimation(FROM_X_DELTA, TO_X_DELTA, FROM_Y_DELTA, TO_Y_DELTA);
    translateAnimation.setDuration(DURATION);
    LinearInterpolator linear;
    translateAnimation.setInterpolator(&linear);
    EXPECT_FALSE(translateAnimation.isInitialized());
    translateAnimation.initialize(0, 0, 0, 0);
    EXPECT_TRUE(translateAnimation.isInitialized());

    // assertRunAnimation -> deterministic start-time latch (file header).
    translateAnimation.setStartTime(SystemClock::uptimeMillis());
    const int64_t startTime = translateAnimation.getStartTime();

    // Test applyTransformation() in method getTransformation()
    translateAnimation.getTransformation(startTime, transformation);
    EXPECT_NEAR(FROM_X_DELTA, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(FROM_Y_DELTA, transformation.getMatrix().y0, POSITION_DELTA);

    transformation.clear();
    translateAnimation.getTransformation(startTime + DURATION / 2, transformation);
    EXPECT_NEAR((TO_X_DELTA + FROM_X_DELTA) / 2, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR((TO_Y_DELTA + FROM_Y_DELTA) / 2, transformation.getMatrix().y0, POSITION_DELTA);

    transformation.clear();
    translateAnimation.getTransformation(startTime + DURATION, transformation);
    EXPECT_NEAR(TO_X_DELTA, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(TO_Y_DELTA, transformation.getMatrix().y0, POSITION_DELTA);

    // Test applyTransformation() directly
    // Test time start
    transformation.clear();
    translateAnimation.applyTransformation(0.0f, transformation);
    EXPECT_NEAR(FROM_X_DELTA, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(FROM_Y_DELTA, transformation.getMatrix().y0, POSITION_DELTA);

    // Test time of middle 0.5
    transformation.clear();
    translateAnimation.applyTransformation(0.5f, transformation);
    EXPECT_NEAR((TO_X_DELTA + FROM_X_DELTA) / 2, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR((TO_Y_DELTA + FROM_Y_DELTA) / 2, transformation.getMatrix().y0, POSITION_DELTA);

    // Test time end
    transformation.clear();
    translateAnimation.applyTransformation(1.0f, transformation);
    EXPECT_NEAR(TO_X_DELTA, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(TO_Y_DELTA, transformation.getMatrix().y0, POSITION_DELTA);
}

// CTS testInitialize: RELATIVE_TO_SELF deltas resolve against the animated
// width, RELATIVE_TO_PARENT deltas against the parent height.
TEST_F(TranslateAnimationTest, Initialize) {
    using namespace translate_consts;
    AnimWindowLayout f(&app());
    Transformation transformation;
    const int selfWidth = f.animWindow->getWidth();
    const int selfHeight = f.animWindow->getHeight();
    const int parentWidth = f.parent->getWidth();
    const int parentHeight = f.parent->getHeight();
    const int actualWidth = selfWidth;
    const int actualHeight = parentHeight;
    TranslateAnimation translateAnimation(Animation::RELATIVE_TO_SELF, RELATIVE_FROM_X_DELTA,
            Animation::RELATIVE_TO_SELF, RELATIVE_TO_X_DELTA,
            Animation::RELATIVE_TO_PARENT, RELATIVE_FROM_Y_DELTA,
            Animation::RELATIVE_TO_PARENT, RELATIVE_TO_Y_DELTA);
    EXPECT_FALSE(translateAnimation.isInitialized());
    translateAnimation.initialize(selfWidth, selfHeight, parentWidth, parentHeight);
    EXPECT_TRUE(translateAnimation.isInitialized());
    translateAnimation.setDuration(DURATION);
    LinearInterpolator linear;
    translateAnimation.setInterpolator(&linear);

    translateAnimation.setStartTime(SystemClock::uptimeMillis());
    const int64_t startTime = translateAnimation.getStartTime();

    translateAnimation.getTransformation(startTime, transformation);
    EXPECT_NEAR(RELATIVE_FROM_X_DELTA * actualWidth, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(RELATIVE_FROM_Y_DELTA * actualHeight, transformation.getMatrix().y0, POSITION_DELTA);

    transformation.clear();
    translateAnimation.getTransformation(startTime + DURATION / 2, transformation);
    EXPECT_NEAR(((RELATIVE_TO_X_DELTA + RELATIVE_FROM_X_DELTA) / 2) * actualWidth,
            transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(((RELATIVE_TO_Y_DELTA + RELATIVE_FROM_Y_DELTA) / 2) * actualHeight,
            transformation.getMatrix().y0, POSITION_DELTA);

    transformation.clear();
    translateAnimation.getTransformation(startTime + DURATION, transformation);
    EXPECT_NEAR(RELATIVE_TO_X_DELTA * actualWidth, transformation.getMatrix().x0, POSITION_DELTA);
    EXPECT_NEAR(RELATIVE_TO_Y_DELTA * actualHeight, transformation.getMatrix().y0, POSITION_DELTA);
}

// CTS testComplexNumbers: the XML-loaded anim_translate carries a 100dp
// fromXDelta that must arrive at MTRANS_X in pixels.
TEST_F(TranslateAnimationTest, ComplexNumbers) {
    using namespace translate_consts;
    Animation* loaded = AnimationUtils::loadAnimation(&app(), gui_test::R::anim::anim_translate);
    ASSERT_NE(loaded, nullptr);
    TranslateAnimation* translateAnimation = dynamic_cast<TranslateAnimation*>(loaded);
    ASSERT_NE(translateAnimation, nullptr);

    Transformation transformation;
    translateAnimation->initialize(0, 0, 0, 0);
    translateAnimation->getTransformation(translateAnimation->getStartTime(), transformation);

    // Ensure that fromXDelta is 100dp (defined in anim_translate.xml).
    const float expectedFromXDelta = applyDimension(TypedValue::COMPLEX_UNIT_DIP, 100.f,
            app().getDisplayMetrics());
    EXPECT_NEAR(expectedFromXDelta, transformation.getMatrix().x0, POSITION_DELTA);
    delete loaded;
}
