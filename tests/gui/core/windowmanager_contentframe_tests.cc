/* WindowManager content-frame seam — rotation-focused CTS-style tests
 * (user directive: getContentFrame must be rotation-proof, tested hard).
 *
 * The frame is a LIVE provider re-derived at every getContentFrame call;
 * Display::getSize swaps its answer under ROTATION_90/270 at read time, so
 * the derived frame must follow the display config without any
 * re-registration. A frozen-Rect implementation fails every Rotate* case
 * here (the frame keeps the pre-rotation shape after setDisplayRotation).
 *
 * Mode note: -ci registers nothing (getContentFrame = full display,
 * bit-identical to the pre-seam behavior); visual mode has the harness's
 * pane-exclusion provider installed by buildStage. Cases that override the
 * provider restore the harness state via GUIEnvironment::registerContentFrame()
 * (no-op without a pane), so both modes run the full set.
 */
#include <guienvironment.h>
#include <gtest/gtest.h>
#include <core/windowmanager.h>
#include <core/display.h>
#include <widget/cdwindow.h>
#include <widget/textview.h>
#include <app/dialog.h>
#include <app/alertdialog.h>

using namespace cdroid;

namespace {
/* Rotation RAII guard: setDisplayRotation is process-global state — a test
 * that leaves 90 behind poisons every later case's display reads (the
 * 1128 order-pollution discipline). */
class RotationGuard{
    int mPrev;
public:
    explicit RotationGuard(int newRot){
        mPrev = WindowManager::getInstance().getDisplayRotation(0);
        /* Park the results pane while the world is half-rotated (WM state
         * only; the framebuffer is not, so a redrawn pane canvas carries the
         * rotation matrix into an unrotated footprint — the transient
         * garbage strip). compose skips INVISIBLE windows; every assertion
         * below reads pane->mWindowFrame or the frame provider, neither of
         * which visibility touches. */
        if(Window* pane = GUIEnvironment::paneWindow())
            pane->setVisibility(View::INVISIBLE);
        WindowManager::getInstance().setDisplayRotation(0, newRot);
    }
    ~RotationGuard(){
        WindowManager::getInstance().setDisplayRotation(0, mPrev < 0 ? 0 : mPrev);
        if(Window* pane = GUIEnvironment::paneWindow())
            pane->setVisibility(View::VISIBLE);
    }
};

Rect displayRect(){
    Point p;
    WindowManager::getInstance().getDefaultDisplay().getSize(p);
    return Rect::Make(0, 0, p.x, p.y);
}
} // namespace

/* Display::getSize is the rotation-aware read the provider rides on: swap
 * under 90/270, identity under 0/180. If this contract breaks, every frame
 * derivation below breaks with it. */
TEST(WMContentFrame, DisplaySizeSwapsUnderRotation){
    const Rect r0 = displayRect();
    ASSERT_GT(r0.width, 0);
    ASSERT_GT(r0.height, 0);
    {
        RotationGuard rot90(Display::ROTATION_90);
        const Rect r90 = displayRect();
        EXPECT_EQ(r90.width, r0.height);
        EXPECT_EQ(r90.height, r0.width);
    }
    {
        RotationGuard rot180(Display::ROTATION_180);
        const Rect r180 = displayRect();
        EXPECT_EQ(r180.width, r0.width);
        EXPECT_EQ(r180.height, r0.height);
    }
    // guard restored: identity with the pre-test read
    EXPECT_EQ(displayRect(), r0);
}

/* UNREGISTERED frame (the -ci / every-app shape): full display, resolved
 * LIVE — after a rotation the answer must be the ROTATED display, never a
 * stale pre-rotation rect. In visual mode the harness provider is saved and
 * restored around the cleared state. */
TEST(WMContentFrame, UnsetFrameIsFullDisplayAcrossRotation){
    WindowManager& wm = WindowManager::getInstance();
    if(GUIEnvironment::isResultsUIMode()){
        // visual mode: prove the LIVE property on the harness provider —
        // its exclusion (cf.left == pane width) must survive rotation.
        Window* pane = GUIEnvironment::paneWindow();
        ASSERT_NE(pane, nullptr);
        const Rect cf0 = wm.getContentFrame();
        EXPECT_EQ(cf0.left, pane->mWindowFrame.right());   // left strip excluded
        {
            RotationGuard rot90(Display::ROTATION_90);
            const Rect cf90 = wm.getContentFrame();
            EXPECT_EQ(cf90.left, pane->mWindowFrame.right());
            EXPECT_EQ(cf90.width, displayRect().width - cf90.left); // follows NEW display
        }
        EXPECT_EQ(wm.getContentFrame(), cf0);              // restored, unchanged
    }else{
        // -ci: nothing registered — the seam must answer the full display.
        EXPECT_EQ(wm.getContentFrame(), displayRect());
        {
            RotationGuard rot90(Display::ROTATION_90);
            EXPECT_EQ(wm.getContentFrame(), displayRect()); // swapped, still live
        }
        EXPECT_EQ(wm.getContentFrame(), displayRect());
    }
}

/* A REGISTERED provider is re-derived at every read: capture the display
 * size INSIDE the provider (the harness's real shape) and assert the frame
 * tracks the rotation without re-registration — the frozen-Rect killer. */
