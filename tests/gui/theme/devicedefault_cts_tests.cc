// Port of AOSP CTS DeviceDefaultTest
// (cts/tests/tests/theme/src/android/theme/cts/DeviceDefaultTest.java, 21
// cases) onto the port's theme-resolution surface.
//
// What the AOSP case does: startActivity(themeId) launches DeviceDefaultActivity
// (whose onCreate does setTheme(themeId) + setContentView(R.layout.empty)), then
// asserts activity.getActionBar() null-ness. The action bar materializes only
// through PhoneWindow's theme-driven decor install, which the port's Window
// deliberately does not model (src/gui/widget/cdwindow.h: Window::getActionBar
// only surfaces setActionBar(Toolbar) adoptees; the header notes CDROID "does
// not model the full requestWindowFeature()/FEATURE_ACTION_BAR theme
// machinery"). The ground truth that machinery consumes is resolved from the
// themed context, so that is what this port asserts:
//
//  - the "activity" is a ContextThemeWrapper over the process Context (App)
//    with the case's theme applied — the same construction AOSP
//    ContextThemeWrapper.setTheme performs for an Activity, and the same
//    wrapper CDROID's themed Window constructor builds (cdwindow.cc);
//  - activity.getActionBar() != null is ported as the PhoneWindow predicate
//    over the themed attributes (see getActionBarInstalled below).
//
// Divergences from the AOSP source (kept verbatim otherwise):
//  - assertGetActionBar's FEATURE_WATCH leg
//    (getPackageManager().hasSystemFeature(PackageManager.FEATURE_WATCH) ->
//    assertNull + return) is not ported: the port has no PackageManager
//    surface at all (core/context.h has no getSystemService; CDROID targets
//    are embedded frames, never FEATURE_WATCH devices), so the branch's
//    precondition is unreachable and the non-watch leg is the live one.
//  - assertActionBarWhenLarge: AOSP relies on values-large/-xlarge theme
//    overlays re-basing Theme.*.DialogWhenLarge onto dialog parents. The
//    port's framework res ships no size-qualified values dirs (src/gui/res
//    has values/ plus language dirs only), and the harness Configuration
//    leaves screenLayout UNDEFINED (App boot assigns no screen-size class;
//    Configuration::isLayoutSizeAtLeast returns false for UNDEFINED), so the
//    not-large leg always runs here. On a configuration that does classify a
//    large screen, the two DialogWhenLarge cases become expected reds until
//    values-large DeviceDefault dialogs land in the framework res.
#include <gtest/gtest.h>
#include <memory>

#include <core/app.h>
#include <core/context.h>
#include <content/configuration.h>
#include <content/contextthemewrapper.h>
#include <widget/internal_R.h>

using namespace cdroid;

