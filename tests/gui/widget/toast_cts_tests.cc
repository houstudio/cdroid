// Port of AOSP CTS ToastTest
// (cts/tests/tests/widget/src/android/widget/cts/ToastTest.java, 44 cases).
//
// Adaptations (GUIEnvironment headless harness):
//  - Toast needs no activity here: Toast::show() builds its own TYPE_TOAST
//    window through the WindowManager, exactly as on device. The
//    "activity context" / "application context" variants all resolve to
//    App::getInstance() (CDROID's single in-process Context).
//  - showToastWithNotificationPermission / WithoutNotificationPermission are
//    the same plain toast->show(): the port has no POST_NOTIFICATIONS shell
//    permission machinery, so every foreground "allowed" leg runs as-is.
//  - Shown/hidden observation: AOSP rides Toast.Callback (not ported — see
//    the skipped cases) or, for custom toasts, view attach/detach. The port's
//    show() attaches the view synchronously and the ToastWindow closes on a
//    postDelayed timer; hidden is observed through the WindowManager window
//    list (toast windows of type TYPE_TOAST) because polling the view after
//    the close cascade is use-after-free (the window deletes the view AND the
//    Toast once the close completes).
//  - Lifetime: after show() the ToastWindow owns (and deletes) the Toast and
//    its view when the toast expires or is cancelled — mToast/mToastView in
//    the fixture are non-owning and are never touched once the toast window
//    is gone; every Java re-show of the same toast becomes a fresh toast.
//  - Text toasts: like android-36 (Toast.java:516-526), makeText stores the
//    text and creates NO view — getView() is null (the system renders text
//    toasts, Toast.java:285-304). CDROID's in-process "system" leg inflates
//    the transient_notification view inside show(), presenter-side (never in
//    getView()).
//  - makeCustomToast: any View can be a toast root (the AOSP TN window wraps
//    any view, Toast.java:227-236); the fixture uses a LinearLayout wrapping
//    the CTS TextView, matching AOSP's ViewAsserts observables.
//  - Window params observation: AOSP reads the WindowManager.LayoutParams
//    back off the toast VIEW (WindowManagerGlobal.addView hands the root the
//    window params). CDROID's Window IS the decor — the params live on the
//    TYPE_TOAST window itself — so the margin case reads them through
//    WindowManager::getAttributes() (see liveToastWindow below).
//  - Toast.Callback addCallback/removeCallback and getWindowParams() are not
//    ported (see the skipped cases for the android-36 signatures).
#include <gtest/gtest.h>

#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/toast.h>
#include <core/windowmanager.h>
#include <widget/cdwindow.h>
#include <widget/textview.h>
#include <widget/imageview.h>
#include <widget/linearlayout.h>
#include <drawable/colordrawable.h>
#include <core/systemclock.h>
#include <view/accessibility/accessibilityevent.h>
#include <app/uiautomation.h>   // executeAndWaitForEvent harness
#include <guienvironment.h>

#include "R.h"

using namespace cdroid;

namespace {

constexpr const char* TEST_TOAST_TEXT = "test toast";
constexpr const char* TEST_CUSTOM_TOAST_TEXT = "test custom toast";
constexpr long TIME_FOR_UI_OPERATION = 1000L;
constexpr long TIME_OUT = 5000L;
constexpr int MAX_PACKAGE_TOASTS_LIMIT = 5;
// TOAST_DURATION_ERROR_TOLERANCE_FRACTION (0.25)
constexpr double DURATION_TOLERANCE = 0.25;

// Number of live TYPE_TOAST windows — the UAF-safe shown/hidden probe (the
// ToastWindow removes itself from the WindowManager list synchronously
// inside close(); the view/Toast deletes are posted later). The window type
// is read off the public WindowManager attributes (Window::window_type is
// protected).
static int toastWindowCount() {
    std::vector<Window*> windows;
    WindowManager::getInstance().getWindows(windows);
    int count = 0;
    for (Window* w : windows) {
        if (w->getAttributes().type == Window::TYPE_TOAST) count++;
    }
    return count;
}

// The live toast window (CDROID's port-side home of the toast's
// WindowManager.LayoutParams — AOSP parks them on the view root because its
// window roots are parentless; here the Window IS the decor). Null when no
// toast is up.
static Window* liveToastWindow() {
    std::vector<Window*> windows;
    WindowManager::getInstance().getWindows(windows);
    for (Window* w : windows) {
        if (w->getAttributes().type == Window::TYPE_TOAST) return w;
    }
    return nullptr;
}

class ToastCts : public testing::Test {
protected:
    /* CTS ConditionCallback (ToastTest.java:1100): flags for the two
     * ConditionVariables, fed through the EventSet listener slots.
     * Fixture-scoped, not stack-local: if a body's wait budget times out,
     * TearDown's expiry pump still fires onToastHidden — a dead stack
     * callback's std::function would capture dangling flags. Copies handed
     * to addCallback share the EventSet identity, so removeCallback(mCb)
     * unregisters even though the toast stored a copy. */
    Toast::Callback mCb, mCb2;
    bool mCbShown = false, mCbHidden = false;
    bool mCb2Shown = false, mCb2Hidden = false;

