// Port of AOSP CTS (android-16 transition tree) visibility-family suites:
//   FadeTest.java          -> FadeCts
//   VisibilityTest.java    -> VisibilityCts
//   ExplodeTest.java       -> ExplodeCts
//   SlideEdgeTest.java     -> SlideEdgeCts
//   SlideDefaultEdgeTest.java -> SlideDefaultEdgeCts (detached)
//   SlideBadEdgeTest.java  -> SlideBadEdgeCts (detached)
//   PropagationTest.java   -> PropagationCts
// plus the BaseTransitionTest.java helpers they all extend (scene fixture,
// recording listener, waitForStart/waitForEnd, captureTranslations).
//
// Port adaptations (framework divergences, assertions unchanged):
//  - Scene.getSceneForLayout(int) is a no-op in the port (no runtime
//    int->resource table): the string-resource overload
//    getSceneForLayout(root, "cdroid:layout/name", ctx) is used instead.
//  - FadeTest.endVisibilityIsCorrect holds scene11 as Scene(root, view); the
//    port's displaced-scene drain FREES the displaced tree at transition end
//    (GC reclaims it in AOSP), so a re-entered Scene(root, view) would use a
//    freed layout. The string-resource scene (fresh inflate per enter) stands
//    in; every original assertion is kept.
//  - Mockito listeners -> lambda-counter listeners; CountDownLatch awaits ->
//    pumpUntil on completion flags; within()/timeout() verifies -> counter
//    checks after pumpUntil; ViewTreeObserver.OnDrawListener translation
//    sampling -> Trajectory structs stepped by pumpFor/pumpUntil.
//  - IllegalArgumentException from Slide's bad edge -> std::invalid_argument
//    (the port's spelling of the same throw, slide.cc).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>

#include <animation/valueanimator.h>
#include <core/canvas.h>
#include <core/rect.h>
#include <drawable/bitmapdrawable.h>
#include <transition/circularpropagation.h>
#include <transition/explode.h>
#include <transition/fade.h>
#include <transition/scene.h>
#include <transition/sidepropagation.h>
#include <transition/slide.h>
#include <transition/transitionmanager.h>
#include <transition/transitionset.h>
#include <transition/transitionvalues.h>
#include <transition/visibility.h>
#include <view/gravity.h>
#include <view/layoutinflater.h>
#include <view/viewtreeobserver.h>
#include <widget/framelayout.h>
#include <widget/imageview.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "R.h"

using namespace cdroid;

namespace {

// BaseTransitionTest.TestTransition: a Visibility that animates a dummy float
// on appear/disappear so mode gating is observable through the lifecycle.
class TestTransition : public Visibility {
public:
    TestTransition* clone() const override {
        TestTransition* c = new TestTransition(*this);
        copyCloneFields(c);
        return c;
    }
    Animator* onAppear(ViewGroup*, View*, TransitionValues*, TransitionValues*) override {
        return ValueAnimator::ofFloat({0.f, 1.f});
    }
    Animator* onDisappear(ViewGroup*, View*, TransitionValues*, TransitionValues*) override {
        return ValueAnimator::ofFloat({1.f, 0.f});
    }
};

// VisibilityTest.AppearTransition: the 5-arg onAppear records the expected
// view, the 4-arg one must see the same instance. `called` is shared through
// the clone (java's clone shares the CountDownLatch reference).
class AppearTransition : public Visibility {
public:
    View* mExpectedView = nullptr;
    std::shared_ptr<bool> onAppearCalled = std::make_shared<bool>(false);

    AppearTransition* clone() const override {
        AppearTransition* c = new AppearTransition(*this);
        copyCloneFields(c);
        return c;
    }
    Animator* onAppear(ViewGroup* sceneRoot, TransitionValues* startValues, int startVisibility,
                       TransitionValues* endValues, int endVisibility) override {
        EXPECT_NE(endValues, nullptr);
        mExpectedView = endValues->view;
        return Visibility::onAppear(sceneRoot, startValues, startVisibility, endValues,
                                    endVisibility);
    }
    Animator* onAppear(ViewGroup*, View* view, TransitionValues*, TransitionValues*) override {
        EXPECT_EQ(mExpectedView, view);   // assertSame(mExpectedView, view)
        *onAppearCalled = true;
        return nullptr;
    }
};

// VisibilityTest.DisappearTransition: `expectingOverlay` selects the removed
// view leg (endValues null) vs the visibility-flip leg (endValues present).
class DisappearTransition : public Visibility {
public:
    const bool mExpectingOverlay;
    View* mExpectedView = nullptr;
    std::shared_ptr<bool> onDisappearCalled = std::make_shared<bool>(false);

    explicit DisappearTransition(bool expectingOverlay) : mExpectingOverlay(expectingOverlay) {}

    DisappearTransition* clone() const override {
        DisappearTransition* c = new DisappearTransition(*this);
        copyCloneFields(c);
        return c;
    }
    Animator* onDisappear(ViewGroup* sceneRoot, TransitionValues* startValues, int startVisibility,
                          TransitionValues* endValues, int endVisibility) override {
        EXPECT_NE(startValues, nullptr);
        if (mExpectingOverlay) {
            EXPECT_EQ(endValues, nullptr);
            mExpectedView = nullptr;
        } else {
            EXPECT_NE(endValues, nullptr);
            mExpectedView = endValues->view;
        }
        return Visibility::onDisappear(sceneRoot, startValues, startVisibility, endValues,
                                       endVisibility);
    }
    Animator* onDisappear(ViewGroup*, View* view, TransitionValues*, TransitionValues*) override {
        EXPECT_NE(view, nullptr);
        if (mExpectedView != nullptr) {
            EXPECT_EQ(mExpectedView, view);   // assertSame(mExpectedView, view)
        }
        *onDisappearCalled = true;
        return nullptr;
    }
};

// VisibilityTest.testApplyingTwoVisibility: two Visibility children of one set
// must each see the ORIGINAL view. `captured` is shared through the clone.
class RecordingDisappear : public Visibility {
public:
    std::shared_ptr<View*> captured = std::make_shared<View*>(nullptr);

    RecordingDisappear* clone() const override {
        RecordingDisappear* c = new RecordingDisappear(*this);
        copyCloneFields(c);
        return c;
    }
    Animator* onDisappear(ViewGroup*, View* view, TransitionValues*, TransitionValues*) override {
        *captured = view;
        return ValueAnimator::ofFloat({0.f, 1.f});
    }
};

// FadeTest.testFadeOutTransition: onDisappear must run on the overlay SNAPSHOT
// (assertNotSame(view, redSquare)), size-preserved, ImageView + BitmapDrawable
// whose pixels match the live red square (MSSIM compare). `onDisappearCalled`
// is shared through the clone.
void verifySimilar(const Cairo::RefPtr<Cairo::ImageSurface>& expected,
                   const Cairo::RefPtr<Cairo::ImageSurface>& real, double threshold);

class DisappearingFade : public Fade {
public:
    View* mExpectedOriginal = nullptr;
    int mStartWidth = 0;
    int mStartHeight = 0;
    Cairo::RefPtr<Cairo::ImageSurface> mExpectedBitmap;
    std::shared_ptr<bool> onDisappearCalled = std::make_shared<bool>(false);

