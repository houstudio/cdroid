// Port of com.wm.remusic.fragment.QuickControlsFragment — the bottom
// mini-player bar (bottom_nav.xml) the original embeds through BaseActivity.
// CDROID equivalent: a plain controller that inflates bottom_nav.xml into the
// hosting activity's bottom_container and wires itself to the playback
// service listener bus.
#ifndef __REMUSIC_QUICKCONTROLS_H__
#define __REMUSIC_QUICKCONTROLS_H__

#include <string>

#include <view/viewgroup.h>
#include <widget/cdwindow.h>

namespace remusic {

// TimingFragment, faithful port: the fixed sleep-timer presets as a bottom
// sheet appended to `host` (any activity). Shared by the playing screen's
// overflow (⋮) and the drawer's 定时关闭 entry.
void showTimingSheet(cdroid::ViewGroup& host);

class QuickControls {
public:
    static QuickControls& get();
    void attachTo(cdroid::Window& host);   // idempotent per host
    void detachFrom(cdroid::Window& host); // drop the back-pointer before the host dies

private:
    void updateInfo();
    cdroid::Window* mHost = nullptr;
};

} // namespace remusic
#endif