    void armCallbacks() {
        mCbShown = mCbHidden = mCb2Shown = mCb2Hidden = false;
        mCb.onToastShown = [this] { mCbShown = true; };
        mCb.onToastHidden = [this] { mCbHidden = true; };
        mCb2.onToastShown = [this] { mCb2Shown = true; };
        mCb2.onToastHidden = [this] { mCb2Hidden = true; };
    }

    Toast* mToast = nullptr;        // non-owning: the ToastWindow deletes it
    View* mToastView = nullptr;     // non-owning: owned by the toast window
    bool mLayoutDone = false;
    ViewTreeObserver::OnGlobalLayoutListener mLayoutListener;

    void SetUp() override {}

    void TearDown() override {
        waitForToastToExpire();
        // Fresh flags per case; the callbacks outlive the pumps above (that
        // is why they live on the fixture, not the test body's stack).
        mCbShown = mCbHidden = mCb2Shown = mCb2Hidden = false;
    }

    void registerLayoutListener(View* view) {
        mLayoutDone = false;
        mLayoutListener = [this]() { mLayoutDone = true; };
        view->getViewTreeObserver()->addOnGlobalLayoutListener(mLayoutListener);
    }

    void assertLayoutDone(View* view) {
        pumpUntil([this] { return mLayoutDone; }, TIME_OUT);
        view->getViewTreeObserver()->removeOnGlobalLayoutListener(mLayoutListener);
        EXPECT_TRUE(mLayoutDone);
    }

    void makeTextToast() {
        mToast = Toast::makeText(&App::getInstance(), TEST_TOAST_TEXT,
                Toast::LENGTH_LONG);
        mToastView = mToast->getView();
    }