    explicit DisappearingFade(int fadingMode) : Fade(fadingMode) {}

    DisappearingFade* clone() const override {
        DisappearingFade* c = new DisappearingFade(*this);
        copyCloneFields(c);
        return c;
    }
    Animator* onDisappear(ViewGroup* sceneRoot, View* view,
                          TransitionValues* startValues, TransitionValues* endValues) override {
        EXPECT_NE(view, mExpectedOriginal);   // assertNotSame(view, redSquare)
        EXPECT_EQ(mStartWidth, view->getWidth());
        EXPECT_EQ(mStartHeight, view->getHeight());
        auto* imageView = dynamic_cast<ImageView*>(view);
        EXPECT_NE(imageView, nullptr);        // assertTrue(view instanceof ImageView)
        if (imageView == nullptr) return nullptr;
        auto* bitmapDrawable = dynamic_cast<BitmapDrawable*>(imageView->getDrawable());
        EXPECT_NE(bitmapDrawable, nullptr);
        if (bitmapDrawable == nullptr) return nullptr;
        verifySimilar(mExpectedBitmap, bitmapDrawable->getBitmap(), 0.95);
        *onDisappearCalled = true;
        return Fade::onDisappear(sceneRoot, view, startValues, endValues);
    }
};

// BaseTransitionTest.captureTranslations: sample translationX/Y on every draw.
// The CTS auto-removes itself once back at (0,0); here the dtor removes the
// listener after the transition ended (equivalent coverage, and the port
// forbids removeOnDrawListener from inside onDraw).
class Trajectory {
public:
    View* view;
    std::vector<PointF> points;
    ViewTreeObserver::OnDrawListener listener;

    explicit Trajectory(View* v) : view(v) {
        listener = [this] {
            const float x = view->getTranslationX();
            const float y = view->getTranslationY();
            if (points.empty() || !(points.back() == PointF{x, y})) {
                points.push_back(PointF{x, y});
            }
        };
        view->getViewTreeObserver()->addOnDrawListener(listener);
        view->invalidate();
    }
    ~Trajectory() {
        if (view->getViewTreeObserver() != nullptr) {
            view->getViewTreeObserver()->removeOnDrawListener(listener);
        }
    }
    Trajectory(const Trajectory&) = delete;
    Trajectory& operator=(const Trajectory&) = delete;
};

// PropagationTest's epicenter over the red square (CTS: anonymous
// EpicenterCallback capturing redValues.view). Rect::MakeLTRB gives android's
// Rect(left, top, right, bottom) semantics (the port's Rect is l/t/w/h).
class RedSquareEpicenter : public Transition::EpicenterCallback {
public:
    View* view;
    explicit RedSquareEpicenter(View* v) : view(v) {}
    Rect onGetEpicenter(Transition&) override {
        int offset[2] = {0, 0};
        view->getLocationOnScreen(offset);
        return Rect::MakeLTRB(offset[0], offset[1],
                              offset[0] + view->getWidth(), offset[1] + view->getHeight());
    }
};

// PropagationTest's fixed (0,0,1,1) epicenter for the SidePropagation arms.
class TopLeftEpicenter : public Transition::EpicenterCallback {
public:
    Rect onGetEpicenter(Transition&) override { return Rect::MakeLTRB(0, 0, 1, 1); }
};

// ---- MSSIM compare (FadeTest, from android.uirendering.cts.bitmapcomparers
// .MSSIMComparer; the port's Bitmap is Cairo::ImageSurface) ----
constexpr int WINDOW_SIZE = 10;
constexpr double CONSTANT_L = 254;
constexpr double CONSTANT_K1 = 0.00001;
constexpr double CONSTANT_K2 = 0.00003;
constexpr double CONSTANT_C1 = (CONSTANT_L * CONSTANT_K1) * (CONSTANT_L * CONSTANT_K1);
constexpr double CONSTANT_C2 = (CONSTANT_L * CONSTANT_K2) * (CONSTANT_L * CONSTANT_K2);

uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    return *(const uint32_t*) (row + (size_t) x * 4);
}

// l = 0.21R' + 0.72G' + 0.07B' (gamma 1); cairo ARGB32 native-endian.
double getIntensity(uint32_t pixel) {
    const double r = (double) ((pixel >> 16) & 0xFF);
    const double g = (double) ((pixel >> 8) & 0xFF);
    const double b = (double) (pixel & 0xFF);
    return 0.21 * (r / 255.0) + 0.72 * (g / 255.0) + 0.07 * (b / 255.0);
}

bool isWindowWhite(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int xStart, int yStart) {
    for (int y = 0; y < WINDOW_SIZE; y++) {
        for (int x = 0; x < WINDOW_SIZE; x++) {
            if (pixelAt(surface, xStart + x, yStart + y) != 0xFFFFFFFFu) return false;
        }
    }
    return true;
}

void getMeans(const Cairo::RefPtr<Cairo::ImageSurface>& b1, const Cairo::RefPtr<Cairo::ImageSurface>& b2,
              int xStart, int yStart, double* mean0, double* mean1) {
    double avg0 = 0, avg1 = 0;
    for (int y = 0; y < WINDOW_SIZE; y++) {
        for (int x = 0; x < WINDOW_SIZE; x++) {
            avg0 += getIntensity(pixelAt(b1, xStart + x, yStart + y));
            avg1 += getIntensity(pixelAt(b2, xStart + x, yStart + y));
        }
    }
    *mean0 = avg0 / (WINDOW_SIZE * WINDOW_SIZE);
    *mean1 = avg1 / (WINDOW_SIZE * WINDOW_SIZE);
}

void getVariances(const Cairo::RefPtr<Cairo::ImageSurface>& b1, const Cairo::RefPtr<Cairo::ImageSurface>& b2,
                  double mean0, double mean1, int xStart, int yStart,
                  double* var0, double* var1, double* varBoth) {
    double v0 = 0, v1 = 0, vb = 0;
    for (int y = 0; y < WINDOW_SIZE; y++) {
        for (int x = 0; x < WINDOW_SIZE; x++) {
            const double d0 = getIntensity(pixelAt(b1, xStart + x, yStart + y)) - mean0;
            const double d1 = getIntensity(pixelAt(b2, xStart + x, yStart + y)) - mean1;
            v0 += d0 * d0;
            v1 += d1 * d1;
            vb += d0 * d1;
        }
    }
    *var0 = v0 / (WINDOW_SIZE * WINDOW_SIZE - 1);
    *var1 = v1 / (WINDOW_SIZE * WINDOW_SIZE - 1);
    *varBoth = vb / (WINDOW_SIZE * WINDOW_SIZE - 1);
}

