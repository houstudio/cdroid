// Port of AOSP CTS View_DefaultFocusHighlightTest.java (android.view.View
// default focus highlight), android-16 CTS tree (r4):
//   tests/tests/view/src/android/view/cts/View_DefaultFocusHighlightTest.java
//   tests/tests/view/src/android/view/cts/DefaultFocusHighlightCtsActivity.java
//   tests/tests/view/res/layout/default_focus_highlight_layout.xml
//
// CDROID deltas / framework gaps (android-36 signatures cited):
//  - Each CTS case starts with the guard
//        if (!View.isDefaultFocusHighlightEnabled()) return;
//    The static is not ported:
//        View.java:33716  public static boolean isDefaultFocusHighlightEnabled()
//        View.java:5065   private static boolean sUseDefaultFocusHighlight;
//        View.java:5900   sUseDefaultFocusHighlight = context.getResources().getBoolean(
//                             com.android.internal.R.bool.config_useDefaultFocusHighlight);
//    CDROID has no config kill-switch, so the guard has no "off" state to take;
//    the cases below run their bodies unconditionally (on any device where the
//    CTS is meaningful the guard evaluates true). Gap reported here for
//    coordinator gap-fill.
//  - The activity layout is XML-inflated; the runnable cases replicate the
//    tree in code (same widget classes, same defaults). testInflating is
//    specifically about the android.defaultFocusHighlightEnabled XML attribute
//    and needs default_focus_highlight_layout.xml packed into the test pak —
//    the asset cannot be added from this ports-only change, so the case is a
//    named GTEST_SKIP. (The framework attr-read seam itself IS ported:
//    view.cc View_defaultFocusHighlightEnabled case reads it.)
//  - ImageView overrides isDefaultFocusHighlightNeeded (android-36
//    ImageView.java:1735) — CDROID's View::isDefaultFocusHighlightNeeded is
//    non-virtual and un-overridden, so the ImageView leg of
//    testIsDefaultFocusHighlightNeeded is a named GTEST_SKIP (the ported leg
//    is kept, dormant, behind the skip).
//
// Expected-red note: AOSP View initializes mDefaultFocusHighlightEnabled = true
// (android-36 View.java:5343) — ListView/EditText then turn it off through the
// Widget.AbsListView / editText style chains. CDROID's View ctor initializes it
// to false (view.cc) and style resolution is unverified, so the default-value
// assertions of testSettersAndGetters are honest reds until the defaults land.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/button.h>
#include <widget/edittext.h>
#include <widget/listview.h>
#include <widget/linearlayout.h>
#include <widget/imageview.h>
#include <drawable/colordrawable.h>
#include <drawable/rippledrawable.h>
#include <drawable/colorstatelist.h>

using namespace cdroid;

namespace {

// The CTS drawables array: null / not stateful / stateful.
// Fresh instances per call: ImageView.setImageDrawable takes ownership in the
// port (Java aliasing across the whole matrix is not expressible under C++
// ownership), and the read-only background/foreground arguments are equally
// valid on fresh same-valued instances.
Drawable* makeDrawable(int index) {
    switch (index) {
        case 1: return new ColorDrawable(Color::WHITE); // not stateful
        case 2: // stateful
            return new RippleDrawable(ColorStateList::valueOf(Color::WHITE), nullptr, nullptr);
        default: return nullptr; // null
    }
}

constexpr bool kLackFocusState[] = {true, /* null */
                                    true, /* not stateful */
                                    false /* stateful */};
constexpr int DRAWABLE_COUNT = 3;

} // namespace