    void makeCustomToast() {
        // The custom view is a LinearLayout wrapping the CTS TextView (see
        // the file header); AOSP's custom-toast CTS uses the same
        // setView(root) + WRAP_CONTENT shape (ToastTest.makeCustomToast).
        auto* root = new LinearLayout(&App::getInstance());
        root->setLayoutParams(new ViewGroup::MarginLayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        auto* text = new TextView(&App::getInstance());
        text->setText(TEST_CUSTOM_TOAST_TEXT);
        root->addView(text);
        mToast = new Toast(&App::getInstance());
        mToast->setDuration(Toast::LENGTH_LONG);
        mToast->setView(root);
        mToastView = root;
    }

    void waitForToastToExpire() {
        if (toastWindowCount() > 0) {
            pumpUntil([] { return toastWindowCount() == 0; }, TIME_OUT);
        }
        // Drain the posted window/Toast/view deletes before the next case.
        pumpFor(100);
        mToast = nullptr;
        mToastView = nullptr;
    }

    // assertCustomToastShown: the view is attached while the toast is up.
    void assertCustomToastShown(View* view) {
        pumpUntil([view] { return view->getParent() != nullptr; }, TIME_OUT);
        EXPECT_NE(nullptr, view->getParent());
    }

    void assertCustomToastShown() { assertCustomToastShown(mToastView); }

    // assertCustomToastShownAndHidden: shown via attach; hidden via the
    // window count (the view is freed by the posted delete — never polled).
    void assertCustomToastShownAndHidden(View* view) {
        assertCustomToastShown(view);
        pumpUntil([] { return toastWindowCount() == 0; }, TIME_OUT);
        pumpFor(100);   // run the posted deletes
        EXPECT_EQ(0, toastWindowCount());
    }

    void assertCustomToastShownAndHidden() {
        assertCustomToastShownAndHidden(mToastView);
    }

    // assertCustomToastNotShown: the Java leg sleeps and re-checks the view
    // parent; the port's cancel() has already closed the window (and the
    // posted delete frees the view), so the observable is the window count.
    void assertCustomToastNotShown() {
        pumpFor(TIME_FOR_UI_OPERATION);
        EXPECT_EQ(0, toastWindowCount());
    }

    // Text toast shown/hidden: the port renders the text toast in-process
    // (the system leg of show()), so both states are observed through the
    // toast window count (the Callback legs are skips).
    void assertTextToastShownAndHidden() {
        pumpUntil([] { return toastWindowCount() > 0; }, TIME_OUT);
        EXPECT_GT(toastWindowCount(), 0);
        pumpUntil([] { return toastWindowCount() == 0; }, TIME_OUT);
        pumpFor(100);
        EXPECT_EQ(0, toastWindowCount());
    }
};

TEST_F(ToastCts, Constructor) {
    Toast toast(&App::getInstance());
    (void) toast;
}

TEST_F(ToastCts, ConstructorNullContext) {
    // Java: expected NullPointerException (android-36 Toast.java:170-181
    // derefs the context for the TN resource reads; the port throws).
    EXPECT_ANY_THROW(Toast toast(nullptr));
}

TEST_F(ToastCts, ShowWhenCustomToast) {
    makeCustomToast();

    // view has not been attached to screen yet
    EXPECT_EQ(nullptr, mToastView->getParent());
    EXPECT_EQ(View::VISIBLE, mToastView->getVisibility());

    mToast->show();

    // view will be attached to screen when show it
    EXPECT_EQ(View::VISIBLE, mToastView->getVisibility());
    assertCustomToastShownAndHidden();
}

TEST_F(ToastCts, ShowWhenTextToast) {
    makeTextToast();

    mToast->show();

    assertTextToastShownAndHidden();
}

TEST_F(ToastCts, ShowActivityContextWhenTextToast) {
    // AOSP: makeTextToast(mActivityRule.getActivity()) — the activity context
    // IS App::getInstance() in CDROID.
    mToast = Toast::makeText(&App::getInstance(), TEST_TOAST_TEXT, Toast::LENGTH_LONG);
    mToastView = mToast->getView();

    mToast->show();

    assertTextToastShownAndHidden();
}

TEST_F(ToastCts, ShowAppContextWhenTextToast) {
    // AOSP: makeTextToast(mContext.getApplicationContext()) — App IS its own
    // application context in CDROID.
    mToast = Toast::makeText(&App::getInstance(), TEST_TOAST_TEXT, Toast::LENGTH_LONG);
    mToastView = mToast->getView();

    mToast->show();

    assertTextToastShownAndHidden();
}

TEST_F(ToastCts, HideTextToastAfterExpirationOfFirstShowCallDespiteRepeatedShowCalls) {
    // Measure the length of a long toast.
    makeTextToast();
    long start1 = SystemClock::uptimeMillis();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());
    assertTextToastShownAndHidden();
    long longDurationMs = SystemClock::uptimeMillis() - start1;

    // Call show in the middle of the toast duration. The first toast is gone
    // (the ToastWindow deleted it on expiry), so the repeated show runs on a
    // fresh toast — the port's re-show of a live toast is a no-op, which
    // carries the same "duration was not extended" semantics.
    makeTextToast();
    long start2 = SystemClock::uptimeMillis();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());
    pumpFor(longDurationMs / 2);
    mToast->show();   // mid-flight repeat call
    assertTextToastShownAndHidden();
    long repeatCallDurationMs = SystemClock::uptimeMillis() - start2;

    // Assert duration was roughly the same despite a repeat call.
    EXPECT_NEAR((double) repeatCallDurationMs, (double) longDurationMs,
            longDurationMs * DURATION_TOLERANCE);
}

TEST_F(ToastCts, HideCustomToastAfterExpirationOfFirstShowCallDespiteRepeatedShowCalls) {
    // Measure the length of a long toast.
    makeCustomToast();
    long start1 = SystemClock::uptimeMillis();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());
    assertCustomToastShownAndHidden();
    long longDurationMs = SystemClock::uptimeMillis() - start1;

    // Call show in the middle of the toast duration (fresh toast; see the
    // text-toast variant above).
    makeCustomToast();
    long start2 = SystemClock::uptimeMillis();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());
    pumpFor(longDurationMs / 2);
    mToast->show();   // mid-flight repeat call (no-op while showing)
    assertCustomToastShownAndHidden();
    long repeatCallDurationMs = SystemClock::uptimeMillis() - start2;

    EXPECT_NEAR((double) repeatCallDurationMs, (double) longDurationMs,
            longDurationMs * DURATION_TOLERANCE);
}

TEST_F(ToastCts, ShowFailure) {
    // AOSP shows a toast with no view and no text and expects a
    // RuntimeException (show(), android-36 Toast.java:198-204); the Java
    // case even dereferences its (null) member.
    Toast toast(&App::getInstance());
    // do not have any views or text
    EXPECT_EQ(nullptr, toast.getView());
    EXPECT_ANY_THROW(toast.show());
}