double ssim(double muX, double muY, double sigX, double sigY, double sigXY) {
    const double num = ((2 * muX * muY) + CONSTANT_C1) * ((2 * sigXY) + CONSTANT_C2);
    const double den = ((muX * muX) + (muY * muY) + CONSTANT_C1) * (sigX + sigY + CONSTANT_C2);
    return num / den;
}

void verifySimilar(const Cairo::RefPtr<Cairo::ImageSurface>& expected,
                   const Cairo::RefPtr<Cairo::ImageSurface>& real, double threshold) {
    ASSERT_NE(expected, nullptr);
    ASSERT_NE(real, nullptr);
    expected->flush();
    real->flush();
    ASSERT_EQ(expected->get_width(), real->get_width());
    ASSERT_EQ(expected->get_height(), real->get_height());

    double ssimTotal = 0;
    for (int y = 0; y < expected->get_height(); y += WINDOW_SIZE) {
        y = std::min(y, expected->get_height() - WINDOW_SIZE);
        for (int x = 0; x < expected->get_width(); x += WINDOW_SIZE) {
            x = std::min(x, expected->get_width() - WINDOW_SIZE);
            if (isWindowWhite(expected, x, y) && isWindowWhite(real, x, y)) {
                continue;
            }
            double meanX, meanY;
            getMeans(expected, real, x, y, &meanX, &meanY);
            double varX, varY, varBoth;
            getVariances(expected, real, meanX, meanY, x, y, &varX, &varY, &varBoth);
            ssimTotal += ssim(meanX, meanY, varX, varY, varBoth);
        }
    }
    EXPECT_GE(ssimTotal, threshold);
}

// FadeTest.createViewBitmap: draw the view into a fresh ARGB32 surface.
Cairo::RefPtr<Cairo::ImageSurface> drawViewBitmap(View* view) {
    auto bitmap = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
                                              view->getWidth(), view->getHeight());
    Canvas canvas(bitmap);
    view->draw(canvas);
    return bitmap;
}

// SlideEdgeTest.sSlideEdgeArray.
const std::pair<int, const char*> kSlideEdges[] = {
        {Gravity::START,  "START"},
        {Gravity::END,    "END"},
        {Gravity::LEFT,   "LEFT"},
        {Gravity::TOP,    "TOP"},
        {Gravity::RIGHT,  "RIGHT"},
        {Gravity::BOTTOM, "BOTTOM"},
};

// SlideBadEdgeTest.sBadGravity.
const std::pair<int, const char*> kBadEdges[] = {
        {Gravity::AXIS_CLIP,                        "AXIS_CLIP"},
        {Gravity::AXIS_PULL_AFTER,                  "AXIS_PULL_AFTER"},
        {Gravity::AXIS_PULL_BEFORE,                 "AXIS_PULL_BEFORE"},
        {Gravity::AXIS_SPECIFIED,                   "AXIS_SPECIFIED"},
        {Gravity::AXIS_Y_SHIFT,                     "AXIS_Y_SHIFT"},
        {Gravity::AXIS_X_SHIFT,                     "AXIS_X_SHIFT"},
        {Gravity::CENTER,                           "CENTER"},
        {Gravity::CLIP_VERTICAL,                    "CLIP_VERTICAL"},
        {Gravity::CLIP_HORIZONTAL,                  "CLIP_HORIZONTAL"},
        {Gravity::CENTER_VERTICAL,                  "CENTER_VERTICAL"},
        {Gravity::CENTER_HORIZONTAL,                "CENTER_HORIZONTAL"},
        {Gravity::DISPLAY_CLIP_VERTICAL,            "DISPLAY_CLIP_VERTICAL"},
        {Gravity::DISPLAY_CLIP_HORIZONTAL,          "DISPLAY_CLIP_HORIZONTAL"},
        {Gravity::FILL_VERTICAL,                    "FILL_VERTICAL"},
        {Gravity::FILL,                             "FILL"},
        {Gravity::FILL_HORIZONTAL,                  "FILL_HORIZONTAL"},
        {Gravity::HORIZONTAL_GRAVITY_MASK,          "HORIZONTAL_GRAVITY_MASK"},
        {Gravity::NO_GRAVITY,                       "NO_GRAVITY"},
        {Gravity::RELATIVE_LAYOUT_DIRECTION,        "RELATIVE_LAYOUT_DIRECTION"},
        {Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK, "RELATIVE_HORIZONTAL_GRAVITY_MASK"},
        {Gravity::VERTICAL_GRAVITY_MASK,            "VERTICAL_GRAVITY_MASK"},
};

} // namespace

// BaseTransitionTest: a laid-out scene root in the content pane, the scene
// helpers (string-resource Scene::getSceneForLayout), and the recording
// listener with waitForStart/waitForEnd.
class TransitionSceneCts : public testing::Test {
protected:
    FrameLayout* mSceneRoot = nullptr;
    std::vector<std::unique_ptr<Scene>> mScenes;   // string scenes are borrowed; owned here
    int mStarted = 0;
    int mEnded = 0;
    Transition::TransitionListener mListener;
    Transition* mListenerHost = nullptr;

    void SetUp() override {
        mSceneRoot = new FrameLayout(&App::getInstance());
        GUIEnvironment::content()->addView(mSceneRoot, new ViewGroup::LayoutParams(480, 360));
        pumpFor(100);   // lay the root out before any scene enters it
        mListener.onTransitionStart = [this](Transition&) { mStarted++; };
        mListener.onTransitionEnd = [this](Transition&) { mEnded++; };
    }

    void TearDown() override {
        TransitionManager::endTransitions(mSceneRoot);
        pumpFor(200);   // drain deferred clone deletion + overlay cleanup
        mScenes.clear();
        GUIEnvironment::content()->removeView(mSceneRoot);
        delete mSceneRoot;
        pumpFor(50);
    }

    // BaseTransitionTest.loadScene: the string-resource overload (the int one
    // cannot inflate in the port).
    Scene* loadScene(const std::string& entry) {
        Scene* scene = Scene::getSceneForLayout(mSceneRoot, "cdroid:layout/" + entry,
                                                &App::getInstance());
        mScenes.emplace_back(scene);
        return scene;
    }

    // BaseTransitionTest.enterScene: enter + wait for the layout pass.
    void enterScene(const std::string& entry) {
        loadScene(entry)->enter();
        pumpFor(100);
    }

    // BaseTransitionTest.setup + resetListener: swap the recording listener
    // onto `t` with counters cleared.
    void useTransition(Transition& t) {
        if (mListenerHost != nullptr) mListenerHost->removeListener(mListener);
        mListenerHost = &t;
        mListenerHost->addListener(mListener);
        mStarted = 0;
        mEnded = 0;
    }