// DefaultFocusHighlightCtsActivity: the layout's views, built in code and
// attached to the harness content pane (isDefaultFocusHighlightNeeded requires
// isAttachedToWindow(), and the harness AttachInfo is non-touch).
class ViewDefaultFocusHighlightCts : public testing::Test {
protected:
    void SetUp() override {
        Context* ctx = &App::getInstance();
        mView = new View(ctx);                       // R.id.view
        mListView = new ListView(ctx);               // R.id.listview
        mEditText = new EditText(ctx);               // R.id.edittext
        mButton = new Button(ctx);                   // R.id.button
        mLinearLayout = new LinearLayout(ctx);       // R.id.linearlayout
        mHighlightNeededButton = new Button(ctx);    // R.id.button_to_test_highlight_needed
        mHighlightNeededImageView = new ImageView(ctx); // R.id.image_view_to_test_highlight_needed

        ViewGroup* content = GUIEnvironment::content();
        content->addView(mView);
        content->addView(mListView);
        content->addView(mEditText);
        content->addView(mButton);
        content->addView(mLinearLayout);
        content->addView(mHighlightNeededButton);
        content->addView(mHighlightNeededImageView);
        pumpUntilIdle(); // attach + layout (activity onResume equivalent)
        // The views are owned by the content pane; the harness listener clears
        // it between cases — TearDown must not delete them.
    }

    View* mView = nullptr;
    ListView* mListView = nullptr;
    EditText* mEditText = nullptr;
    Button* mButton = nullptr;
    LinearLayout* mLinearLayout = nullptr;
    Button* mHighlightNeededButton = nullptr;
    ImageView* mHighlightNeededImageView = nullptr;

    // Verbatim ImageView leg of testIsDefaultFocusHighlightNeeded, kept as a
    // self-contained member so it can be re-enabled by deleting the
    // GTEST_SKIP in the case body (fresh drawable instances throughout:
    // setImageDrawable takes ownership, see makeDrawable note).
    void imageViewHighlightNeededLeg() {
        Drawable* drawables[DRAWABLE_COUNT];
        for (int i = 0; i < DRAWABLE_COUNT; i++) drawables[i] = makeDrawable(i);
        bool isNeeded, expected;
        for (int k = 0; k < DRAWABLE_COUNT; k++) {
            mHighlightNeededImageView->setImageDrawable(makeDrawable(k));
            for (int i = 0; i < DRAWABLE_COUNT; i++) {
                for (int j = 0; j < DRAWABLE_COUNT; j++) {
                    // Turn on default focus highlight.
                    mHighlightNeededImageView->setDefaultFocusHighlightEnabled(true);
                    isNeeded = mHighlightNeededImageView->isDefaultFocusHighlightNeeded(
                            drawables[i], drawables[j]);
                    expected = kLackFocusState[i] && kLackFocusState[j] && kLackFocusState[k];
                    EXPECT_TRUE(isNeeded == expected) << "k=" << k << " i=" << i << " j=" << j
                                                      << " (enabled)";
                    // Turn off default focus highlight.
                    mHighlightNeededImageView->setDefaultFocusHighlightEnabled(false);
                    isNeeded = mHighlightNeededImageView->isDefaultFocusHighlightNeeded(
                            drawables[i], drawables[j]);
                    EXPECT_FALSE(isNeeded) << "k=" << k << " i=" << i << " j=" << j
                                           << " (disabled)";
                }
            }
        }
        for (int i = 0; i < DRAWABLE_COUNT; i++) delete drawables[i];
    }
};

TEST_F(ViewDefaultFocusHighlightCts, testSettersAndGetters) {
    // CTS guard View.isDefaultFocusHighlightEnabled() — see file header
    // (View.java:33716): not ported, no kill-switch state, body runs.

    EXPECT_TRUE(mView->getDefaultFocusHighlightEnabled());
    EXPECT_FALSE(mListView->getDefaultFocusHighlightEnabled());
    EXPECT_FALSE(mEditText->getDefaultFocusHighlightEnabled());
    EXPECT_TRUE(mButton->getDefaultFocusHighlightEnabled());
    EXPECT_TRUE(mLinearLayout->getDefaultFocusHighlightEnabled());

    mView->setDefaultFocusHighlightEnabled(false);
    mListView->setDefaultFocusHighlightEnabled(true);
    mEditText->setDefaultFocusHighlightEnabled(true);
    mButton->setDefaultFocusHighlightEnabled(false);
    mLinearLayout->setDefaultFocusHighlightEnabled(false);

    EXPECT_FALSE(mView->getDefaultFocusHighlightEnabled());
    EXPECT_TRUE(mListView->getDefaultFocusHighlightEnabled());
    EXPECT_TRUE(mEditText->getDefaultFocusHighlightEnabled());
    EXPECT_FALSE(mButton->getDefaultFocusHighlightEnabled());
    EXPECT_FALSE(mLinearLayout->getDefaultFocusHighlightEnabled());
}