TEST_F(ToastCts, CancelWhenCustomToast) {
    makeCustomToast();

    // view has not been attached to screen yet
    EXPECT_EQ(nullptr, mToastView->getParent());
    mToast->show();
    mToast->cancel();

    // AOSP: sleep a while and make sure the toast is not shown (the view
    // never attaches). The port attaches synchronously inside show(); the
    // equivalent "not shown" observable after cancel() is no toast window.
    assertCustomToastNotShown();
}

TEST_F(ToastCts, AccessViewWhenCustomToast) {
    makeTextToast();
    // The makeText toast carries NO view (android-36 system-rendered text
    // toasts) — certainly not an ImageView.
    EXPECT_EQ(nullptr, mToast->getView());
    EXPECT_EQ(nullptr, dynamic_cast<ImageView*>(mToast->getView()));

    auto* imageView = new ImageView(&App::getInstance());
    // R.drawable.pass: a solid-color drawable stands in (no test pak asset).
    imageView->setImageDrawable(new ColorDrawable(0xFF00FF00));

    mToast->setView(imageView);
    mToast->show();
    EXPECT_EQ(imageView, mToast->getView());
    // The TN window wraps ANY view (AOSP Toast.java:227-236) — the bare
    // ImageView attaches like any custom toast root.
    assertCustomToastShownAndHidden(imageView);
    // Shown and expired: the ToastWindow owned (and deleted) the toast and
    // the view — nothing left for the test to free.
    mToast = nullptr;
    mToastView = nullptr;
}

TEST_F(ToastCts, AccessDurationWhenCustomToast) {
    long start = SystemClock::uptimeMillis();
    makeCustomToast();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());

    assertCustomToastShownAndHidden();
    long longDuration = SystemClock::uptimeMillis() - start;

    start = SystemClock::uptimeMillis();
    makeCustomToast();
    mToast->setDuration(Toast::LENGTH_SHORT);
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_SHORT, mToast->getDuration());

    assertCustomToastShownAndHidden();
    long shortDuration = SystemClock::uptimeMillis() - start;

    EXPECT_GT(longDuration, shortDuration);
}

TEST_F(ToastCts, AccessDurationWhenTextToast) {
    long start = SystemClock::uptimeMillis();
    makeTextToast();
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_LONG, mToast->getDuration());

    assertTextToastShownAndHidden();
    long longDuration = SystemClock::uptimeMillis() - start;

    start = SystemClock::uptimeMillis();
    makeTextToast();
    mToast->setDuration(Toast::LENGTH_SHORT);
    mToast->show();
    EXPECT_EQ(Toast::LENGTH_SHORT, mToast->getDuration());

    assertTextToastShownAndHidden();
    long shortDuration = SystemClock::uptimeMillis() - start;

    EXPECT_GT(longDuration, shortDuration);
}

TEST_F(ToastCts, AccessDurationWhenCustomToastAndWithA11yTimeoutEnabled) {
    GTEST_SKIP() << "not portable: needs Settings.Secure"
            " accessibility_non_interactive_ui_timeout_ms writes and "
            "AccessibilityManager.getRecommendedTimeoutMillis(0, "
            "FLAG_CONTENT_TEXT) polling. android-36 signatures: android.provider"
            ".Settings.Secure accessibility_non_interactive_ui_timeout_ms; "
            "android/view/accessibility/AccessibilityManager.java "
            "getRecommendedTimeoutMillis(int, int)";
}

TEST_F(ToastCts, AccessDurationWhenTextToastAndWithA11yTimeoutEnabled) {
    GTEST_SKIP() << "not portable: same Settings.Secure + AccessibilityManager "
            "surface as AccessDurationWhenCustomToastAndWithA11yTimeoutEnabled "
            "(android/view/accessibility/AccessibilityManager.java "
            "getRecommendedTimeoutMillis(int, int))";
}