    // waitForStart: verify(listener, within(4000)).onTransitionStart(any()).
    void waitForStart(int maxMs = 4000) {
        pumpUntil([this] { return mStarted > 0; }, maxMs);
        ASSERT_GT(mStarted, 0);
    }

    // waitForEnd(waitMillis > 0): verify(listener, within(waitMillis)).
    void waitForEnd(int waitMillis) {
        ASSERT_GT(waitMillis, 0);
        pumpUntil([this] { return mEnded > 0; }, waitMillis);
        ASSERT_GT(mEnded, 0);
    }

    // waitForEnd(0): verify(listener, times(1)) with no grace - must already
    // have ended (a no-animator transition ends in its starting preDraw).
    void waitForEndImmediately() {
        pumpUntilIdle(200);
        ASSERT_GE(mEnded, 1);
    }

    // PropagationTest.getDelay: capture the propagation values for one view
    // and query the start delay against a null end-values set.
    long getDelay(Transition* transition, int viewId) {
        TransitionValues transitionValues(mSceneRoot->findViewById(viewId));
        transition->getPropagation()->captureValues(&transitionValues);
        return transition->getPropagation()->getStartDelay(mSceneRoot, transition,
                                                           &transitionValues, nullptr);
    }
};

// Per-suite fixtures keep the CTS class split.
class FadeCts : public TransitionSceneCts {};
class VisibilityCts : public TransitionSceneCts {};
class ExplodeCts : public TransitionSceneCts {};
class SlideEdgeCts : public TransitionSceneCts {};

// The four SidePropagation arms share this shape: with a (0,0,1,1) epicenter
// the delay ordering follows the distance-to-side formula.
class PropagationCts : public TransitionSceneCts {
protected:
    void runSidePropagationArm(int side, const char* sideName) {
        SCOPED_TRACE(sideName);
        Fade transition;   // the CTS host is its TestTransition
        auto propagation = std::make_shared<SidePropagation>();
        propagation->setSide(side);
        TopLeftEpicenter epicenter;
        transition.setEpicenterCallback(&epicenter);
        transition.setPropagation(propagation);

        enterScene("scene10");

        // The red square is on the upper-left; the green square is on the
        // upper-right; the blue square is on the lower-right; the yellow
        // square is on the lower-left (scene10).
        const long redDelay = getDelay(&transition, gui_test::R::id::redSquare);
        const long greenDelay = getDelay(&transition, gui_test::R::id::greenSquare);
        const long blueDelay = getDelay(&transition, gui_test::R::id::blueSquare);
        const long yellowDelay = getDelay(&transition, gui_test::R::id::yellowSquare);

        switch (side) {
        case Gravity::BOTTOM:
            EXPECT_GT(redDelay, greenDelay);
            EXPECT_GT(redDelay, yellowDelay);
            EXPECT_GT(greenDelay, blueDelay);
            EXPECT_GT(yellowDelay, blueDelay);
            break;
        case Gravity::TOP:
            EXPECT_GT(yellowDelay, redDelay);
            EXPECT_GT(yellowDelay, blueDelay);
            EXPECT_GT(redDelay, greenDelay);
            EXPECT_GT(blueDelay, greenDelay);
            break;
        case Gravity::RIGHT:
            EXPECT_GT(redDelay, greenDelay);
            EXPECT_GT(redDelay, yellowDelay);
            EXPECT_GT(yellowDelay, blueDelay);
            EXPECT_GT(greenDelay, blueDelay);
            break;
        case Gravity::LEFT:
            EXPECT_GT(greenDelay, redDelay);
            EXPECT_GT(greenDelay, blueDelay);
            EXPECT_GT(redDelay, yellowDelay);
            EXPECT_GT(blueDelay, yellowDelay);
            break;
        default:
            FAIL() << "unexpected side " << sideName;
        }

        // Test propagation speed
        propagation->setPropagationSpeed(1000000000.f);
        EXPECT_EQ(0, getDelay(&transition, gui_test::R::id::blueSquare));
    }
};

// ============================ FadeTest ============================

// testMode: default animates both in and out; Fade(IN) only in; Fade(OUT) only
// out (the non-animated direction ends immediately).
TEST_F(FadeCts, Mode) {
    Fade fade;                          // Should animate in and out by default
    fade.setDuration(200);
    useTransition(fade);

    enterScene("scene4");
    TransitionManager::go(loadScene("scene1"), &fade);
    waitForStart();
    EXPECT_EQ(0, mEnded);               // verify(mListener, never()).onTransitionEnd
    waitForEnd(1000);

    useTransition(fade);
    TransitionManager::go(loadScene("scene4"), &fade);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(1000);

    // Now only animate in
    Fade inOnly(Fade::IN);
    inOnly.setDuration(200);
    useTransition(inOnly);
    TransitionManager::go(loadScene("scene1"), &inOnly);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(1000);

    // No animation since it should only animate in
    useTransition(inOnly);
    TransitionManager::go(loadScene("scene4"), &inOnly);
    waitForStart();
    waitForEndImmediately();

    // Now animate out, but no animation should happen since we're animating in.
    Fade outOnly(Fade::OUT);
    outOnly.setDuration(200);
    useTransition(outOnly);
    TransitionManager::go(loadScene("scene1"), &outOnly);
    waitForStart();
    waitForEndImmediately();

    // but it should animate out
    useTransition(outOnly);
    TransitionManager::go(loadScene("scene4"), &outOnly);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(1000);
}

// testFadeOut: the CTS body is only enterScene(R.layout.scene4) (a smoke: the
// empty scene enters without incident).
TEST_F(FadeCts, FadeOut) {
    enterScene("scene4");
    SUCCEED();
}

// testFadeOutTransition: removing a view mid-transition snapshots it into the
// overlay; onDisappear runs on the snapshot, size-preserved and pixel-equal to
// the live view.
TEST_F(FadeCts, FadeOutTransition) {
    enterScene("scene1");
    View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
    ASSERT_NE(redSquare, nullptr);
    const int startWidth = redSquare->getWidth();
    const int startHeight = redSquare->getHeight();
    ASSERT_GT(startWidth, 0);
    ASSERT_GT(startHeight, 0);

    Cairo::RefPtr<Cairo::ImageSurface> redSquareBitmap = drawViewBitmap(redSquare);
    FrameLayout* container = new FrameLayout(&App::getInstance());   // detached, as in the CTS
    ViewGroup* sceneRoot = static_cast<ViewGroup*>(
            mSceneRoot->findViewById(gui_test::R::id::holder));

    DisappearingFade fadeOut(Fade::MODE_OUT);
    fadeOut.mExpectedOriginal = redSquare;
    fadeOut.mStartWidth = startWidth;
    fadeOut.mStartHeight = startHeight;
    fadeOut.mExpectedBitmap = redSquareBitmap;
    fadeOut.setDuration(20);
    useTransition(fadeOut);

    TransitionManager::beginDelayedTransition(sceneRoot, &fadeOut);
    sceneRoot->removeView(redSquare);
    container->addView(redSquare);

    // Should only take 20ms, but no need to rush here
    waitForEnd(1000);                       // endLatch.await(1, SECONDS)
    EXPECT_TRUE(*fadeOut.onDisappearCalled); // onDisappearCalled.await(0, SECONDS)

    // container adopted redSquare on addView; both retire here (GC in the CTS)
    delete container;
}