namespace {

// AOSP private helpers, declared here so the definitions below can keep the
// AOSP file order (assertActionBar -> assertNoActionBar -> assertGetActionBar
// -> assertActionBarWhenLarge -> isLargeScreen -> startActivity).
static void assertActionBar(int themeId);
static void assertNoActionBar(int themeId);
static void assertGetActionBar(int themeId, bool actionBar);
static void assertActionBarWhenLarge(int themeId);
static bool isLargeScreen(Context* context);
static std::unique_ptr<ContextThemeWrapper> startActivity(int themeId);

// Port of activity.getActionBar() null-ness: PhoneWindow.generateLayout
// (android-36, com/android/internal/policy/PhoneWindow.java:2573-2578)
//     if (a.getBoolean(R.styleable.Window_windowNoTitle, false)) {
//         requestFeature(FEATURE_NO_TITLE);
//     } else if (a.getBoolean(R.styleable.Window_windowActionBar, false)) {
//         // Don't allow an action bar if there is no title.
//         requestFeature(FEATURE_ACTION_BAR);
//     }
// and FEATURE_ACTION_BAR is what makes installDecor pick the action-bar
// screen layout (PhoneWindow.java:2851-2854), i.e. a non-null
// Activity.getActionBar(). The sentinel-terminated attr array stands in for
// the generated R.styleable.Window group — the same form Window's own theme
// dressing uses (cdwindow.cc loadThemeFloating et al.).
static bool getActionBarInstalled(Context& themedActivity) {
    static const uint32_t attrs[] = {
        cdroid::internal::R::attr::windowNoTitle,
        cdroid::internal::R::attr::windowActionBar,
        0
    };
    auto ta = themedActivity.getTheme().obtainStyledAttributes(attrs);
    if (!ta) return false;
    if (ta->getBoolean(0, false)) return false;   // FEATURE_NO_TITLE wins
    return ta->getBoolean(1, false);              // FEATURE_ACTION_BAR
}

// AOSP private void assertActionBar(int themeId) -> assertGetActionBar(true).
static void assertActionBar(int themeId) {
    assertGetActionBar(themeId, true);
}

// AOSP private void assertNoActionBar(int themeId) -> assertGetActionBar(false).
static void assertNoActionBar(int themeId) {
    assertGetActionBar(themeId, false);
}

// AOSP private void assertGetActionBar(int themeId, boolean actionBar). The
// FEATURE_WATCH early-return leg is not ported — see the header note.
static void assertGetActionBar(int themeId, bool actionBar) {
    std::unique_ptr<ContextThemeWrapper> activity = startActivity(themeId);
    if (actionBar) {
        // assertNotNull(activity.getActionBar())
        EXPECT_TRUE(getActionBarInstalled(*activity));
    } else {
        // assertNull(activity.getActionBar())
        EXPECT_FALSE(getActionBarInstalled(*activity));
    }
}

// AOSP private void assertActionBarWhenLarge(int themeId). Large screens get
// dialog-style windows (no action bar) on AOSP via size-qualified theme
// overlays — see the header note for the port's not-large always-path.
static void assertActionBarWhenLarge(int themeId) {
    std::unique_ptr<ContextThemeWrapper> activity = startActivity(themeId);
    if (isLargeScreen(activity.get())) {
        // Large screens will have dialogs which don't have action bars...
        assertNoActionBar(themeId);
    } else {
        assertActionBar(themeId);
    }
}

// AOSP private boolean isLargeScreen(Context context). The `size` local is
// computed and unused in AOSP too (kept verbatim).
static bool isLargeScreen(Context* context) {
    Configuration config = context->getResources().getConfiguration();
    int size = config.screenLayout & Configuration::SCREENLAYOUT_SIZE_MASK;
    (void)size;
    return config.isLayoutSizeAtLeast(Configuration::SCREENLAYOUT_SIZE_LARGE);
}

// AOSP private Activity startActivity(int themeId): sets the activity intent
// extra (EXTRA_THEME_ID) and launches DeviceDefaultActivity, whose onCreate
// applies setTheme(themeId) before setContentView(R.layout.empty). The
// activity stand-in is the themed context itself: ContextThemeWrapper over
// the process Context (App, the instrumentation target context) with the
// theme applied — AOSP Activity.setTheme == ContextThemeWrapper.setTheme
// (base theme + applyStyle), which is exactly this constructor.
static std::unique_ptr<ContextThemeWrapper> startActivity(int themeId) {
    return std::make_unique<ContextThemeWrapper>(&App::getInstance(), themeId);
}

} // namespace

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault) {
    assertActionBar(cdroid::internal::R::style::Theme_DeviceDefault);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Dialog) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Dialog);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_MinWidth) {
    // AOSP passes Theme_DeviceDefault_Dialog_MinWidth here (sic).
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Dialog_MinWidth);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Dialog_NoActionBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Dialog_NoActionBar);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Dialog_NoActionBar_MinWidth) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Dialog_NoActionBar_MinWidth);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_DialogWhenLarge) {
    assertActionBarWhenLarge(cdroid::internal::R::style::Theme_DeviceDefault_DialogWhenLarge);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_DialogWhenLarge_NoActionBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_DialogWhenLarge_NoActionBar);
}

// @Presubmit
TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_InputMethod) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_InputMethod);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light) {
    assertActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_DarkActionBar) {
    assertActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_DarkActionBar);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_Dialog) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_Dialog);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_Dialog_MinWidth) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_Dialog_MinWidth);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_Dialog_NoActionBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_Dialog_NoActionBar);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_Dialog_NoActionBar_MinWidth) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_Dialog_NoActionBar_MinWidth);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_DialogWhenLarge) {
    assertActionBarWhenLarge(cdroid::internal::R::style::Theme_DeviceDefault_Light_DialogWhenLarge);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_DialogWhenLarge_NoActionBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_DialogWhenLarge_NoActionBar);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_NoActionBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_NoActionBar);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Light_NoActionBar_Fullscreen) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Light_NoActionBar_Fullscreen);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Panel) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Panel);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Wallpaper) {
    assertActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Wallpaper);
}

TEST(DeviceDefaultCts, testGetActionBar_DeviceDefault_Wallpaper_NoTitleBar) {
    assertNoActionBar(cdroid::internal::R::style::Theme_DeviceDefault_Wallpaper_NoTitleBar);
}