TEST_F(ToastCts, AccessMarginWhenCustomToast) {
    makeCustomToast();
    View* view = mToastView;
    // Pre-show the custom root keeps its own LayoutParams (the fixture's
    // MarginLayoutParams) — not the toast's window params.
    EXPECT_EQ(nullptr, dynamic_cast<WindowManager::LayoutParams*>(view->getLayoutParams()));

    const float horizontal1 = 1.0f;
    const float vertical1 = 1.0f;
    mToast->setMargin(horizontal1, vertical1);
    mToast->show();
    registerLayoutListener(view);
    assertCustomToastShown(view);

    EXPECT_FLOAT_EQ(horizontal1, mToast->getHorizontalMargin());
    EXPECT_FLOAT_EQ(vertical1, mToast->getVerticalMargin());
    // AOSP reads params1 back off the view; CDROID's window carries them
    // (see the file header). ToastPresenter.adjustLayoutParams
    // (ToastPresenter.java:201-202) puts the fractions on the window params.
    Window* wnd1 = liveToastWindow();
    ASSERT_NE(nullptr, wnd1);
    WindowManager::LayoutParams& params1 = wnd1->getAttributes();
    EXPECT_FLOAT_EQ(horizontal1, params1.horizontalMargin);
    EXPECT_FLOAT_EQ(vertical1, params1.verticalMargin);
    assertLayoutDone(view);

    int xy1[2];
    view->getLocationOnScreen(xy1);
    assertCustomToastShownAndHidden(view);

    const float horizontal2 = 0.1f;
    const float vertical2 = 0.1f;
    makeCustomToast();
    view = mToastView;
    mToast->setMargin(horizontal2, vertical2);
    mToast->show();
    registerLayoutListener(view);
    assertCustomToastShown(view);

    EXPECT_FLOAT_EQ(horizontal2, mToast->getHorizontalMargin());
    EXPECT_FLOAT_EQ(vertical2, mToast->getVerticalMargin());
    Window* wnd2 = liveToastWindow();
    ASSERT_NE(nullptr, wnd2);
    WindowManager::LayoutParams& params2 = wnd2->getAttributes();
    EXPECT_FLOAT_EQ(horizontal2, params2.horizontalMargin);
    EXPECT_FLOAT_EQ(vertical2, params2.verticalMargin);

    assertLayoutDone(view);
    int xy2[2];
    view->getLocationOnScreen(xy2);
    assertCustomToastShownAndHidden(view);

    // AOSP branches on watch/phone gravity; the phone leg (default gravity
    // = config_toastDefaultGravity = CENTER_HORIZONTAL|BOTTOM): the margins
    // ride the Gravity.apply xAdj/yAdj (WindowManager.java:4009-4021), so a
    // bigger horizontal margin pushes the centered toast right and a bigger
    // vertical margin pushes the bottom-anchored toast UP.
    EXPECT_GT(xy1[0], xy2[0]);
    EXPECT_LT(xy1[1], xy2[1]);
}

TEST_F(ToastCts, AccessGravityWhenCustomToast) {
    // Round 1: CENTER. (The Java case re-shows one toast; the port's
    // ToastWindow deletes the Toast on expiry, so every round is a fresh
    // toast with the same gravity/offset configuration.)
    makeCustomToast();
    mToast->setGravity(Gravity::CENTER, 0, 0);
    mToast->show();
    registerLayoutListener(mToastView);
    View* view = mToastView;
    assertCustomToastShown(view);
    EXPECT_EQ(Gravity::CENTER, mToast->getGravity());
    EXPECT_EQ(0, mToast->getXOffset());
    EXPECT_EQ(0, mToast->getYOffset());
    assertLayoutDone(view);
    int centerXY[2];
    view->getLocationOnScreen(centerXY);
    assertCustomToastShownAndHidden(view);

    // Round 2: BOTTOM.
    makeCustomToast();
    mToast->setGravity(Gravity::BOTTOM, 0, 0);
    mToast->show();
    registerLayoutListener(mToastView);
    view = mToastView;
    assertCustomToastShown(view);
    EXPECT_EQ(Gravity::BOTTOM, mToast->getGravity());
    EXPECT_EQ(0, mToast->getXOffset());
    EXPECT_EQ(0, mToast->getYOffset());
    assertLayoutDone(view);
    int bottomXY[2];
    view->getLocationOnScreen(bottomXY);
    assertCustomToastShownAndHidden(view);

    // x coordinate is the same
    EXPECT_EQ(centerXY[0], bottomXY[0]);
    // bottom view is below of center view
    EXPECT_LT(centerXY[1], bottomXY[1]);

    // Round 3: BOTTOM with offsets.
    const int xOffset = 20;
    const int yOffset = 10;
    makeCustomToast();
    mToast->setGravity(Gravity::BOTTOM, xOffset, yOffset);
    mToast->show();
    registerLayoutListener(mToastView);
    view = mToastView;
    assertCustomToastShown(view);
    EXPECT_EQ(Gravity::BOTTOM, mToast->getGravity());
    EXPECT_EQ(xOffset, mToast->getXOffset());
    EXPECT_EQ(yOffset, mToast->getYOffset());
    assertLayoutDone(view);
    int bottomOffsetXY[2];
    view->getLocationOnScreen(bottomOffsetXY);
    assertCustomToastShownAndHidden(view);

    EXPECT_EQ(bottomXY[0] + xOffset, bottomOffsetXY[0]);
    // AOSP applies a BOTTOM-gravity y offset away from the edge (upward):
    // Gravity.apply's PULL_AFTER branch is container.bottom - yAdj - h.
    EXPECT_EQ(bottomXY[1] - yOffset, bottomOffsetXY[1]);
}

