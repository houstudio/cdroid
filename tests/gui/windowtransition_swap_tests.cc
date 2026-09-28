/*********************************************************************************
 * Regression pin (2026-09-28): the enter animator's end listener captured the
 * raw ActivityTransition* and dereferenced t->fadesAlong() at animation end.
 * Swapping the transition mid-flight (setEnterTransition / setExitTransition /
 * applyWindowAnimationStyle all delete the old one without canceling the
 * in-flight animator) freed t underneath the listener -> use-after-free.
 * This canary runs the exact sequence; the verdict is the valgrind report
 * (Invalid read before the by-value capture fix, clean after), not an
 * assertion.
 *********************************************************************************/
#include <guienvironment.h>
#include <widget/cdwindow.h>
#include <widget/framelayout.h>
#include <view/gravity.h>

using namespace cdroid;

TEST(WindowTransition, SwapEnterTransitionMidAnimation) {
    App& app = App::getInstance();
    Window* w = new Window(0, 0, -1, -1);
    w->setEnterTransition(ActivityTransition::slide(Gravity::RIGHT));
    FrameLayout* root = new FrameLayout(&app);
    root->setBackgroundColor(0xFF37474F);
    w->addView(root, new ViewGroup::LayoutParams(-1, -1));

    pumpFor(120);                     /* themed enter slide (450ms) mid-flight */
    w->setEnterTransition(nullptr);   /* frees the transition the listener holds */
    pumpFor(600);                     /* animation ends -> end listener derefs  */

    WindowManager::getInstance().removeWindow(w);  /* stray-window sweep idiom */
}