// endVisibilityIsCorrect: after a transition, a transitioned view as part of a
// scene should not be removed. (scene11 held as Scene(root, view) in the CTS;
// the port frees the displaced tree at drain, so the string-resource scene
// stands in - see the file header.)
TEST_F(FadeCts, EndVisibilityIsCorrect) {
    enterScene("scene11");
    EXPECT_NE(mSceneRoot->findViewById(gui_test::R::id::redSquare), nullptr);

    // We don't really care how short the duration is, so let's make it really short
    Fade fade;
    fade.setDuration(1);
    useTransition(fade);

    TransitionManager::go(loadScene("scene14"), &fade);
    waitForStart();
    waitForEnd(1000);   // should be much shorter, but why worry about it?
    EXPECT_NE(mSceneRoot->findViewById(gui_test::R::id::redSquare), nullptr);

    useTransition(fade);
    TransitionManager::go(loadScene("scene11"), &fade);
    waitForStart();
    EXPECT_NE(mSceneRoot->findViewById(gui_test::R::id::redSquare), nullptr);
    waitForEnd(1000);   // test-hygiene: drain before teardown frees the tree
}

// ============================ VisibilityTest ============================

// testMode (through the Visibility face): default IN|OUT, then gated each way.
TEST_F(VisibilityCts, Mode) {
    TestTransition transition;
    useTransition(transition);
    EXPECT_EQ(Visibility::MODE_IN | Visibility::MODE_OUT, transition.getMode());

    // Should animate in and out
    enterScene("scene4");
    TransitionManager::go(loadScene("scene1"), &transition);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(800);

    useTransition(transition);
    TransitionManager::go(loadScene("scene4"), &transition);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(800);

    // Now only animate in
    useTransition(transition);
    transition.setMode(Visibility::MODE_IN);
    TransitionManager::go(loadScene("scene1"), &transition);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(800);

    // No animation since it should only animate in
    useTransition(transition);
    TransitionManager::go(loadScene("scene4"), &transition);
    waitForStart();
    waitForEndImmediately();

    // Now animate out, but no animation should happen since we're animating in.
    useTransition(transition);
    transition.setMode(Visibility::MODE_OUT);
    TransitionManager::go(loadScene("scene1"), &transition);
    waitForStart();
    waitForEndImmediately();

    // but it should animate out
    useTransition(transition);
    TransitionManager::go(loadScene("scene4"), &transition);
    waitForStart();
    EXPECT_EQ(0, mEnded);
    waitForEnd(800);
}

// testIsVisible: null is invisible; captured VISIBLE/INVISIBLE/GONE states.
TEST_F(VisibilityCts, IsVisible) {
    TestTransition transition;
    useTransition(transition);
    EXPECT_FALSE(transition.isVisible(nullptr));

    enterScene("scene1");
    View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
    ASSERT_NE(redSquare, nullptr);

    TransitionValues visibleValues(redSquare);
    transition.captureStartValues(visibleValues);
    EXPECT_TRUE(transition.isVisible(&visibleValues));

    redSquare->setVisibility(View::INVISIBLE);
    pumpUntilIdle(200);   // mInstrumentation.waitForIdleSync()
    TransitionValues invisibleValues(redSquare);
    transition.captureStartValues(invisibleValues);
    EXPECT_FALSE(transition.isVisible(&invisibleValues));

    redSquare->setVisibility(View::GONE);
    pumpUntilIdle(200);
    TransitionValues goneValues(redSquare);
    transition.captureStartValues(goneValues);
    EXPECT_FALSE(transition.isVisible(&goneValues));
}

// testOnAppear: the view-level onAppear must receive the same view the
// values-level onAppear saw. ("Appear" - CTS name.)
TEST_F(VisibilityCts, OnAppear) {
    enterScene("scene4");
    AppearTransition transition;
    useTransition(transition);
    TransitionManager::go(loadScene("scene5"), &transition);
    waitForStart();
    pumpUntil([&transition] { return *transition.onAppearCalled; }, 500);
    EXPECT_TRUE(*transition.onAppearCalled);
    // No need to end the transition since AppearTransition doesn't create
    // any animators.
}

// testOnDisppear (sic - upstream method name): the removed-view leg passes a
// null endValues; the visibility-flip leg passes the live endValues.
TEST_F(VisibilityCts, OnDisppear) {
    // CTS reuses one `transition` local; both Java instances live to method end
    // (the 2nd resetListener removes mListener from the 1st), so no block scopes.
    // First, test with overlay
    enterScene("scene5");
    DisappearTransition withOverlay(true);
    useTransition(withOverlay);
    TransitionManager::go(loadScene("scene4"), &withOverlay);
    waitForStart();
    pumpUntil([&] { return *withOverlay.onDisappearCalled; }, 500);
    EXPECT_TRUE(*withOverlay.onDisappearCalled);
    // No need to end the transition since DisappearTransition doesn't create
    // any animators.

    // Next test without overlay
    enterScene("scene5");
    DisappearTransition noOverlay(false);
    useTransition(noOverlay);
    View* text = mSceneRoot->findViewById(gui_test::R::id::text);
    ASSERT_NE(text, nullptr);
    TransitionManager::beginDelayedTransition(mSceneRoot, &noOverlay);
    text->setVisibility(View::GONE);
    pumpUntil([&] { return *noOverlay.onDisappearCalled; }, 500);
    EXPECT_TRUE(*noOverlay.onDisappearCalled);
}

// testApplyingTwoVisibility: both children of the set must animate the same
// ORIGINAL view, and the view must be parked in the overlay (parent non-null).
TEST_F(VisibilityCts, ApplyingTwoVisibility) {
    enterScene("scene5");

    TransitionSet set;
    auto* first = new RecordingDisappear();
    auto* second = new RecordingDisappear();
    set.addTransition(first);
    set.addTransition(second);
    useTransition(set);

    // remove view
    ViewGroup* holder = static_cast<ViewGroup*>(
            mSceneRoot->findViewById(gui_test::R::id::holder));
    View* text = mSceneRoot->findViewById(gui_test::R::id::text);
    ASSERT_NE(holder, nullptr);
    ASSERT_NE(text, nullptr);

    TransitionManager::beginDelayedTransition(mSceneRoot, &set);
    holder->removeView(text);
    waitForStart();

    // verify original view added to overlay
    EXPECT_NE(text->getParent(), nullptr);
    // verify both animations using the same original view
    EXPECT_EQ(text, *first->captured);
    EXPECT_EQ(text, *second->captured);

    pumpFor(400);   // drain the dummy 300ms animators before teardown
}