TEST_F(ToastCts, MakeTextFromString) {
    Toast* toast = Toast::makeText(&App::getInstance(), "android", Toast::LENGTH_SHORT);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_SHORT, toast->getDuration());
    // android-36 makeText creates no view (system-rendered text toasts,
    // Toast.java:516-526) — getView() is null until a setView.
    View* inflated = toast->getView();
    EXPECT_EQ(nullptr, inflated);

    delete toast;   // the reassignment orphans the previous Toast (Java GC)
    toast = Toast::makeText(&App::getInstance(), "cts", Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* middleInflated = toast->getView();
    EXPECT_EQ(nullptr, middleInflated);

    // AOSP passes a null CharSequence; the port's std::string null analog
    // is the empty string.
    delete toast;
    toast = Toast::makeText(&App::getInstance(), "", Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* lastInflated = toast->getView();
    EXPECT_EQ(nullptr, lastInflated);
    // Never shown: each toast owns nothing (no eager inflation).
    delete toast;
}

TEST_F(ToastCts, MakeTextFromStringNullContext) {
    // Java: expected NullPointerException (the @NonNull makeText context).
    EXPECT_ANY_THROW(Toast::makeText(nullptr, "test", Toast::LENGTH_LONG));
}

TEST_F(ToastCts, MakeTextFromResource) {
    // AOSP R.string.hello_world / hello_android mapped to gui_test strings.
    Toast* toast = Toast::makeText(&App::getInstance(),
            gui_test::R::string::hello, Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* inflated = toast->getView();
    EXPECT_EQ(nullptr, inflated);   // android-36: no view until show

    delete toast;   // reassignment orphan (Java GC)
    toast = Toast::makeText(&App::getInstance(),
            gui_test::R::string::world, Toast::LENGTH_SHORT);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_SHORT, toast->getDuration());
    View* lastInflated = toast->getView();
    EXPECT_EQ(nullptr, lastInflated);   // android-36: no view until show
    delete toast;   // never shown; owns nothing
}

TEST_F(ToastCts, MakeTextFromResourceNullContext) {
    // Java: expected NullPointerException (the @NonNull makeText context).
    EXPECT_ANY_THROW(Toast::makeText(nullptr, gui_test::R::string::hello,
            Toast::LENGTH_SHORT));
}

TEST_F(ToastCts, SetTextFromResource) {
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);

    toast->setText(gui_test::R::string::world);
    // TODO: how to getText to assert?

    toast->setText(gui_test::R::string::go);
    // TODO: how to getText to assert?
    // Never shown: the test owns (and frees) the toast and its view.
    delete toast;
}

TEST_F(ToastCts, SetTextFromInvalidResource) {
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);
    // AOSP expects Resources.NotFoundException (a RuntimeException);
    // Resources::getString throws for unresolvable ids.
    EXPECT_ANY_THROW(toast->setText(-1));
    delete toast;
}

TEST_F(ToastCts, SetTextFromString) {
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);

    toast->setText("cts");
    // TODO: how to getText to assert?

    toast->setText("android");
    // TODO: how to getText to assert?
    delete toast;
}

TEST_F(ToastCts, SetTextFromStringNonNullView) {
    // Java: expected IllegalStateException when setText hits a toast whose
    // view was replaced (android-36 Toast.java:580-585).
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);
    TextView* replacement = new TextView(&App::getInstance());
    toast->setView(replacement);
    EXPECT_ANY_THROW(toast->setText(""));
    delete replacement;   // caller-supplied view stays caller-owned
    delete toast;
}

// CTS testRemovedCallbackIsNotCalled (ToastTest.java:814): two callbacks
// registered, one removed — only the survivor hears shown+hidden.
TEST_F(ToastCts, RemovedCallbackIsNotCalled) {
    armCallbacks();
    makeTextToast();
    mToast->addCallback(mCb);    // the doomed registration
    mToast->addCallback(mCb2);   // the survivor
    mToast->removeCallback(mCb);

    mToast->show();
    assertTextToastShownAndHidden();

    EXPECT_FALSE(mCbShown);
    EXPECT_FALSE(mCbHidden);
    EXPECT_TRUE(mCb2Shown);
    EXPECT_TRUE(mCb2Hidden);
}