TEST(WMContentFrame, ProviderReDerivesAcrossRotation){
    WindowManager& wm = WindowManager::getInstance();
    // provider: display minus a fixed 100px top bar (a decor stand-in)
    wm.setContentFrame([](){
        const Rect d = displayRect();
        return Rect::Make(d.left, d.top + 100, d.width, d.height - 100);
    });
    const Rect cf0 = wm.getContentFrame();
    EXPECT_EQ(cf0.top,  displayRect().top + 100);
    EXPECT_EQ(cf0.width, displayRect().width);
    {
        RotationGuard rot90(Display::ROTATION_90);
        const Rect cf90 = wm.getContentFrame();
        const Rect d90 = displayRect();
        EXPECT_EQ(cf90.top, d90.top + 100);          // re-derived: NOT cf0's shape
        EXPECT_EQ(cf90.width, d90.width);
        EXPECT_NE(cf90.width, cf0.width);           // swapped display followed
    }
    EXPECT_EQ(wm.getContentFrame(), cf0);            // back to identity
    // restore the harness state (pane provider in visual mode; none in -ci)
    if(GUIEnvironment::isResultsUIMode())
        GUIEnvironment::registerContentFrame();
    else
        wm.setContentFrame(nullptr);
}

/* relayoutWindow (the placement consumer) must stay INSIDE the frame under
 * every rotation — AOSP: a window never places outside its containing frame.
 * Runs in both modes: -ci = full display, visual = the harness frame. */
TEST(WMContentFrame, RelayoutStaysInsideFrameAcrossRotation){
    WindowManager& wm = WindowManager::getInstance();
    class ProbeWindow: public Window{
    public:
        ProbeWindow():Window(0,0,64,48,TYPE_APPLICATION){}
    };
    for(int rot = 0; rot < 4; rot++){
        RotationGuard guard(rot * 90);
        const Rect cf = wm.getContentFrame();
        ProbeWindow* probe = new ProbeWindow();
        probe->getAttributes().width = -1;      // MATCH_PARENT: container-sized
        probe->getAttributes().height = 48;
        probe->getAttributes().gravity = Gravity::NO_GRAVITY;
        wm.relayoutWindow(probe);
        const Rect f = probe->mWindowFrame;
        // fully inside the container (AOSP Gravity::applyDisplay contract)
        EXPECT_GE(f.left, cf.left);
        EXPECT_GE(f.top, cf.top);
        EXPECT_LE(f.right(), cf.right());
        EXPECT_LE(f.bottom(), cf.bottom());
        if(rot == 0) EXPECT_EQ(f.width, cf.width); // MATCH_PARENT at rot 0
        probe->close();
        pumpFor(20);
    }
}

/* Dialog::show is the wrap-content consumer: its measure base and placed
 * frame must both stay inside the frame under rotation (the r2 GAP-1 family:
 * measure/display mismatch). Visual-mode only sees the harness frame; both
 * modes assert containment. */
TEST(WMContentFrame, DialogPlacesInsideFrameAcrossRotation){
    WindowManager& wm = WindowManager::getInstance();
    {
        RotationGuard rot90(Display::ROTATION_90);
        const Rect cf = wm.getContentFrame();
        /* The canonical CDROID dialog shape (AlertDialog::Builder inflates
         * the real decor panel). NB a bare Dialog with no/proper-less content
         * is a PRE-EXISTING show() crash under rotation (measured 0x25 →
         * layout), first exposed by this suite — recorded as backlog, not
         * fixed in the content-frame campaign. */
        Dialog* dlg = AlertDialog::Builder(&App::getInstance())
                .setTitle("rot").setMessage("content-frame probe").show();
        pumpFor(50);
        pumpFor(50);
        Rect b;
        dlg->getWindow()->getBoundsOnScreen(b);
        EXPECT_GE(b.left, cf.left);
        EXPECT_GE(b.top, cf.top);
        EXPECT_LE(b.right(), cf.right());
        EXPECT_LE(b.bottom(), cf.bottom());
        delete dlg;
        pumpFor(20);
    }
}

/* The visible-display-frame intersect (the popup clamp seam) must follow the
 * frame across rotation — popup clamping against a stale rect would let
 * dropdowns reach under the pane after a rotation. */
TEST(WMContentFrame, VisibleDisplayFrameFollowsAcrossRotation){
    WindowManager& wm = WindowManager::getInstance();
    TextView* anchor = new TextView(&App::getInstance());
    /* FrameLayout-typed params (content is a FrameLayout): a foreign
     * ViewGroup::LayoutParams gets CLONED by addView and the original
     * dropped — the vg-definite 24B leak this suite first exposed. */
    GUIEnvironment::content()->addView(anchor, new FrameLayout::LayoutParams(50, 30));
    pumpFor(50);
    for(int rot = 0; rot < 4; rot++){
        RotationGuard guard(rot * 90);
        const Rect cf = wm.getContentFrame();
        Rect vdf;
        anchor->getWindowVisibleDisplayFrame(vdf);
        // the intersect can only SHRINK the display rect toward the frame
        EXPECT_GE(vdf.left, cf.left);
        EXPECT_GE(vdf.top, cf.top);
        EXPECT_LE(vdf.right(), cf.right());
        EXPECT_LE(vdf.bottom(), cf.bottom());
    }
    GUIEnvironment::content()->removeView(anchor);
    delete anchor;
}
