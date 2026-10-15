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
//  - makeCustomToast: the port's Toast::show() only measures ViewGroup roots
//    (dynamic_cast<ViewGroup*>), so the custom view is a LinearLayout
//    wrapping the CTS TextView (the AOSP TN wraps any view in its own
//    window; the observable - a toast showing the given text - is kept).
//    The root carries MarginLayoutParams(WRAP_CONTENT), the port-side stand
//    -in for AOSP TN's WRAP_CONTENT window params.
//  - Toast.Callback addCallback/removeCallback and getWindowParams() are not
//    ported (see the skipped cases for the android-36 signatures).
//
// Expected reds (port divergences, kept verbatim):
//  - ConstructorNullContext / MakeTextFromStringNullContext /
//    MakeTextFromResourceNullContext: the port's Toast(nullptr) falls back to
//    App::getInstance() instead of throwing NPE.
//  - ShowFailure: show() with no view LOGE-returns instead of throwing.
//  - MakeTextFromString / MakeTextFromResource getView() == null legs: the
//    port's makeText eagerly inflates the transient_notification view.
//  - SetTextFromStringNonNullView: setText never throws IllegalStateException.
//  - SetTextFromInvalidResource: getString(-1) returns "" instead of throwing.
//  - AccessMargin: the port stores margins but show() ignores them, and the
//    child LayoutParams are not WindowManager::LayoutParams.
//  - AccessGravity yOffset leg: the port adds +y downward instead of the
//    AOSP BOTTOM-gravity "offset away from the edge" (upward).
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

class ToastCts : public testing::Test {
protected:
    Toast* mToast = nullptr;        // non-owning: the ToastWindow deletes it
    View* mToastView = nullptr;     // non-owning: owned by the toast window
    bool mLayoutDone = false;
    ViewTreeObserver::OnGlobalLayoutListener mLayoutListener;

    void SetUp() override {}