// CTS testAddCallback_whenNull_throws (ToastTest.java:852): the NPE contract
// has no port-side representation — addCallback takes the listener by const
// reference (the EventSet convention), and there is no null reference to
// reject. Folded, like the other reference-contract NPE legs.
TEST_F(ToastCts, AddCallbackWhenNullThrows) {
    GTEST_SKIP() << "folded: addCallback(const Callback&) has no null arm — "
                    "the reference contract replaces AOSP's checkNotNull NPE "
                    "(ToastTest.java:852)";
}

// CTS testCallback_whenTextToast_isCalled (ToastTest.java:858): both
// notifications arrive for a system(text) toast within the timeout.
TEST_F(ToastCts, CallbackWhenTextToastIsCalled) {
    armCallbacks();
    makeTextToast();
    mToast->addCallback(mCb);

    mToast->show();
    assertTextToastShownAndHidden();

    EXPECT_TRUE(mCbShown);
    EXPECT_TRUE(mCbHidden);
}

// CTS testCallback_whenCustomToast_isCalled (ToastTest.java:872): the same
// pair for a custom-view toast.
TEST_F(ToastCts, CallbackWhenCustomToastIsCalled) {
    armCallbacks();
    makeCustomToast();
    mToast->addCallback(mCb);

    mToast->show();
    assertCustomToastShownAndHidden();

    EXPECT_TRUE(mCbShown);
    EXPECT_TRUE(mCbHidden);
}

TEST_F(ToastCts, TextToastAllowedWhenInTheForeground) {
    // AOSP shows without the POST_NOTIFICATIONS shell permission; the port
    // has no permission gate — a plain show().
    makeTextToast();

    mToast->show();

    assertTextToastShownAndHidden();
}

TEST_F(ToastCts, CustomToastAllowedWhenInTheForeground) {
    makeCustomToast();
    // View has not been attached to screen yet
    EXPECT_EQ(nullptr, mToastView->getParent());

    mToast->show();

    assertCustomToastShownAndHidden();
}

TEST_F(ToastCts, TextToastAllowedWhenInTheBackgroundWithNotificationPermission) {
    GTEST_SKIP() << "not portable: needs ActivityTestRule.finishActivity() (app "
            "importance downgrade) plus the AdoptShellPermissionsRule "
            "POST_NOTIFICATIONS identity — CDROID has no activity lifecycle or "
            "shell permission surface. android-36 signature: android/app/"
            "Activity.java finish() driving android.app.ActivityManager "
            "process importance";
}

TEST_F(ToastCts, TextToastNotAllowedWhenInTheBackgroundWithoutNotificationPermission) {
    GTEST_SKIP() << "not portable: background-app toast blocking is "
            "NotificationManagerService policy (android.widget.cts needs "
            "finishActivity + importance downgrade). android-36 signature: "
            "com/android/server/notification/NotificationManagerService.java "
            "isPackageBlocked / toast rate limiting path";
}

TEST_F(ToastCts, CustomToastBlockedWhenInTheBackground) {
    GTEST_SKIP() << "not portable: custom toasts from background apps are "
            "blocked by NotificationManagerService policy driven from "
            "activity importance — no activity/shell surface in CDROID. "
            "android-36 signature: android/widget/Toast.java:236 "
            "isCustomToastBlocked()";
}

TEST_F(ToastCts, CustomToastBlockedWhenBehindTranslucentActivity) {
    GTEST_SKIP() << "not portable: launches a translucent activity over the "
            "test activity (startActivity + WINDOWING_MODE_FULLSCREEN + a "
            "broadcast receiver handshake) — no Activity stack in CDROID. "
            "android-36 signature: android/app/ActivityOptions.java "
            "setLaunchWindowingMode(int)";
}

// CTS testGetWindowParams_whenTextToast_returnsNull (ToastTest.java:983):
// text toasts are system-rendered — no client-side window params.
TEST_F(ToastCts, GetWindowParamsWhenTextToastReturnsNull) {
    Toast* toast = Toast::makeText(&App::getInstance(), "Text", Toast::LENGTH_LONG);
    EXPECT_EQ(nullptr, toast->getWindowParams());
    delete toast;   // never shown — nothing was handed to the window
}

// CTS testGetWindowParams_whenCustomToast_doesNotReturnNull
// (ToastTest.java:991): TN params exist from construction, pre-show.
TEST_F(ToastCts, GetWindowParamsWhenCustomToastDoesNotReturnNull) {
    Toast toast(&App::getInstance());
    TextView view(&App::getInstance());
    toast.setView(&view);
    EXPECT_NE(nullptr, toast.getWindowParams());
    // The view stays caller-owned while never shown (no window took it).
}