// ============================ ExplodeTest ============================

namespace {

// ExplodeTest.verifyMovement: direction + magnitude checks over the sampled
// trajectory (skip the first point - pre-change; skip the last - settled).
void verifyExplodeMovement(const std::vector<PointF>& points, bool moveRight, bool moveDown,
                           bool explode) {
    ASSERT_GT(points.size(), 3u);

    // skip the first point -- it is the value before the change
    const PointF& firstPoint = points[1];
    // Skip the last point -- it may be the settled value after the change
    const PointF& lastPoint = points[points.size() - 2];

    EXPECT_NE(lastPoint.x, firstPoint.x);
    EXPECT_NE(lastPoint.y, firstPoint.y);
    EXPECT_EQ(moveRight, firstPoint.x < lastPoint.x);
    EXPECT_EQ(moveDown, firstPoint.y < lastPoint.y);

    EXPECT_EQ(explode, std::abs(firstPoint.x) < std::abs(lastPoint.x));
    EXPECT_EQ(explode, std::abs(firstPoint.y) < std::abs(lastPoint.y));
}

void verifyNoTranslationExact(View* view) {
    EXPECT_EQ(0.f, view->getTranslationX());
    EXPECT_EQ(0.f, view->getTranslationY());
}

void verifyNoTranslationNear(View* view) {
    EXPECT_NEAR(0.f, view->getTranslationX(), 0.01f);
    EXPECT_NEAR(0.f, view->getTranslationY(), 0.01f);
}

} // namespace

// testExplode: four corner squares explode out toward their corners, stay
// VISIBLE during the flight, and end INVISIBLE with translation reset.
TEST_F(ExplodeCts, Explode) {
    Explode explode;
    explode.setDuration(1000);
    useTransition(explode);
    enterScene("scene10");

    View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
    View* greenSquare = mSceneRoot->findViewById(gui_test::R::id::greenSquare);
    View* blueSquare = mSceneRoot->findViewById(gui_test::R::id::blueSquare);
    View* yellowSquare = mSceneRoot->findViewById(gui_test::R::id::yellowSquare);
    ASSERT_NE(redSquare, nullptr);
    ASSERT_NE(greenSquare, nullptr);
    ASSERT_NE(blueSquare, nullptr);
    ASSERT_NE(yellowSquare, nullptr);

    std::vector<std::unique_ptr<Trajectory>> trajectories;
    for (View* v : {redSquare, greenSquare, blueSquare, yellowSquare}) {
        trajectories.push_back(std::make_unique<Trajectory>(v));
    }
    pumpUntil([&trajectories] {
        for (const auto& t : trajectories) {
            if (t->points.empty()) return false;
        }
        return true;
    }, 1000);

    TransitionManager::beginDelayedTransition(mSceneRoot, &explode);
    redSquare->setVisibility(View::INVISIBLE);
    greenSquare->setVisibility(View::INVISIBLE);
    blueSquare->setVisibility(View::INVISIBLE);
    yellowSquare->setVisibility(View::INVISIBLE);

    waitForStart();
    EXPECT_EQ(0, mEnded);   // verify(mListener, never()).onTransitionEnd(any())
    EXPECT_EQ(View::VISIBLE, redSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, greenSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, blueSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, yellowSquare->getVisibility());

    waitForEnd(5000);
    // The red square is on the upper-left; green upper-right; blue
    // lower-right; yellow lower-left (scene10).
    verifyExplodeMovement(trajectories[0]->points, false, false, true);
    verifyExplodeMovement(trajectories[1]->points, true, false, true);
    verifyExplodeMovement(trajectories[2]->points, true, true, true);
    verifyExplodeMovement(trajectories[3]->points, false, true, true);

    verifyNoTranslationExact(redSquare);
    verifyNoTranslationExact(greenSquare);
    verifyNoTranslationExact(blueSquare);
    verifyNoTranslationExact(yellowSquare);
    EXPECT_EQ(View::INVISIBLE, redSquare->getVisibility());
    EXPECT_EQ(View::INVISIBLE, greenSquare->getVisibility());
    EXPECT_EQ(View::INVISIBLE, blueSquare->getVisibility());
    EXPECT_EQ(View::INVISIBLE, yellowSquare->getVisibility());
}

// testImplode: from INVISIBLE to VISIBLE the squares fly in from their corners.
TEST_F(ExplodeCts, Implode) {
    Explode explode;
    explode.setDuration(1000);
    useTransition(explode);
    enterScene("scene10");

    View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
    View* greenSquare = mSceneRoot->findViewById(gui_test::R::id::greenSquare);
    View* blueSquare = mSceneRoot->findViewById(gui_test::R::id::blueSquare);
    View* yellowSquare = mSceneRoot->findViewById(gui_test::R::id::yellowSquare);
    ASSERT_NE(redSquare, nullptr);
    ASSERT_NE(greenSquare, nullptr);
    ASSERT_NE(blueSquare, nullptr);
    ASSERT_NE(yellowSquare, nullptr);

    std::vector<std::unique_ptr<Trajectory>> trajectories;
    for (View* v : {redSquare, greenSquare, blueSquare, yellowSquare}) {
        trajectories.push_back(std::make_unique<Trajectory>(v));
    }
    pumpUntil([&trajectories] {
        for (const auto& t : trajectories) {
            if (t->points.empty()) return false;
        }
        return true;
    }, 1000);

    redSquare->setVisibility(View::INVISIBLE);
    greenSquare->setVisibility(View::INVISIBLE);
    blueSquare->setVisibility(View::INVISIBLE);
    yellowSquare->setVisibility(View::INVISIBLE);
    pumpUntilIdle(300);   // mInstrumentation.waitForIdleSync()

    // now implode
    TransitionManager::beginDelayedTransition(mSceneRoot, &explode);
    redSquare->setVisibility(View::VISIBLE);
    greenSquare->setVisibility(View::VISIBLE);
    blueSquare->setVisibility(View::VISIBLE);
    yellowSquare->setVisibility(View::VISIBLE);

    waitForStart();
    EXPECT_EQ(View::VISIBLE, redSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, greenSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, blueSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, yellowSquare->getVisibility());

    waitForEnd(5000);
    verifyExplodeMovement(trajectories[0]->points, true, true, false);
    verifyExplodeMovement(trajectories[1]->points, false, true, false);
    verifyExplodeMovement(trajectories[2]->points, false, false, false);
    verifyExplodeMovement(trajectories[3]->points, true, false, false);

    verifyNoTranslationExact(redSquare);
    verifyNoTranslationExact(greenSquare);
    verifyNoTranslationExact(blueSquare);
    verifyNoTranslationExact(yellowSquare);
    EXPECT_EQ(View::VISIBLE, redSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, greenSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, blueSquare->getVisibility());
    EXPECT_EQ(View::VISIBLE, yellowSquare->getVisibility());
}