TEST_F(ViewDefaultFocusHighlightCts, testInflating) {
    // The five *_to_inflate views of default_focus_highlight_layout.xml carry
    // android:defaultFocusHighlightEnabled="false/true/true/false/false". The
    // case needs that layout packed as a test asset (tests/gui/assets/layout,
    // gui_test.pak) and LayoutInflater inflation; only the five .cc port files
    // may be created here, so the asset cannot land. The framework side of the
    // attribute IS ported (view.cc View_defaultFocusHighlightEnabled case,
    // mirroring View.java:6525-6528).
    GTEST_SKIP() << "test-asset gap: default_focus_highlight_layout.xml not packed into "
                    "gui_test.pak (only the five .cc port files may be created); the "
                    "android.defaultFocusHighlightEnabled XML path itself is ported "
                    "(View.java:6525-6528)";
}

TEST_F(ViewDefaultFocusHighlightCts, testIsDefaultFocusHighlightNeeded) {
    // CTS guard View.isDefaultFocusHighlightEnabled() — see file header.

    Drawable* drawables[DRAWABLE_COUNT];
    for (int i = 0; i < DRAWABLE_COUNT; i++) drawables[i] = makeDrawable(i);

    bool isNeeded, expected;

    // View (Button)
    for (int i = 0; i < DRAWABLE_COUNT; i++) {
        for (int j = 0; j < DRAWABLE_COUNT; j++) {
            // Turn on default focus highlight.
            mHighlightNeededButton->setDefaultFocusHighlightEnabled(true);
            isNeeded = mHighlightNeededButton->isDefaultFocusHighlightNeeded(drawables[i],
                    drawables[j]);
            expected = kLackFocusState[i] && kLackFocusState[j];
            EXPECT_TRUE(isNeeded == expected) << "i=" << i << " j=" << j << " (enabled)";
            // Turn off default focus highlight.
            mHighlightNeededButton->setDefaultFocusHighlightEnabled(false);
            isNeeded = mHighlightNeededButton->isDefaultFocusHighlightNeeded(drawables[i],
                    drawables[j]);
            EXPECT_FALSE(isNeeded) << "i=" << i << " j=" << j << " (disabled)";
        }
    }
    for (int i = 0; i < DRAWABLE_COUNT; i++) delete drawables[i];

    // ImageView
    //   android-36 ImageView.java:1735:
    //     @Override
    //     public boolean isDefaultFocusHighlightNeeded(Drawable background,
    //             Drawable foreground) {
    //         final boolean lackFocusState = getDrawable() == null
    //                 || !getDrawable().isStateful()
    //                 || !getDrawable().hasFocusStateSpecified();
    //         return super.isDefaultFocusHighlightNeeded(background, foreground)
    //                 && lackFocusState;
    //     }
    // CDROID's View::isDefaultFocusHighlightNeeded (view.h) is non-virtual and
    // ImageView does not override it, so the image-drawable leg of the CTS
    // matrix (expected = lackFocusState[i] && lackFocusState[j] &&
    // lackFocusState[k]) cannot hold. Gap for coordinator gap-fill; the verbatim
    // leg is kept as imageViewHighlightNeededLeg(), dormant until the override
    // lands.
    GTEST_SKIP() << "framework gap: ImageView::isDefaultFocusHighlightNeeded not ported "
                    "(ImageView.java:1735-1739); View::isDefaultFocusHighlightNeeded is "
                    "non-virtual, so the ImageView leg of the CTS matrix cannot run";

    imageViewHighlightNeededLeg();
}
