/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/

#include <core/app.h>
#include <core/looper.h>
#include <porting/cdlog.h>
#include <porting/cdgraph.h>
#include <core/graphdevice.h>
#include <core/windowmanager.h>
#include <widget/cdwindow.h>
#include <view/gravity.h>
#include <mutex>

namespace cdroid {

bool WindowManager::sTearingDown = false;
// Initialize the instance of the singleton to nullptr

/* GLOBAL rect -> the window's LOCAL pending region (clipped, translated). */
void WindowManager::damageWindow(Window*w,const Rect&grc){
    /* Surface-space delivery: a window mid-translation (swipe drag, a SLIDE
     * snap) composites at frame+translation and its visible/pending regions
     * live in that space — clip/offset by the TRANSLATED extent or the
     * repair lands (dx,dy) off its target. Pure delivery: the re-composite
     * propagation to translucent windows ABOVE lives at the compose
     * consumption point (GraphDevice::propagateToTranslucentAbove), which
     * sees every producer. */
    Rect rc = grc;
    /* M6: use the scaled+translated extent (not just translation), then
     * inverse-map to buffer space (scale division) so the damage rect
     * lands in the same space as mPendingRgn. */
    const Rect eff = w->scaledFrameRect();   /* scale + translation */
    rc.intersect(eff);
    if (rc.width <= 0 || rc.height <= 0) return;
    /* Map from screen-space to buffer-space through the inverse scale */
    const float sx = eff.width  > 0 ? (float)w->mWindowFrame.width  / eff.width  : 1.f;
    const float sy = eff.height > 0 ? (float)w->mWindowFrame.height / eff.height : 1.f;
    const int bx = (int)((rc.left  - eff.left) * sx);
    const int by = (int)((rc.top   - eff.top ) * sy);
    const int bw = (int)(rc.width  * sx + 0.5f);
    const int bh = (int)(rc.height * sy + 0.5f);
    rc = Rect::Make(bx, by, bw, bh);
    if (!rc.empty()) w->mPendingRgn->do_union((const Cairo::RectangleInt&)rc);
}

/* onPause + first-stop: the idempotent AOSP pair; stop=false leaves the
 * stop half gated off (addWindow's deferred occlusion verdict). */
void WindowManager::pauseAndStop(Window*w,bool stop){
    w->mResumed = false;   // AOSP performPause clears mResumed
    w->onPause();
    if (stop && !w->mStoppedByWm) {
        w->mStoppedByWm = true;
        w->onStop();
    }
}

/* Clone ev into a synthetic action and dispatch it to w in its LOCAL
 * coords (the shared ACTION_OUTSIDE / hover-synthesis pattern). */
static void dispatchSyntheticMotion(MotionEvent&ev,int action,Window*w){
    MotionEvent*copy = MotionEvent::obtain(ev);
    copy->setAction(action);
    copy->offsetLocation(-w->mWindowFrame.left,-w->mWindowFrame.top);
    w->dispatchPointerEvent(*copy);
    copy->recycle();
}

WindowManager::WindowManager(){
    mActiveWindow = nullptr;
    mDisplayRotation =0;
    mHoveredWindow = nullptr;
    LOGD("WindowManager %p",this);
}

WindowManager&WindowManager::getInstance(){
    static WindowManager* mInstance = nullptr;
    static std::once_flag flag;
    std::call_once(flag, []() {
        mInstance = new WindowManager();
    });
    return *mInstance;
};

WindowManager::~WindowManager() {
    App::getInstance().exit(0);
    // Sweep the remaining windows by dispatching detach through each tree —
    // and that cascade tears down fragments -> dialogs -> Window::close/
    // finishClose -> WindowManager::removeWindow for the OTHER windows. Those
    // nested removals must actually work: a dialog dismissed during an earlier
    // window's cascade has to be unlisted + DETACHED before its AlertDialog
    // frees the list adapter the dialog ListView still points at (emptying
    // mWindows first made removeWindow silently no-op and left the tree
    // attached — AbsListView::onDetachedFromWindow then hit the freed adapter).
    // So: keep mWindows live, iterate a COPY (nested erases can't invalidate
    // us), and set mTearingDown to suppress removeWindow's restart-next-window
    // block — onStart()/onResume()-ing a half-destroyed activity whose
    // FragmentManager is already gone crashed FragmentStateManager::
    // computeExpectedState on a dead Fragment.
    mTearingDown = true;
    sTearingDown = true;   // process-lifetime latch (see the header note)
    // Run the still-queued due posts before sweeping. close()'s deferred
    // deletes (self/AttachInfo/Handler) ride the main-looper queue, and an
    // exit(0) that outruns them strands all three — the looper is torn down
    // with the message still queued (72B Handler + the closed window's 408B
    // AttachInfo were definite-lost whenever exit followed a close() closely).
    // Draining first lets those lambdas do their own deleting in their own
    // order (delete self before info); the sweep below then only owns windows
    // that were never closed. Cascades during the drain hit the mTearingDown
    // guards set above.
    Looper::getMainLooper()->drainMessageQueue();
    /* Cascade safety: the loop body can run a window's FULL teardown —
     * fragment cascades reach dialog dismiss -> Window::finishClose, which
     * now runs its delete tail INLINE when the (quitting) looper refuses
     * the post. That deletes entries this copy still holds. Pair each
     * window with its alive flag (flipped at the top of ~View) and skip
     * expired entries BEFORE any dereference — the old raw-pointer copy
     * read mPendingTeardownPost / mAttachInfo off shells a cascade had
     * already freed (a benign-looking UAF read one flag-state away from a
     * double delete). */
    std::vector<std::pair<Window*, std::weak_ptr<bool>>> windows;
    windows.reserve(mWindows.size());
    for (Window* w : mWindows) windows.emplace_back(w, w->getAliveFlag());
    for (auto& sweepEntry : windows) {
        if (sweepEntry.second.expired()) continue;   // cascade deleted it
        Window* w = sweepEntry.first;
        /* mDetachedInfo: a shared-element flight that never landed detached
         * the tree early and handed the AttachInfo over — the sweep is the
         * last owner, take whichever stash is live (retired windows are no
         * longer listed, but this same window may be swept mid-flight). */
        View::AttachInfo*info = w->mAttachInfo ? w->mAttachInfo : w->mDetachedInfo;
        const bool listed = std::find(mWindows.begin(),mWindows.end(),w) != mWindows.end();
        if (!listed && w->mPendingTeardownPost) {
            // A cascade during this sweep closed it: the posted tail owns
            // (delete info + delete self) and — during teardown — the drain
            // after this sweep RUNS it; deleting the shell here too would
            // double-free. (The flag is cleared at the closure's entry.)
            continue;
        }
        if (listed) {
            // Full proper teardown: focus bookkeeping (suppressed parts aside),
            // erase, dispatchDetachedFromWindow. Windows already removed by a
            // cascade were detached there — re-dispatching would re-run
            // onDetachedFromWindow on a tree whose adapter is gone.
            removeWindow(w);
        }
        // close()'s posted deletes were dropped by the quitting looper — free
        // the shell here. info was stashed before the detach (which nulls
        // w->mAttachInfo); for cascade-removed windows it is already null and
        // the stash died with the dropped post (accepted quit-path leak).
        delete info;
        delete w;
    }
    mWindows.clear();
    // The sweep above ends scene-root transitions (ViewGroup::
    // dispatchDetachedFromWindow -> endTransitions -> forceToEnd), and each
    // ended throwaway clone DEFERS its delete-this to a zero-delay post
    // (Transition::end: a synchronous delete-this is unsafe while end()
    // frames unwind). Without a second drain those posts rot in the quitting
    // queue: the 72B Handler, its message closure, and the whole clone with
    // every captured TransitionValues were definite-lost at every exit that
    // tore a window down mid-transition.
    Looper::getMainLooper()->drainMessageQueue();
    // Ghost layers (removed windows' exit snapshots) have no owner window left
    // to sweep them — free them here, with the looper already quitting.
    GraphDevice::getInstance().clearGhosts();
    /* Third drain: teardown tails posted DURING the sweep and ghost cleanup
     * (a DialogFragment's ~FM-sweep dismiss, an SEC hop, a late close) must
     * not rot — during quit every post before the LAST drain runs, every post
     * after it is silently dropped (vg VM arm: the TimePicker dialog's 72B
     * teardown Handler + 11.1KB window tree). Run them HERE, while this
     * manager and the GUI singletons are still alive. */
    Looper::getMainLooper()->drainMessageQueue();
    LOGD("%p Destroied",this);
}

void WindowManager::setDisplayRotation(int display,int rot){
    mDisplayRotation = rot;
    if((display>=0) && (display<mDisplays.size()))
        mDisplays[display].mDisplayInfo.rotation=rot;
    LOGD("display %d rotation = %d",display,rot);
}

int WindowManager::getDisplayRotation(int display)const{
    if((display>=0) && (display<mDisplays.size()))
        return mDisplays[display].mDisplayInfo.rotation;
    return -1;
}

Display& WindowManager::getDefaultDisplay(){
    if(mDisplays.size()==0){
	    size_t dc = GFXGetDisplayCount();
	    for(size_t i = 0;i < dc ;i++){
	        DisplayInfo info;
	        info.rotation = mDisplayRotation;
	        GFXGetDisplaySize(i,(uint32_t*)&info.logicalWidth,(uint32_t*)&info.logicalHeight);
	        Display d(i,info);
	        mDisplays.push_back(d);
        }
    }
    return mDisplays.at(Display::DEFAULT_DISPLAY);
}

void WindowManager::setContentFrame(std::function<Rect()> source){
    mContentFrameSource = std::move(source);
    LOGI("setContentFrame(%s)", mContentFrameSource ? "live provider" : "cleared");
}

Rect WindowManager::getContentFrame(){
    /* The registered source is re-derived on EVERY call (AOSP asks the policy
     * per recompute — rotation swaps Display::getSize at read time, so a
     * frozen Rect would go stale the moment the display config changes).
     * No source = the full display, resolved live — the historical
     * behavior, bit-identical. */
    if (mContentFrameSource) return mContentFrameSource();
    Point ds;
    getDefaultDisplay().getSize(ds);
    return Rect::Make(0, 0, ds.x, ds.y);
}

void WindowManager::resortLayers(){
    std::sort(mWindows.begin(),mWindows.end(),[](Window*w1,Window*w2){
        return (w2->mLayer - w1->mLayer)>0;
    });
    for(int idx = 0 ;idx < mWindows.size();idx++){
        Window*w = mWindows.at(idx);
        w->mLayer = (w->window_type<<16)|(idx+1);
    }
}

/* Window-focus authority is the WINDOW ATTRIBUTE flag (AOSP WMS): a window
 * carrying FLAG_NOT_FOCUSABLE never takes or transfers window focus —
 * satellites (toasts, non-modal popups) set it via setFlags. The View-side
 * FOCUSABLE bit is NOT the same source (Window::initWindow sets it
 * unconditionally; setFlags never syncs it back), and system-layer windows
 * (the IME) never hold the application focus either. A WM member (not a
 * free function) for the Window friend access. */
bool WindowManager::focusableAppWindow(const Window* w) {
    /* AOSP WMS window focusability reads WindowManager.LayoutParams ONLY
     * (FLAG_NOT_FOCUSABLE + window type) — never the DecorView's VIEW-side
     * focusable bit (DecorView is a plain FrameLayout and is never
     * view-focusable). The old extra hasFlag(View::FOCUSABLE) gate forced
     * every Window to keep itself view-focusable just to qualify for the
     * WMS role, and that view-focusable root then hijacked every
     * rootViewRequestFocus()/restoreDefaultFocus() fallback (root
     * findFocus() returning the window instead of null). Satellites are
     * still excluded the AOSP way: toasts and non-focusable popups carry
     * FLAG_NOT_FOCUSABLE, and system-layer windows (the IME) fail the type
     * gate. */
    return !(w->getAttributes().flags & LayoutParams::FLAG_NOT_FOCUSABLE)
        && w->window_type < Window::TYPE_SYSTEM_WINDOW;
}

void WindowManager::addWindow(Window*win){
    mWindows.push_back(win);
    win->mLayer = (win->window_type<<16)|0x7FFF;
    resortLayers();
    if(mActiveWindow){
        Window*deactWin = mActiveWindow;
        /* AOSP stop rule: an activity is STOPPED only when no longer visible
         * (occluded — ActivityStack stops an activity whose window is covered;
         * a dialog/popup band over a fullscreen host keeps the host visible).
         * Satellite windows (dialogs, spinner dropdowns, toasts) do not cover
         * the host, so the host keeps running — CRITICAL because the host's
         * FragmentManager also owns DialogFragments: stopping the host on a
         * mere dialog-show fired DialogFragment.onStop -> Dialog::hide() five
         * milliseconds after show (the dialog vanished before the user could
         * pick), and PreferenceFragment.onStop had already cleared the
         * tree-click listeners. Focus still moves to the new window, so the
         * deactivating window always takes onPause; onStop only when covered.
         *
         * The verdict is DEFERRED to post-run time: AOSP judges visibility
         * from laid-out, surfaced frames (WMS visibility processing), never
         * pre-layout placeholders — and addWindow runs inside the Window
         * ctor, where satellite frames are still seeds (Dialog: a hardcoded
         * 640x320; wrap-content popups: the ctor resolves negative dims to
         * the full display). Judging at ctor time wrongly stopped hosts on
         * small panels (<=640x320) and for wrap-content popups on any
         * display. By the time the post runs, Dialog::show's relayoutWindow
         * has installed the real wrap frame (same stack, earlier drain), and
         * a window removed in the same tick is skipped by the membership
         * check (pointer-value compare only — a removed window is never
         * dereferenced). */
        /* AOSP WMS focus transfer: only a focusable APPLICATION window
         * (attribute FLAG_NOT_FOCUSABLE clear, application layer — see
         * focusableAppWindow) can deactivate the previous active window's
         * tree. Satellites (toasts, non-focusable popups) and system-layer
         * windows (the IME) never do (a toast over an editor would else
         * collapse the keyboard and freeze the caret via IMM focusOut). */
        if (focusableAppWindow(win)) {
        deactWin->post([this, deactWin, win,
                        winAlive = win->mA11yListenerAlive,
                        deactAlive = deactWin->mA11yListenerAlive](){
            // A host closed in the same tick already took its full lifecycle
            // in removeWindow — the token check keeps this post from pausing
            // it a second time (AOSP never double-dispatches pause), and a
            // satellite deleted before the drain (bulk remove, app delete —
            // paths that skip close()'s queue purge) or whose ADDRESS was
            // reused by a new window cannot feed the verdict: token +
            // membership, pointer-value compare only.
            if (!*deactAlive) return;
            /* The ADDED window may itself be gone before the drain (a
             * same-tick construct+destroy — e.g. a MediaController built and
             * deleted in one test statement): focusableAppWindow(win) reads
             * its flags, so the aliveness token must gate BEFORE the
             * focusability recheck, not after it (winLive below was too
             * late — a use-after-free). */
            if (!*winAlive) return;
            /* Drain-time focusability recheck: CDROID windows register with
             * the WM at CONSTRUCTION (Window ctor), while popup flags land
             * later in the show pipeline (invokePopup's setFlags) — the gate
             * above may have read stale ctor defaults for a satellite popup.
             * AOSP evaluates focusability once, against the params handed to
             * addView; re-verifying here is the port's timing equivalent (a
             * window that armed FLAG_NOT_FOCUSABLE by now no longer
             * deactivates the host). Regular windows' flags are constant, so
             * this changes nothing for them. */
            if (!focusableAppWindow(win)) return;
            const bool winLive = *winAlive
                    && std::find(mWindows.begin(), mWindows.end(), win) != mWindows.end();
            const bool occludes = winLive
                    && win->getVisibility() == View::VISIBLE
                    /* AOSP WMS: a FLOATING window (themed windowIsFloating —
                     * dialogs) never occludes the host behind it, however
                     * fullscreen its decor is. CDROID dialog decors span the
                     * display, so the pure-geometry test below stopped the
                     * host on every dialog-show — DialogFragment.onStop ->
                     * Dialog::hide() blinded the just-shown dialog and left
                     * its fragment registered (the preference-dialog
                     * "opens once, then never again" syndrome). */
                    && !win->isFloating()
                    && win->mWindowFrame.contains(deactWin->mWindowFrame);
            pauseAndStop(deactWin, occludes);
            /* AOSP order: onPause BEFORE the window-focus loss (the
             * focusability/layer gate is the enclosing if). */
            if (winLive) deactWin->dispatchWindowFocusChanged(false);
        });
        }
    }

    View::AttachInfo*info = new View::AttachInfo(win->getContext());
    info->mContentInsets.setEmpty();
    info->mRootView = win;
    win->dispatchAttachedToWindow(info,win->getVisibility());
    win->post([win, winAlive = win->mA11yListenerAlive](){
        /* Same-tick construct+destroy (a window deleted without close()'s
         * queue purge — app/test delete paths): the lifecycle trio must not
         * run on a freed window. Mirrors the aliveness token on the
         * window-focus post below. */
        if (!*winAlive) return;   // deleted before the drain — skip
        win->onCreate(nullptr);
        win->onStart();
        win->onResume();
        win->mResumed = true;
    });
    win->post([this, win, winAlive = win->mA11yListenerAlive](){
        if (!*winAlive) return;   // deleted before the drain — skip
        /* Stale-gain guard: another window may have become active before the
         * drain (same-tick add/raise) — only the live active window may claim
         * window focus. mActiveWindow only ever holds a focusable application
         * window (see below), so the membership alone carries the gate. The
         * observer + tree dispatch both live in Window::dispatchWindowFocusChanged
         * (guarded on mHasWindowFocus, AOSP dispatchFocusEvent). */
        if (mActiveWindow == win) {
            win->dispatchWindowFocusChanged(true);
        }
    });
    /* AOSP: only a focusable APPLICATION window becomes THE active window —
     * satellites (toasts, non-focusable popups) and system-layer windows
     * (the IME) never displace the focused app; an IME overlay is not an
     * activity, and parking it here used to redirect every later
     * deactivation/restart at the satellite while the real foreground app
     * missed its lifecycle and focus bookkeeping entirely. */
    if (focusableAppWindow(win)) {
        mActiveWindow = win;
    }
    LOGV("win=%p AttachInfo=%p windows.size=%d",win,info,mWindows.size());
}

bool WindowManager::removeWindowCore(Window*w){
    // Membership check first (AOSP WMS removes by token lookup): a window can
    // reach here twice — e.g. close()'s finishClose() removes it, then the
    // posted delete self -> ~Window removes it again — and the early return
    // must also guard the lifecycle above the erase (a double remove must not
    // re-deliver pause/stop or re-detach; erasing end() is additionally UB —
    // memmove past the vector block corrupts the heap, see the DIALOG suite).
    auto itw = std::find(mWindows.begin(),mWindows.end(),w);
    if(itw == mWindows.end()) return false;
    /* AOSP WMS drops ALL per-window state when the token leaves (removeWindow
     * clears every container the WindowState lived in). The soft-input frame
     * backup holds a raw Window* — erase it with the window, or the next
     * onSoftInputHidden restores a frame into freed memory (UAF: a non-focusable
     * popup over an editor can close while the IME stays visible, and the IME
     * hide then walks the stale entry). */
    mSoftInputBackup.erase(w);
    if(w == mActiveWindow){
        mActiveWindow = nullptr;
    }
    if(focusableAppWindow(w)){
        /* AOSP order: onPause BEFORE the window-focus loss (the observer
         * fires from Window::dispatchWindowFocusChanged, guarded). A
         * non-qualifying window (FLAG_NOT_FOCUSABLE satellite / system
         * layer) never held window focus — nothing to dispatch. */
        pauseAndStop(w);
        w->dispatchWindowFocusChanged(false);
    }
    const Rect wrect = w->mWindowFrame;
    mWindows.erase(itw);
    for(auto w1:mWindows){
        damageWindow(w1,wrect);
    }
    return true;
}

/* Key-routing / restart targets must qualify the same way the focus
 * transfer does: attribute-focusable, application layer, visible. Reading
 * only the View-side FOCUSABLE bit routed hardware keys into NOT_FOCUSABLE
 * satellites (a visible toast used to swallow every key until it timed
 * out). */
Window*WindowManager::topFocusableWindow(){
    for(auto it=mWindows.rbegin();it!=mWindows.rend();it++){
        if(focusableAppWindow(*it)&&(*it)->getVisibility()==View::VISIBLE)
            return *it;
    }
    return nullptr;
}

Window*WindowManager::topFocusableApplicationWindow(){
    return topFocusableWindow();   // focusableAppWindow carries the layer+flag gates
}

void WindowManager::removeWindow(Window*w){
    if(!removeWindowCore(w)) return;
    // Detach the view tree (derived window is still alive here, so virtual onDetachedFromWindow
    // dispatches correctly). This nulls w->mAttachInfo, so the AttachInfo cannot be freed by
    // ~Window -- Window::close() stashes it (before calling removeWindow) and hands it to the
    // posted lambda that frees it. removeWindow itself does NOT free the window or AttachInfo;
    // it only drops the window from the compositor list so a replacement shown in the same tick
    // doesn't race a still-listed window.
    w->dispatchDetachedFromWindow();
    if (!mTearingDown) {
        // Restart the next visible window. Suppressed during ~WindowManager's
        // sweep: mActiveWindow may point at a window the sweep already deleted,
        // and focusing a half-destroyed activity re-enters its dead
        // FragmentManager.
        Window*const restartWin = topFocusableApplicationWindow();
        if(restartWin){
            if(restartWin!=mActiveWindow){
                     /* POSTED, like the deactivation: addWindow queues the
                      * host's onPause, so a same-tick add+remove would run a
                      * synchronous resume BEFORE the queued pause and leave
                      * the host PAUSED; posting keeps the pair FIFO. The
                      * focus return moves inside the post too — a synchronous
                      * focus-while-paused window is a state no AOSP app ever
                      * sees. fullRestart comes from mStoppedByWm (the
                      * DELIVERED-stop bookkeeping), not a bounds re-derivation
                      * at remove time: the add-side verdict ran at post time,
                      * and geometry/visibility changes in between made
                      * re-derivation produce onStart-without-onStop pairs. A
                      * quitting looper drops the post — strictly safer than
                      * re-entering a half-destroyed activity at exit. */
                     auto alive = restartWin->mA11yListenerAlive;
                     const bool fullRestart = restartWin->mStoppedByWm;
                     restartWin->post([restartWin, alive, fullRestart](){
                         if (!*alive) return;   // deleted before the drain — skip
                         /* Teardown guard (P2): recreate()'s finishClose
                          * detaches the tree synchronously while the delete
                          * post is still queued behind this one — resuming
                          * that half-destroyed window re-registers app
                          * listeners (e.g. deskclock's drop-shadow watcher
                          * on the UiDataModel singleton) against views that
                          * are about to be freed. Mirrors addWindow's
                          * stale-gain recheck at drain time. */
                         if (!restartWin->isAttachedToWindow()) return;
                         restartWin->dispatchWindowFocusChanged(true);
                         if (fullRestart) {
                             restartWin->mStoppedByWm = false;
                             restartWin->onStart();
                         }
                         /* AOSP contract: never resume an already-resumed
                          * activity — the satellite-popup pause skip made
                          * this restart post an unpaired second resume. */
                         if (!restartWin->mResumed) {
                             restartWin->onResume();
                             restartWin->mResumed = true;
                         }
                     });
            }
            mActiveWindow = restartWin;
        }
        // The removed window may have been the last one (single-window apps,
        // Window::recreate before the replacement is added): no window to focus.
        if(mActiveWindow) mActiveWindow->invalidate();
    }
    GraphDevice::getInstance().flip();
    LOGI("w=%p windows.size=%d",w,mWindows.size());
}

void WindowManager::moveWindow(Window*w,int x,int y){
    moveWindow(w,x,y,-1,-1);
}

void WindowManager::relayoutWindow(Window*w){
    WindowManager::LayoutParams& attrs = w->getAttributes();
    /* AOSP WindowState.computeFrame: windows place against the CONTAINING
     * frame — display minus system decor (the policy-inset layer) — never the
     * raw display. Unregistered embedders keep the full display
     * (bit-identical historical behavior); a registered frame confines every
     * MATCH_PARENT/wrap placement to the content area. The Gravity pair and
     * the margin fractions below track this container verbatim. */
    const Rect display = getContentFrame();
    const int pw = display.width, ph = display.height;

    // AOSP WindowState.applyGravityAndUpdateFrame: MATCH_PARENT resolves to the
    // containing frame; any other value is used as-is (the host pushes the
    // measured wrap-content size into the attributes — ViewRootImpl's role).
    const int wsize = (attrs.width  == LayoutParams::MATCH_PARENT) ? pw : attrs.width;
    const int hsize = (attrs.height == LayoutParams::MATCH_PARENT) ? ph : attrs.height;

    // Set the frame, then make sure the window fits in the display frame —
    // the exact Gravity::apply / Gravity::applyDisplay pair WMS runs.
    // AOSP window margins (WindowManager.LayoutParams.horizontalMargin/
    // verticalMargin, android-36 WindowManager.java:4009-4021) are fractions
    // of the container added to the x/y offsets before Gravity.apply
    // consumes them as xAdj/yAdj ("This field is added with x to supply the
    // xAdj parameter"). Zero for every pre-existing window — placement is
    // unchanged unless a host sets them (Toast::setMargin).
    const int xAdj = attrs.x + (int)(display.width * attrs.horizontalMargin);
    const int yAdj = attrs.y + (int)(display.height * attrs.verticalMargin);
    Rect frame;
    Gravity::apply(attrs.gravity, wsize, hsize, display, xAdj, yAdj, frame);
    Gravity::applyDisplay(attrs.gravity, display, frame);
    moveWindow(w, frame.left, frame.top, frame.width, frame.height);
}

void WindowManager::exposeRegionBelow(Window*w,const Rect&grc,bool onlyVisible){
    // Repaint a global rect from the windows BELOW w (they are the ones the moving
    // surface uncovers) — the same damage pattern moveWindow/hideWindow use.
    // onlyVisible: skip windows whose last-compose visible region is empty
    // (the per-frame fade path — uncover/vacated repair must stay ungated).
    const auto itw = std::find(mWindows.begin(), mWindows.end(), w);
    for(auto it = mWindows.begin(); it < itw; it++){
        if (onlyVisible && (*it)->mVisibleRgn && (*it)->mVisibleRgn->empty()) continue;
        damageWindow((*it),grc);
    }
    /* Vacated pixels with no window beneath keep their last frame forever
     * (single-window apps: the enter-slide's faded trail under a dialog) —
     * hand the rect to the backdrop damage too; compose clears whatever
     * stays unclaimed after subtracting the current window frames. */
    GraphDevice::getInstance().damageBackdrop(grc);
}

void WindowManager::damageRegion(const Rect&grc){
    // Repaint a global rect from EVERY window — ghost-layer support: the region
    // under a compositor ghost (a removed window's snapshot) must re-blit from
    // the windows below before the ghost's next frame. The compose pass
    // intersects each union with the window's visible region, so over-covering
    // is clipped away.
    for(auto w : mWindows){
        damageWindow(w,grc);
    }
    GraphDevice::getInstance().damageBackdrop(grc);
}


void WindowManager::moveWindow(Window*w,int x,int y,int width,int height){
    Rect rcw = w->mWindowFrame;
    Rect rcw2 =rcw;
    rcw2.left = x;
    rcw2.top = y;
    rcw2.width = ((width<0||width==INT_MAX)?rcw.width:width);
    rcw2.height= ((height<0||height==INT_MAX)?rcw.height:height);
    /* Single-writer contract (AOSP WindowState.computeFrame is the only frame
     * producer): the FRAME record carries the on-screen rect; the root View
     * rect stays window-local (0,0,w,h) — ViewRootImpl.performLayout lays the
     * host out at the origin, and Window::doLayout rewrites the View rect to
     * (0,0,w,h) on every traversal, so the screen origin must NOT live there
     * (pre-P1 it did, and the next layout pass clobbered every positioned
     * window back to the top-left while the compositor kept blitting the
     * stale pixels — the three-coordinate-system bug). */
    w->mWindowFrame = rcw2;
    w->setFrame(0, 0, rcw2.width, rcw2.height);
    /* Window placement lives on the frame; getLocationOnScreen adds it back
     * through AttachInfo. Without this sync, views in a WM-moved window
     * (every popup via invokePopup) reported window-local coordinates as
     * their screen position (the CTS position-family LIVE REDs). */
    if (w->mAttachInfo != nullptr) {
        w->mAttachInfo->mWindowLeft = x;
        w->mAttachInfo->mWindowTop = y;
    }
    const auto itw = std::find(mWindows.begin(),mWindows.end(),w);
    if( w->isAttachedToWindow() && (w->getVisibility()==View::VISIBLE)){
        for(auto it = mWindows.begin(); it < itw; it++){
           // Vacated band = old frame minus the new one, delivered through
           // damageWindow: translated-space delivery (a lower window
           // mid-SLIDE gets the band in ITS surface space) and the
           // compose-side translucent propagation both ride it — the old
           // direct fill used the RESTING origin and skipped propagation.
           Cairo::RefPtr<Cairo::Region>band = Cairo::Region::create((Cairo::RectangleInt&)rcw);
           band->subtract((Cairo::RectangleInt&)rcw2);
           for (int b = 0; b < band->get_num_rectangles(); b++) {
               const Cairo::RectangleInt br = band->get_rectangle(b);
               damageWindow((*it), Rect::Make(br.x, br.y, br.width, br.height));
           }
        }
        GraphDevice::getInstance().flip();
    }
}

void WindowManager::onSoftInputShown(Window* ime){
    // AOSP adjustResize: with the IME visible the application window lays out
    // inside the remaining screen area. The IME docks at the screen bottom, so
    // the new bottom edge is the IME's top.
    if(ime==nullptr) return;
    const int imeTop = ime->mWindowFrame.top;
    for(Window* w : mWindows){
        if(w==ime || w->getVisibility()!=View::VISIBLE) continue;
        if(w->getAttributes().type >= Window::TYPE_SYSTEM_WINDOW) continue; // IME/popups: no adjust
        const int adjust = w->getAttributes().softInputMode & LayoutParams::SOFT_INPUT_MASK_ADJUST;
        if(adjust == LayoutParams::SOFT_INPUT_ADJUST_NOTHING) continue;
        if(w->mWindowFrame.bottom() <= imeTop) continue; // already clear of the IME
        // Record the backup only on the FIRST shrink: a re-run (the IME resized
        // itself while visible) would otherwise snapshot the already-shrunk frame
        // and the later restore would un-shrink to the previous IME top instead
        // of the full window.
        if(mSoftInputBackup.find(w)==mSoftInputBackup.end())
            mSoftInputBackup[w] = w->mWindowFrame;
        /* Relayout the tree in the shrunken size, then moveWindow — the
         * frame's single writer — records the new frame, syncs AttachInfo and
         * damages the vacated band (the old direct View::layout frame write
         * was a bypass: mWindowFrame went stale and a11y diverged from the
         * compositor after every IME resize). */
        const int newH = imeTop - w->mWindowFrame.top;
        w->layout(0, 0, w->getWidth(), newH);
        moveWindow(w, w->mWindowFrame.left, w->mWindowFrame.top, w->getWidth(), newH);
        LOGV("softinput resize win=%p %d->%d",w,w->getHeight(),newH);
    }
}

void WindowManager::onSoftInputHidden(Window* ime){
    // Restore the backed-up frames; the windows relayout to full size and the
    // exposeRegionBelow damage from hideWindow repaints the uncovered band.
    // Iterate a SNAPSHOT: layout() synchronously fires OnLayoutChange
    // listeners, and a listener that closes the window being restored goes
    // removeWindowCore -> mSoftInputBackup.erase(w) — mutating the map under
    // the range-for iterator would be UB.
    std::unordered_map<Window*, Rect> backup;
    backup.swap(mSoftInputBackup);
    for(auto& kv : backup){
        Window* w = kv.first;
        const Rect& r = kv.second;
        w->layout(0, 0, r.width, r.height);
        moveWindow(w, r.left, r.top, r.width, r.height);
    }
}

void WindowManager::hideWindow(Window*w){
    if(w==nullptr) return;
    const Rect wrect = w->mWindowFrame;
    // w has just been hidden (INVISIBLE/GONE) by its caller's setVisibility,
    // which is what triggered the onVisibilityChanged that calls us. Propagate
    // the now-exposed screen area as dirty (in each window's local coords) to
    // every other window so composeSurfaces repaints it from the windows below.
    // We do NOT set visibility here (the caller already did) — same damage-
    // propagation pattern as removeWindow/moveWindow.
    for(auto itr=mWindows.begin(); itr!=mWindows.end(); itr++){
        if((*itr)==w) continue;
        damageWindow((*itr),wrect);
    }
    GraphDevice::getInstance().flip();
}

Window*WindowManager::getActiveWindow()const{
    return mActiveWindow;
}

void WindowManager::setAccessibilityFetchFlags(Window* window, int flags) {
    // AccessibilityInteractionController.java:973 — the ViewRootImpl side
    // writes the client's fetch flags into the fetched root's AttachInfo
    // (WindowManager creates and owns that AttachInfo, the ViewRootImpl role).
    if (window != nullptr && window->mAttachInfo != nullptr) {
        window->mAttachInfo->mAccessibilityFetchFlags = flags;
    }
}

Window*WindowManager::getActiveApplicationWindow(){
    // mWindows is bottom-up: the first application window from the top.
    for(auto it = mWindows.rbegin(); it != mWindows.rend(); it++){
        if((*it)->getAttributes().type < Window::TYPE_SYSTEM_WINDOW)
            return *it;
    }
    return nullptr;
}

void WindowManager::bringToFront(Window*win){
    if(mActiveWindow==win) return;
    win->mLayer = (win->window_type<<16)|0x7FFF;
    resortLayers();
    /* Only a focusable APPLICATION window activates (AOSP: raising a toast
     * or a non-focusable popup reorders the surface but is not an activity
     * restart — no lifecycle, no focus transfer, no active-window change). */
    const bool activates = focusableAppWindow(win);
    Window*const deactWin = mActiveWindow;
    if (deactWin && activates) {
        auto deactAlive = deactWin->mA11yListenerAlive;
        /* AOSP restart ordering: the DEMOTED window's onPause (+onStop when
         * covered) runs BEFORE the raised window's onStart/onResume. Post the
         * deactivation FIRST so the shared FIFO delivers pause-then-resume —
         * the old order posted the resume first, a shuffle no AOSP app sees. */
        deactWin->post([deactWin, deactAlive](){
            if (!*deactAlive) return;   // deleted before the drain — skip
            pauseAndStop(deactWin);
            deactWin->dispatchWindowFocusChanged(false);
        });
    }
    if (activates) {
        win->mStoppedByWm = false;
        auto winAlive = win->mA11yListenerAlive;
        win->post([this, win, winAlive](){
            if (!*winAlive) return;
            win->onStart();
            if (!win->mResumed) {   // AOSP: no resume when already resumed
                win->onResume();
                win->mResumed = true;
            }
            /* Stale-gain guard (same as addWindow's activation post). */
            if (mActiveWindow == win) win->dispatchWindowFocusChanged(true);
        });
        mActiveWindow = win;
    }
    win->mPendingRgn->do_union({0,0,win->getWidth(),win->getHeight()});
    GraphDevice::getInstance().flip();
}

int WindowManager::enumWindows(WNDENUMPROC cbk){
    int rc = 0;
    for(auto& w:mWindows)
       rc+=cbk(w);
    return rc;
}

int WindowManager::getWindows(std::vector<Window*>&wins){
    wins = mWindows;
    return mWindows.size();
}

int WindowManager::getVisibleWindows(std::vector<Window*>&wins){
    for(auto& w:mWindows){
        if(w->getVisibility()==View::VISIBLE)
           wins.push_back(w);
    }
    return wins.size();
}

void WindowManager::processEvent(InputEvent&e){
   /* Observer sees EVERYTHING the user physically did, before system-key
    * policy — a recorder must capture keys the policy eats (BACK) too. */
   if (sInputEventObserver) sInputEventObserver(e);
   if(e.getType()==InputEvent::INPUT_EVENT_TYPE_KEY
           && interceptKeyBeforeQueueing((KeyEvent&)e)){
       return;   // consumed by system policy — never routed to a window
   }
   switch(e.getType()){
   case InputEvent::INPUT_EVENT_TYPE_KEY: onKeyEvent((KeyEvent&)e); break;
   case InputEvent::INPUT_EVENT_TYPE_MOTION: onMotion((MotionEvent&)e);break;
   default:break;
   }
}

InputEventObserver WindowManager::sInputEventObserver = nullptr;

void WindowManager::setInputEventObserver(InputEventObserver observer) {
    sInputEventObserver = std::move(observer);
}


void WindowManager::onMotion(MotionEvent&event) {
   // Notify the focused child
   const int x = event.getX();
   const int y = event.getY();
   const int action = event.getActionMasked();
   // If this is a touchscreen/stylus/touchpad event, keep existing behavior.
   if (event.isFromSource(InputDevice::SOURCE_CLASS_POINTER)){
       Window* hitTarget = nullptr;
       std::vector<Window*> outsideWatchers;   // FLAG_WATCH_OUTSIDE_TOUCH windows above the target
       for (auto itr = mWindows.rbegin(); itr != mWindows.rend(); itr++) {
           auto w = (*itr);
           LOGV_IF(action != MotionEvent::ACTION_MOVE, "%s at(%d,%d)", MotionEvent::actionToString(action).c_str(), x, y);
           /* AOSP InputDispatcher.findTouchedWindowAtLocked (InputDispatcher.cpp:1026-1047):
              a NOT_TOUCHABLE window is skipped entirely, and a TOUCH-MODAL window
              (focusable && !FLAG_NOT_TOUCH_MODAL) claims the gesture EVEN OUTSIDE its
              frame — the traversal returns there and windows below receive nothing
              (a dialog's outside-tap is consumed by the dialog itself: the real
              out-of-frame gesture reaches Dialog.onTouchEvent, whose shouldCloseOnTouch
              UP-out-of-bounds clause dismisses without click-through). Only a
              non-modal window with the point outside its frame falls through, and
              such a window that watches outside touch is then collected for an
              ACTION_OUTSIDE notification (dispatched as FLAG_DISPATCH_AS_OUTSIDE —
              the resolvedAction rewrite, :2966-2968) while the real gesture continues
              to the windows behind. The visibility gate matters: a dismissed-but-
              not-yet-removed dialog window (teardown is posted) must not be notified.
              DOWN only — no UP/POINTER_DOWN notification (:2022 addOutsideTargets=
              isDown). */
           const int wflags = w->getAttributes().flags;
           const bool touchable = !(wflags & WindowManager::LayoutParams::FLAG_NOT_TOUCHABLE);
           const bool touchModal = !(wflags & WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE)
                                && !(wflags & WindowManager::LayoutParams::FLAG_NOT_TOUCH_MODAL);
           if ((w->getVisibility() == View::VISIBLE) && touchable
                        && (touchModal || w->mWindowFrame.contains(x, y))) {
               hitTarget = w;
               /* Touch-mode entry on ACTION_DOWN moved INTO the window
                  (Window::dispatchPointerEvent, the ViewRootImpl.processPointerEvent
                  stage — ViewRootImpl.java:7893-7897): AOSP's InputDispatcher
                  never enters touch mode; the ViewRoot of the RECEIVING window
                  does. Running it loop-wide here cleared focus on unrelated
                  upper windows, and its focus callbacks could re-enter addWindow
                  mid-iteration. ACTION_UP never exits touch mode — only
                  non-touch input or requestFocusFromTouch() does. */
               event.offsetLocation(-w->mWindowFrame.left, -w->mWindowFrame.top);
               w->dispatchPointerEvent(event);
               event.offsetLocation(w->mWindowFrame.left, w->mWindowFrame.top);
               break;
           }
           if ((action == MotionEvent::ACTION_DOWN)
                   && (w->getVisibility() == View::VISIBLE) && touchable && !touchModal
                   && (wflags & WindowManager::LayoutParams::FLAG_WATCH_OUTSIDE_TOUCH)) {
               outsideWatchers.push_back(w);
           }
       }
       /* Deliver ACTION_OUTSIDE only when a target exists: AOSP drops the whole
          dispatch on a target-less DOWN ("no touched foreground window",
          InputDispatcher.cpp:2249-2253, :2320 — zero watchers notified).
          Deviation from AOSP's watcher-first order (tempTouchState lists outside
          targets before the target): the real event is dispatched above, THEN the
          watchers — an OUTSIDE handler may cancel/dismiss its window, mutating
          mWindows mid-iteration, so the copy is iterated after the fact. */
       if (hitTarget != nullptr) {
           for (Window* w : outsideWatchers) {
               dispatchSyntheticMotion(event, MotionEvent::ACTION_OUTSIDE, w);
           }
       }
       return;
   }

   // Pointer (mouse) handling: support hover enter/exit/move, button press/release, scroll.
   Window* target = nullptr;
   for (auto itr = mWindows.rbegin(); itr != mWindows.rend(); itr++) {
       auto w = (*itr);
       if ((w->getVisibility() == View::VISIBLE) && w->mWindowFrame.contains(x, y)) {
           target = w;
           break;
       }
   }

   // Hover exit for previously hovered window when pointer moved out
   if (mHoveredWindow && mHoveredWindow != target) {
       dispatchSyntheticMotion(event, MotionEvent::ACTION_HOVER_EXIT, mHoveredWindow);
       mHoveredWindow = nullptr;
   }

   if (target) {
       // If entering a new window, send hover enter
       if (mHoveredWindow != target) {
           dispatchSyntheticMotion(event, MotionEvent::ACTION_HOVER_ENTER, target);
           mHoveredWindow = target;
       }

       // Dispatch the original event to target window (offset to its coords)
       event.offsetLocation(-target->mWindowFrame.left, -target->mWindowFrame.top);

       // If this is a button press, bring window to front / activate it.
       // Focus BEFORE the touch stream (the AOSP invariant): the tapped
       // window's tree must already see window focus when the first event
       // arrives — dispatch the gain synchronously here, and let
       // bringToFront's later post dedupe through the mHasWindowFocus guard.
       // The lifecycle pair stays posted (FIFO: old window's pause first,
       // then this window's start/resume).
       if ((action == MotionEvent::ACTION_DOWN) || (action == MotionEvent::ACTION_BUTTON_PRESS)) {
           if (mActiveWindow != target) {
               if (focusableAppWindow(target)) {
                   target->dispatchWindowFocusChanged(true);
               }
               bringToFront(target);
           }
       }

       target->dispatchPointerEvent(event);
       event.offsetLocation(target->mWindowFrame.left, target->mWindowFrame.top);
       return;
   }

   // If no target and we had a hovered window already, clear it (hover exit already sent above).
   return;
}

/*static-like policy: runs in the non-virtual processEvent path, BEFORE
  onKeyEvent/any Window dispatch — apps overriding Window::processKeyEvent
  (their right) cannot defeat a system key. */
bool WindowManager::interceptKeyBeforeQueueing(KeyEvent& event) {
    // POWER is consumed before the app sees it — PhoneWindowManager's
    // interceptKeyBeforeQueueing position. The hal injects it as the host
    // window system's close gesture (xlib WM_DELETE_WINDOW, see graph_xlib.c):
    // closing the emulator window is the desktop's power-off. The exit request
    // stays in pure Looper vocabulary — no App reach-up from this policy path:
    // quitSafely keeps already-due messages (window teardown deletes) and
    // drops future ones; exec()'s loopOnce() returns false once they drain,
    // and ~App owns the aftermath (QueuedWork flush + subsystem teardown,
    // the "plain return from exec()" path).
    if (event.getKeyCode() == KeyEvent::KEYCODE_POWER
            && event.getAction() == KeyEvent::ACTION_UP) {
        Looper::getMainLooper()->quitSafely();
        return true;
    }
    return false;
}

Window* WindowManager::getFocusedWindow() {
    // AOSP WindowManagerService's focused window (see header): a system-layer
    // active window (an open IME keyboard) does not take the application's
    // input focus — keys keep going to the active application window.
    if (mActiveWindow != nullptr && mActiveWindow->getVisibility() == View::VISIBLE
            && mActiveWindow->getAttributes().type >= Window::TYPE_SYSTEM_WINDOW) {
        Window* appWindow = getActiveApplicationWindow();
        if (appWindow != nullptr && appWindow->getVisibility() == View::VISIBLE) {
            return appWindow;
        }
    }
    return mActiveWindow;
}

void WindowManager::onKeyEvent(KeyEvent&event) {
    // Notify the focused child. Skip an active window that is not visible (e.g.
    // a dismissed IME window hidden via setVisibility(INVISIBLE)) so it does not
    // keep consuming key events; fall through to the next visible focusable window.
    Window* keyTarget = getFocusedWindow();
    if(keyTarget && keyTarget->getVisibility()==View::VISIBLE){
        keyTarget->processKeyEvent(event);
        return ;
    }
    Window*win = topFocusableWindow();
    if (win) {
        const int keyCode = event.getKeyCode();
        LOGV("Window:%p Key:%s[%x] action=%d",win,KeyEvent::keyCodeToString(keyCode).c_str(),keyCode,event.getAction());
        /* Touch-mode exit is NOT forced here: processKeyEvent runs the AOSP
         * gate (Window::checkForLeavingTouchModeAndConsume) for every window,
         * which exits touch mode only for navigation keys — the old bare
         * write here exited it for EVERY key on the fallback path only. */
        win->processKeyEvent(event);
    }
}

}  // namespace cdroid