// ============================ SlideEdgeTest ============================

namespace {

// SlideEdgeTest.verifyMovement: off-axis stays zero, the on-axis coordinate
// moves monotonically toward/away from the edge, and the endpoint magnitude
// distinguishes slide-in from slide-out.
void verifySlideMovement(const std::vector<PointF>& points, int slideEdge, bool in) {
    ASSERT_GT(points.size(), 4u);

    // skip the first point -- it is the value before the change
    const PointF& firstPoint = points[1];
    const PointF& midPoint = points[points.size() / 2];
    // Skip the last point -- it may be the settled value after the change
    const PointF& lastPoint = points[points.size() - 2];

    // Check nothing happens in off-axis motion
    switch (slideEdge) {
    case Gravity::LEFT:
    case Gravity::START:
    case Gravity::RIGHT:
    case Gravity::END:
        EXPECT_NEAR(0.f, lastPoint.y, 0.01f);
        EXPECT_NEAR(0.f, midPoint.y, 0.01f);
        EXPECT_NEAR(0.f, firstPoint.y, 0.01f);
        break;
    case Gravity::TOP:
    case Gravity::BOTTOM:
        EXPECT_NEAR(0.f, lastPoint.x, 0.01f);
        EXPECT_NEAR(0.f, midPoint.x, 0.01f);
        EXPECT_NEAR(0.f, firstPoint.x, 0.01f);
        break;
    default:
        break;
    }

    float startCoord;
    float endCoord;
    float midCoord;
    bool moveGreater;
    if (slideEdge == Gravity::TOP || slideEdge == Gravity::BOTTOM) {
        midCoord = midPoint.y;
        startCoord = firstPoint.y;
        endCoord = lastPoint.y;
        moveGreater = in == (slideEdge == Gravity::TOP);
    } else {
        midCoord = midPoint.x;
        startCoord = firstPoint.x;
        endCoord = lastPoint.x;
        moveGreater = in == (slideEdge == Gravity::START || slideEdge == Gravity::LEFT);
    }
    EXPECT_EQ(moveGreater, endCoord > midCoord);
    EXPECT_EQ(moveGreater, midCoord > startCoord);
    EXPECT_EQ(in, std::abs(endCoord) < std::abs(startCoord));
}

} // namespace

// testSetSide: constructor and setter round-trip every legal edge.
TEST_F(SlideEdgeCts, SetSide) {
    for (const auto& edge : kSlideEdges) {
        SCOPED_TRACE(edge.second);
        Slide byCtor(edge.first);
        EXPECT_EQ(edge.first, byCtor.getSlideEdge())
                << "Edge not set properly in constructor " << edge.second;

        Slide bySetter;
        bySetter.setSlideEdge(edge.first);
        EXPECT_EQ(edge.first, bySetter.getSlideEdge())
                << "Edge not set properly with setter " << edge.second;
    }
}

// testSlideOut: for every edge, the three scene1 targets slide out toward the
// edge while still reporting VISIBLE at the first preDraw.
TEST_F(SlideEdgeCts, SlideOut) {
    for (const auto& edge : kSlideEdges) {
        SCOPED_TRACE(edge.second);
        Slide slide(edge.first);
        slide.setDuration(1000);
        useTransition(slide);

        enterScene("scene1");   // mActivity.setContentView(R.layout.scene1)
        View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
        View* greenSquare = mSceneRoot->findViewById(gui_test::R::id::greenSquare);
        View* hello = mSceneRoot->findViewById(gui_test::R::id::hello);
        ViewGroup* sceneRoot = static_cast<ViewGroup*>(
                mSceneRoot->findViewById(gui_test::R::id::holder));
        ASSERT_NE(redSquare, nullptr);
        ASSERT_NE(greenSquare, nullptr);
        ASSERT_NE(hello, nullptr);
        ASSERT_NE(sceneRoot, nullptr);

        std::vector<std::unique_ptr<Trajectory>> trajectories;
        for (View* v : {redSquare, greenSquare, hello}) {
            trajectories.push_back(std::make_unique<Trajectory>(v));
        }
        pumpUntil([&trajectories] {
            for (const auto& t : trajectories) {
                if (t->points.empty()) return false;
            }
            return true;
        }, 1000);

        // The CTS's OnPreDrawListener asserts all three views are still
        // VISIBLE in the first preDraw after the visibility change (the
        // transition hides them only at its end).
        bool preDrawFired = false;
        int preDrawRed = -1, preDrawGreen = -1, preDrawHello = -1;
        ViewTreeObserver::OnPreDrawListener preDraw;
        preDraw = [&]() -> bool {
            if (!preDrawFired) {
                preDrawFired = true;
                preDrawRed = redSquare->getVisibility();
                preDrawGreen = greenSquare->getVisibility();
                preDrawHello = hello->getVisibility();
            }
            return true;
        };

        TransitionManager::beginDelayedTransition(sceneRoot, &slide);
        redSquare->setVisibility(View::INVISIBLE);
        greenSquare->setVisibility(View::INVISIBLE);
        hello->setVisibility(View::INVISIBLE);
        hello->getViewTreeObserver()->addOnPreDrawListener(preDraw);

        waitForStart(1000);
        waitForEnd(2000);

        EXPECT_TRUE(preDrawFired);
        EXPECT_EQ(View::VISIBLE, preDrawRed);
        EXPECT_EQ(View::VISIBLE, preDrawGreen);
        EXPECT_EQ(View::VISIBLE, preDrawHello);

        verifySlideMovement(trajectories[0]->points, edge.first, false);
        verifySlideMovement(trajectories[1]->points, edge.first, false);
        verifySlideMovement(trajectories[2]->points, edge.first, false);
        pumpUntilIdle(300);   // mInstrumentation.waitForIdleSync()

        verifyNoTranslationNear(redSquare);
        verifyNoTranslationNear(greenSquare);
        verifyNoTranslationNear(hello);
        EXPECT_EQ(View::INVISIBLE, redSquare->getVisibility());
        EXPECT_EQ(View::INVISIBLE, greenSquare->getVisibility());
        EXPECT_EQ(View::INVISIBLE, hello->getVisibility());

        hello->getViewTreeObserver()->removeOnPreDrawListener(preDraw);
    }
}