    void TearDown() override {
        waitForToastToExpire();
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
        // the file header). The MarginLayoutParams stand in for the AOSP TN
        // WRAP_CONTENT window params.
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

    // Text toast shown/hidden: the port's makeText view attaches like a
    // custom view (no system-rendered text toasts here), so both states are
    // observed through the toast window count (the Callback legs are skips).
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
    // Java: expected NullPointerException — the port falls back to App.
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
    // RuntimeException; the Java case even dereferences its (null) member.
    // The port's show() LOGE-returns — expected red.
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
    // The makeText view is the inflated transient_notification layout, not an
    // ImageView.
    EXPECT_EQ(nullptr, dynamic_cast<ImageView*>(mToast->getView()));
    View* inflated = mToastView;   // dropped by setView below — test owns it

    auto* imageView = new ImageView(&App::getInstance());
    // R.drawable.pass: a solid-color drawable stands in (no test pak asset).
    imageView->setImageDrawable(new ColorDrawable(0xFF00FF00));

    mToast->setView(imageView);
    mToast->show();
    EXPECT_EQ(imageView, mToast->getView());
    // Expected red: the port's show() only displays ViewGroup roots, so the
    // ImageView toast never attaches (AOSP TN wraps any view).
    assertCustomToastShownAndHidden(imageView);
    // Never shown: free the toast, its inflated view and the replacement.
    delete mToast;
    delete inflated;
    delete imageView;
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
    // The port's toast view keeps its own MarginLayoutParams; AOSP hands the
    // view WindowManager.LayoutParams once shown — expected red on the cast.
    EXPECT_EQ(nullptr, dynamic_cast<WindowManager::LayoutParams*>(view->getLayoutParams()));

    mToast->setMargin(1, 1);
    mToast->show();
    registerLayoutListener(view);
    assertCustomToastShown(view);

    EXPECT_EQ(1, mToast->getHorizontalMargin());
    EXPECT_EQ(1, mToast->getVerticalMargin());
    WindowManager::LayoutParams* params1 =
            dynamic_cast<WindowManager::LayoutParams*>(view->getLayoutParams());
    // AOSP reads params1.horizontalMargin / params1.verticalMargin — fields
    // not ported (android-36 WindowManager.LayoutParams.java); the cast
    // itself is the expected-red assertion here.
    EXPECT_NE(nullptr, params1);
    assertLayoutDone(view);

    int xy1[2];
    view->getLocationOnScreen(xy1);
    assertCustomToastShownAndHidden(view);

    // AOSP: horizontal2/vertical2 = 0.1f — the port's setMargin takes ints,
    // so the second leg uses 0.
    makeCustomToast();
    view = mToastView;
    mToast->setMargin(0, 0);
    mToast->show();
    registerLayoutListener(view);
    assertCustomToastShown(view);

    EXPECT_EQ(0, mToast->getHorizontalMargin());
    EXPECT_EQ(0, mToast->getVerticalMargin());
    WindowManager::LayoutParams* params2 =
            dynamic_cast<WindowManager::LayoutParams*>(view->getLayoutParams());
    EXPECT_NE(nullptr, params2);

    assertLayoutDone(view);
    int xy2[2];
    view->getLocationOnScreen(xy2);
    assertCustomToastShownAndHidden(view);

    // AOSP branches on watch/phone gravity; the phone (default) leg:
    // xy1[0] > xy2[0] and xy1[1] < xy2[1]. The port's show() ignores the
    // stored margins, so both positions coincide — expected red.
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
    // AOSP applies a BOTTOM-gravity y offset away from the edge (upward);
    // the port adds +y downward — this leg is an expected red.
    EXPECT_EQ(bottomXY[1] - yOffset, bottomOffsetXY[1]);
}

TEST_F(ToastCts, MakeTextFromString) {
    Toast* toast = Toast::makeText(&App::getInstance(), "android", Toast::LENGTH_SHORT);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_SHORT, toast->getDuration());
    // Expected red: the port's makeText eagerly inflates the view (AOSP
    // system-rendered text toasts have none until show()).
    View* inflated = toast->getView();
    EXPECT_EQ(nullptr, inflated);

    toast = Toast::makeText(&App::getInstance(), "cts", Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* middleInflated = toast->getView();
    EXPECT_EQ(nullptr, middleInflated);

    // AOSP passes a null CharSequence; the port's std::string null analog
    // is the empty string.
    toast = Toast::makeText(&App::getInstance(), "", Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* lastInflated = toast->getView();
    EXPECT_EQ(nullptr, lastInflated);
    // Never shown: the test owns (and frees) the toasts and their inflated
    // views (the port's Toast has no destructor cleanup of mNextView).
    delete toast;
    delete inflated;
    delete middleInflated;
    delete lastInflated;
}

TEST_F(ToastCts, MakeTextFromStringNullContext) {
    // Java: expected NullPointerException (the port falls back to App).
    EXPECT_ANY_THROW(Toast::makeText(nullptr, "test", Toast::LENGTH_LONG));
}

TEST_F(ToastCts, MakeTextFromResource) {
    // AOSP R.string.hello_world / hello_android mapped to gui_test strings.
    Toast* toast = Toast::makeText(&App::getInstance(),
            gui_test::R::string::hello, Toast::LENGTH_LONG);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_LONG, toast->getDuration());
    View* inflated = toast->getView();
    EXPECT_EQ(nullptr, inflated);   // expected red (eager inflate)

    toast = Toast::makeText(&App::getInstance(),
            gui_test::R::string::world, Toast::LENGTH_SHORT);
    EXPECT_NE(nullptr, toast);
    EXPECT_EQ(Toast::LENGTH_SHORT, toast->getDuration());
    View* lastInflated = toast->getView();
    EXPECT_EQ(nullptr, lastInflated);   // expected red
    delete toast;   // never shown
    delete lastInflated;
}

TEST_F(ToastCts, MakeTextFromResourceNullContext) {
    // Java: expected NullPointerException (the port falls back to App).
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
    delete toast->getView();
    delete toast;
}

TEST_F(ToastCts, SetTextFromInvalidResource) {
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);
    // AOSP expects Resources.NotFoundException (a RuntimeException); the
    // port's getString(-1) returns "" — expected red.
    EXPECT_ANY_THROW(toast->setText(-1));
    delete toast->getView();   // never shown: test owns the inflated view
    delete toast;
}