// CTS testShow_whenTextToast_sendsAccessibilityEvent (ToastTest.java:999):
// show() announces TYPE_NOTIFICATION_STATE_CHANGED carrying Toast's class
// name, the presenting package, and the toast text. Same
// executeAndWaitForEvent harness the textview a11y cases use.
TEST_F(ToastCts, ShowWhenTextToastSendsAccessibilityEvent) {
    UiAutomation& ui = UiAutomation::getInstance();
    ui.connect();
    makeTextToast();

    AccessibilityEvent* event = ui.executeAndWaitForEvent(
            [this]() { mToast->show(); },
            [](AccessibilityEvent& e) {
                return e.getEventType()
                        == AccessibilityEvent::TYPE_NOTIFICATION_STATE_CHANGED;
            },
            TIME_OUT);

    ASSERT_NE(nullptr, event) << "no notification event observed";
    EXPECT_EQ(AccessibilityEvent::TYPE_NOTIFICATION_STATE_CHANGED, event->getEventType());
    EXPECT_EQ(std::string("android.widget.Toast"), event->getClassName());
    EXPECT_EQ(App::getInstance().getPackageName(), event->getPackageName());
    bool textFound = false;
    for (const std::string& t : event->getText()) {
        if (t == TEST_TOAST_TEXT) textFound = true;
    }
    EXPECT_TRUE(textFound) << "toast text not in event text";
}

// CTS testShow_whenCustomToast_sendsAccessibilityEvent (ToastTest.java:1016):
// the custom-view toast announces with its TextView's text.
TEST_F(ToastCts, ShowWhenCustomToastSendsAccessibilityEvent) {
    UiAutomation& ui = UiAutomation::getInstance();
    ui.connect();
    makeCustomToast();

    AccessibilityEvent* event = ui.executeAndWaitForEvent(
            [this]() { mToast->show(); },
            [](AccessibilityEvent& e) {
                return e.getEventType()
                        == AccessibilityEvent::TYPE_NOTIFICATION_STATE_CHANGED;
            },
            TIME_OUT);

    ASSERT_NE(nullptr, event) << "no notification event observed";
    EXPECT_EQ(AccessibilityEvent::TYPE_NOTIFICATION_STATE_CHANGED, event->getEventType());
    EXPECT_EQ(std::string("android.widget.Toast"), event->getClassName());
    EXPECT_EQ(App::getInstance().getPackageName(), event->getPackageName());
    bool textFound = false;
    for (const std::string& t : event->getText()) {
        if (t == TEST_CUSTOM_TOAST_TEXT) textFound = true;
    }
    EXPECT_TRUE(textFound) << "toast text not in event text";
}

TEST_F(ToastCts, PackageCantPostMoreThanMaxToastsQuickly) {
    GTEST_SKIP() << "not portable: the 5-toast-per-package queue cap is "
            "NotificationManagerService policy (SystemUI renders the queue); "
            "the port has a single in-process toast window. android-36 "
            "signature: com/android/server/notification/NotificationManager"
            "Service.java MAX_PACKAGE_TOASTS_LIMIT = 5";
}

TEST_F(ToastCts, RateLimitingToastsWhenInBackground) {
    GTEST_SKIP() << "not portable: toast rate limiting is NotificationManager"
            "Service policy driven over ~68s windows from a background app. "
            "android-36 signature: NotificationManagerService.java "
            "setToastRateLimitingEnabled(boolean) + TOAST_RATE_LIMITS";
}

TEST_F(ToastCts, DontRateLimitToastsWhenInForeground) {
    GTEST_SKIP() << "not portable: needs setToastRateLimitingEnabled(true) "
            "over the shell permission identity — no such service in CDROID. "
            "android-36 signature: android/app/NotificationManager.java "
            "setToastRateLimitingEnabled(boolean)";
}

TEST_F(ToastCts, CustomToastPostedWhileInForegroundNotShownWhenAppGoesToBackground) {
    GTEST_SKIP() << "not portable: toasts are hidden when the app drops to "
            "background (activity importance + NotificationManagerService); "
            "no activity lifecycle in CDROID. android-36 signature: android/"
            "widget/Toast$TN.java handleHide() on background transition";
}

TEST_F(ToastCts, AppWithUnlimitedToastsPermissionCanPostUnlimitedToasts) {
    GTEST_SKIP() << "not portable: android.permission.UNLIMITED_TOASTS + "
            "POST_NOTIFICATIONS shell identities. android-36 signature: "
            "android/Manifest.java UNLIMITED_TOASTS permission";
}

}  // namespace