// testSlideIn: for every edge, targets set INVISIBLE first, then slid back in.
TEST_F(SlideEdgeCts, SlideIn) {
    for (const auto& edge : kSlideEdges) {
        SCOPED_TRACE(edge.second);
        Slide slide(edge.first);
        slide.setDuration(1000);
        useTransition(slide);

        enterScene("scene1");
        View* redSquare = mSceneRoot->findViewById(gui_test::R::id::redSquare);
        View* greenSquare = mSceneRoot->findViewById(gui_test::R::id::greenSquare);
        View* hello = mSceneRoot->findViewById(gui_test::R::id::hello);
        ViewGroup* sceneRoot = static_cast<ViewGroup*>(
                mSceneRoot->findViewById(gui_test::R::id::holder));
        ASSERT_NE(redSquare, nullptr);
        ASSERT_NE(greenSquare, nullptr);
        ASSERT_NE(hello, nullptr);
        ASSERT_NE(sceneRoot, nullptr);

        std::vector<std::unique_ptr<Trajectory>> trajectories;
        for (View* v : {redSquare, greenSquare, hello}) {
            trajectories.push_back(std::make_unique<Trajectory>(v));
        }
        pumpUntil([&trajectories] {
            for (const auto& t : trajectories) {
                if (t->points.empty()) return false;
            }
            return true;
        }, 1000);

        redSquare->setVisibility(View::INVISIBLE);
        greenSquare->setVisibility(View::INVISIBLE);
        hello->setVisibility(View::INVISIBLE);
        pumpUntilIdle(300);

        bool preDrawFired = false;
        int preDrawRed = -1, preDrawGreen = -1, preDrawHello = -1;
        ViewTreeObserver::OnPreDrawListener preDraw;
        preDraw = [&]() -> bool {
            if (!preDrawFired) {
                preDrawFired = true;
                preDrawRed = redSquare->getVisibility();
                preDrawGreen = greenSquare->getVisibility();
                preDrawHello = hello->getVisibility();
            }
            return true;
        };

        // now slide in
        TransitionManager::beginDelayedTransition(sceneRoot, &slide);
        redSquare->setVisibility(View::VISIBLE);
        greenSquare->setVisibility(View::VISIBLE);
        hello->setVisibility(View::VISIBLE);
        hello->getViewTreeObserver()->addOnPreDrawListener(preDraw);

        waitForStart(1000);
        waitForEnd(2000);

        EXPECT_TRUE(preDrawFired);
        EXPECT_EQ(View::VISIBLE, preDrawRed);
        EXPECT_EQ(View::VISIBLE, preDrawGreen);
        EXPECT_EQ(View::VISIBLE, preDrawHello);

        verifySlideMovement(trajectories[0]->points, edge.first, true);
        verifySlideMovement(trajectories[1]->points, edge.first, true);
        verifySlideMovement(trajectories[2]->points, edge.first, true);
        pumpUntilIdle(300);

        verifyNoTranslationNear(redSquare);
        verifyNoTranslationNear(greenSquare);
        verifyNoTranslationNear(hello);
        EXPECT_EQ(View::VISIBLE, redSquare->getVisibility());
        EXPECT_EQ(View::VISIBLE, greenSquare->getVisibility());
        EXPECT_EQ(View::VISIBLE, hello->getVisibility());

        hello->getViewTreeObserver()->removeOnPreDrawListener(preDraw);
    }
}

// ============================ SlideDefaultEdgeTest ============================

// testDefaultSide (detached): Slide defaults to BOTTOM.
TEST(SlideDefaultEdgeCts, DefaultSide) {
    Slide slide;
    EXPECT_EQ(Gravity::BOTTOM, slide.getSlideEdge());
}

// ============================ SlideBadEdgeTest ============================

// testBadSide (detached): every non-edge gravity must be rejected by both the
// constructor and the setter. android throws IllegalArgumentException; the
// port throws std::invalid_argument (slide.cc setSlideEdge default case).
TEST(SlideBadEdgeCts, BadSide) {
    for (const auto& bad : kBadEdges) {
        SCOPED_TRACE(bad.second);
        bool ctorThrew = false;
        try {
            Slide byCtor(bad.first);
        } catch (const std::invalid_argument&) {
            ctorThrew = true;
        }
        EXPECT_TRUE(ctorThrew) << "Should not be able to set slide edge to " << bad.second;

        bool setterThrew = false;
        try {
            Slide bySetter;
            bySetter.setSlideEdge(bad.first);
        } catch (const std::invalid_argument&) {
            setterThrew = true;
        }
        EXPECT_TRUE(setterThrew) << "Should not be able to set slide edge to " << bad.second;
    }
}

// ============================ PropagationTest ============================

// testCircularPropagation: captured property set, visibility accessors, view
// centers, then epicenter-relative delays (radial order) and speed saturation.
TEST_F(PropagationCts, CircularPropagation) {
    enterScene("scene10");

    Fade transition;   // any Transition host (the CTS uses its TestTransition)
    auto propagation = std::make_shared<CircularPropagation>();
    transition.setPropagation(propagation);

    TransitionValues redValues(mSceneRoot->findViewById(gui_test::R::id::redSquare));
    propagation->captureValues(&redValues);

    // Only the reported propagation properties are set
    for (const std::string& prop : propagation->getPropagationProperties()) {
        EXPECT_GT(redValues.values.count(prop), 0u) << prop;
    }
    EXPECT_EQ(propagation->getPropagationProperties().size(), redValues.values.size());

    // check the visibility
    EXPECT_EQ(View::VISIBLE, propagation->getViewVisibility(&redValues));
    EXPECT_EQ(View::GONE, propagation->getViewVisibility(nullptr));

    // Check the positions
    int pos[2] = {0, 0};
    redValues.view->getLocationOnScreen(pos);
    pos[0] += redValues.view->getWidth() / 2;
    pos[1] += redValues.view->getHeight() / 2;
    EXPECT_EQ(pos[0], propagation->getViewX(&redValues));
    EXPECT_EQ(pos[1], propagation->getViewY(&redValues));

    RedSquareEpicenter epicenter(redValues.view);
    transition.setEpicenterCallback(&epicenter);

    const long redDelay = getDelay(&transition, gui_test::R::id::redSquare);
    // red square's delay should be 0 since it is at the epicenter
    EXPECT_EQ(0, redDelay);

    // The green square is on the upper-right
    const long greenDelay = getDelay(&transition, gui_test::R::id::greenSquare);
    EXPECT_LT(greenDelay, redDelay);

    // The blue square is on the lower-right
    const long blueDelay = getDelay(&transition, gui_test::R::id::blueSquare);
    EXPECT_LT(blueDelay, greenDelay);

    // Test propagation speed
    propagation->setPropagationSpeed(1000000000.f);
    EXPECT_EQ(0, getDelay(&transition, gui_test::R::id::blueSquare));
}

TEST_F(PropagationCts, SidePropagationBottom) {
    runSidePropagationArm(Gravity::BOTTOM, "BOTTOM");
}

TEST_F(PropagationCts, SidePropagationTop) {
    runSidePropagationArm(Gravity::TOP, "TOP");
}

TEST_F(PropagationCts, SidePropagationRight) {
    runSidePropagationArm(Gravity::RIGHT, "RIGHT");
}

TEST_F(PropagationCts, SidePropagationLeft) {
    runSidePropagationArm(Gravity::LEFT, "LEFT");
}