TEST_F(ToastCts, SetTextFromString) {
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);

    toast->setText("cts");
    // TODO: how to getText to assert?

    toast->setText("android");
    // TODO: how to getText to assert?
    delete toast->getView();   // never shown: test owns the inflated view
    delete toast;
}

TEST_F(ToastCts, SetTextFromStringNonNullView) {
    // Java: expected IllegalStateException when setText hits a toast whose
    // view was replaced; the port's setText only LOGEs — expected red.
    Toast* toast = Toast::makeText(&App::getInstance(), gui_test::R::string::hello,
            Toast::LENGTH_LONG);
    View* inflated = toast->getView();   // dropped by setView — test owns it
    TextView* replacement = new TextView(&App::getInstance());
    toast->setView(replacement);
    EXPECT_ANY_THROW(toast->setText(""));
    delete replacement;   // never shown: the test owns the views + toast
    delete inflated;
    delete toast;
}

TEST_F(ToastCts, RemovedCallbackIsNotCalled) {
    GTEST_SKIP() << "not portable: Toast.Callback is not ported. android-36 "
            "signatures: android/widget/Toast.java:461 addCallback(Callback), "
            ":471 removeCallback(Callback), :835 abstract static class Callback "
            "{ onToastShown(); onToastHidden(); }";
}

TEST_F(ToastCts, AddCallbackWhenNullThrows) {
    GTEST_SKIP() << "not portable: Toast.addCallback is not ported (android/"
            "widget/Toast.java:461 addCallback(@NonNull Callback))";
}

TEST_F(ToastCts, CallbackWhenTextToastIsCalled) {
    GTEST_SKIP() << "not portable: Toast.Callback is not ported (android/"
            "widget/Toast.java:835 class Callback; :461 addCallback)";
}

TEST_F(ToastCts, CallbackWhenCustomToastIsCalled) {
    GTEST_SKIP() << "not portable: Toast.Callback is not ported (android/"
            "widget/Toast.java:835 class Callback; :461 addCallback)";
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

TEST_F(ToastCts, GetWindowParamsWhenTextToastReturnsNull) {
    GTEST_SKIP() << "not portable: Toast.getWindowParams() is not ported. "
            "android-36 signature: android/widget/Toast.java:482 "
            "getWindowParams() returns @Nullable WindowManager.LayoutParams";
}

TEST_F(ToastCts, GetWindowParamsWhenCustomToastDoesNotReturnNull) {
    GTEST_SKIP() << "not portable: Toast.getWindowParams() is not ported "
            "(android/widget/Toast.java:482 getWindowParams())";
}

TEST_F(ToastCts, ShowWhenTextToastSendsAccessibilityEvent) {
    GTEST_SKIP() << "not portable: needs UiAutomation.executeAndWaitForEvent "
            "on AccessibilityEvent.TYPE_NOTIFICATION_STATE_CHANGED (the toast "
            "notification event is sent from the SystemUI/intruder layer). "
            "android-36 signature: android/widget/Toast.java:198 show() -> "
            "trySendAccessibilityEvent TYPE_NOTIFICATION_STATE_CHANGED";
}

TEST_F(ToastCts, ShowWhenCustomToastSendsAccessibilityEvent) {
    GTEST_SKIP() << "not portable: same UiAutomation accessibility-event "
            "surface as ShowWhenTextToastSendsAccessibilityEvent "
            "(TYPE_NOTIFICATION_STATE_CHANGED)";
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
