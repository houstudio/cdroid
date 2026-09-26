#include <cdroid.h>
#include <cdlog.h>
#include <fragment/fragment.h>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmenttransaction.h>
#include <transition/fade.h>
#include <transition/slide.h>
#include <widget/textview.h>
#include <app/alertdialog.h>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/gridlayoutmanager.h>
#include <drawable/rippledrawable.h>
#include <drawable/colorstatelist.h>
#include <drawable/colordrawable.h>
#include <view/motionevent.h>
#include <core/systemclock.h>

/* --list N churn: the last unprobed animator-creation surface — RecyclerView
 * item-animator storms (notifyItemChanged rotation + periodic
 * notifyDataSetChanged), mirroring preferencedemo's per-step preference
 * toggles. widgetsDemo (static lists, no notify churn) stays flat in soak —
 * this mode discriminates that variable. */
static int sTransitionKind = 0;   // 0 = Fade, 1 = Slide
static bool sPauseAfterChurn = false;

/* Reached exactly once when the churn completes and the pause begins — a
 * breakpoint target for `gdb -batch` mid-run heap dumps (no fifo/timing). */
extern "C" __attribute__((noinline)) void fkprobe_pause_marker() {}
static void enterPauseOnce() { static bool sMarked = false; if (!sMarked) { sMarked = true; fkprobe_pause_marker(); } }

class ProbeListAdapter : public RecyclerView::Adapter {
public:
    class Holder : public RecyclerView::ViewHolder {
    public:
        TextView* tv;
        Holder(View* v) : RecyclerView::ViewHolder(v) { tv = (TextView*)v; }
    };
    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup*, int) override {
        TextView* v = new TextView(&App::getInstance());
        v->setLayoutParams(new RecyclerView::LayoutParams(
                LayoutParams::MATCH_PARENT, 80));
        return new Holder(v);
    }
    void onBindViewHolder(RecyclerView::ViewHolder& h, int position) override {
        char buf[48];
        snprintf(buf, sizeof(buf), "row %d v%d", position, mVersion);
        ((Holder&)h).tv->setText(buf);
    }
    int getItemCount() override { return 20; }
    void bumpVersion() { mVersion++; }
private:
    int mVersion = 0;
};

static void armListChurn(Window* w, App& app, RecyclerView* rv, ProbeListAdapter* adapter,
        std::function<void()>& tick, int rounds, long settle, bool killMid) {
    tick = [&tick, &app, w, rv, adapter, rounds, settle, killMid]() mutable {
        static int round = 0;
        static RecyclerView* sRv = rv;
        static ProbeListAdapter* sAdapter = adapter;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: list churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: list churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            w->postDelayed(tick, 2000);
            return;
        }
        sAdapter->bumpVersion();
        if ((round & 3) == 3) {
            sAdapter->notifyDataSetChanged();      // full-storm rebind
        } else {
            sAdapter->notifyItemChanged(round % 20); // single-row ripple
        }
        round++;
        if (killMid && (round % 4) == 0 && round < rounds) {
            // List page dies mid-animation WITHOUT a detach pass first — the
            // direct-delete path (window posted-deletes / skip-detach callers).
            // ~View's onDetachedFromWindow is base-dispatched during destruction,
            // so RecyclerView's override (which drains the item animator) never
            // runs. removeView() first would dispatch detach and mask the bug.
            delete sRv;
            delete sAdapter;
            sRv = new RecyclerView(&app);
            sRv->setLayoutManager(std::unique_ptr<RecyclerView::LayoutManager>(new GridLayoutManager(&app, 1)));
            sAdapter = new ProbeListAdapter();
            sRv->setAdapter(sAdapter);
            w->addView(sRv);
        }
        w->postDelayed(tick, settle);
    };
    w->postDelayed(tick, settle);
}

using namespace cdroid;

/* FK probe — isolates the post-campaign animator-family residual (FloatKeyframe
 * +376/h, ~0.32/step in the 09-26 soak censuses) from the full-app noise. Each
 * mode churns ONE suspected animator family in a real window so frame pulses
 * materialize (the no-exec-loop variant does not leak — see asldleak.cc), then
 * exits cleanly for valgrind leak-check / census diffing:
 *   --frag N     fragment replace+pop churn with fragment Transitions
 *                (setEnter/Exit/Reenter/Return), mirroring preferencedemo's
 *                openScreen push/pop — the leading suspect (Transition animator
 *                deletion chain). Default transition Fade; --slide for Slide.
 *   --vpa N      ViewPropertyAnimator alpha churn on a plain view (VPA inner
 *                ValueAnimator family).
 *   --dialog N   AlertDialog show/dismiss churn (control: known-fixed domain).
 *   --slide      frag mode uses Slide(LEFT/RIGHT) pairs like preferencedemo.
 *   --settle MS  per-phase settle (default 350ms; transitions are ~300ms).
 *   --pause      after the churn, idle forever (2s no-op ticks) instead of
 *                exiting — for MID-RUN heap census via a parent gdb (the soak
 *                censuses measure live growth; at-exit vg cannot see "grows
 *                during run, freed at teardown" accumulation).
 * One mode per run (probe discipline). Rounds end in app.exit(0) unless paused. */


class ProbeFragment : public Fragment {
public:
    View* onCreateView(LayoutInflater*, ViewGroup*, Bundle*) override {
        TextView* tv = new TextView(getContext());
        char buf[48];
        snprintf(buf, sizeof(buf), "FK probe fragment #%d", sSeq);
        tv->setText(buf);
        tv->setTextColor(0xFFFFFFFF);
        tv->setBackgroundColor(0xFF203040);
        return tv;
    }
    static ProbeFragment* create() {
        auto* f = new ProbeFragment();
        f->sSeq = ++sCreated;
        if (sTransitionKind == 0) {
            f->setEnterTransition(new Fade());
            f->setExitTransition(new Fade());
            f->setReenterTransition(new Fade());
            f->setReturnTransition(new Fade());
        } else {
            // Edge pairing mirrors preferencedemo's SettingsFragment.
            f->setEnterTransition(new Slide(Gravity::RIGHT));
            f->setExitTransition(new Slide(Gravity::LEFT));
            f->setReenterTransition(new Slide(Gravity::LEFT));
            f->setReturnTransition(new Slide(Gravity::RIGHT));
        }
        return f;
    }
private:
    static int sCreated;
    int sSeq = 0;
};
int ProbeFragment::sCreated = 0;

class ProbeActivity : public FragmentActivity {
public:
    ProbeActivity() : FragmentActivity(0, 0, -1, -1) {
        setFocusable(true);
    }
};

/* Drivers arm a tick owned by MAIN's frame (asldleak idiom): the lambda must
 * not reference stack locals of the arming function — they die before exec. */
static void armFragChurn(ProbeActivity* act, App& app, std::function<void()>& tick, int rounds, long settle) {
    tick = [&tick, &app, act, rounds, settle]() mutable {
        static int round = 0;
        static bool pushed = false;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: frag churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: frag churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            act->postDelayed(tick, 2000);
            return;
        }
        auto* fm = act->getSupportFragmentManager();
        if (!pushed) {
            fm->beginTransaction()
                ->replace(act->getFragmentContainerId(), ProbeFragment::create())
                .addToBackStack("probe")
                .commit();
            pushed = true;
        } else {
            fm->popBackStackImmediate();
            pushed = false;
            round++;
        }
        act->postDelayed(tick, settle);
    };
    act->postDelayed(tick, settle);
}

static void armVpaChurn(Window* w, App& app, TextView* tv, std::function<void()>& tick, int rounds, long settle) {
    tick = [&tick, &app, w, tv, rounds, settle]() mutable {
        static int round = 0;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: vpa churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: vpa churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            w->postDelayed(tick, 2000);
            return;
        }
        auto& vpa = tv->animate();
        vpa.alpha((round & 1) ? 1.f : 0.f).setDuration(200);
        vpa.start();
        round++;
        w->postDelayed(tick, settle);
    };
    w->postDelayed(tick, settle);
}

static void armDialogChurn(Window* w, App& app, std::function<void()>& tick, int rounds, long settle) {
    tick = [&tick, &app, w, rounds, settle]() mutable {
        static int round = 0;
        static bool showing = false;
        static AlertDialog* dialog = nullptr;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: dialog churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: dialog churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            w->postDelayed(tick, 2000);
            return;
        }
        if (!showing) {
            dialog = AlertDialog::Builder(&app).setTitle("FK probe").setMessage("churn").create();
            dialog->show();
            showing = true;
        } else {
            dialog->dismiss();
            delete dialog;
            dialog = nullptr;
            showing = false;
            round++;
        }
        w->postDelayed(tick, settle);
    };
    w->postDelayed(tick, settle);
}

/* --window N churn: window-level open/close — the one surface every leaking
 * app shares (deskclock pages/timers/city = Windows; prefdemo preference
 * dialogs = Windows) and every prior probe missed. Window::close() runs the
 * exit-animation/ghost machinery (startGhostExit's ObjectAnimator "alpha"
 * churns PVH+FK, and ghosts outlive their window by design). */
static void armWindowChurn(Window* host, App& app, std::function<void()>& tick, int rounds, long settle) {
    tick = [&tick, &app, host, rounds, settle]() mutable {
        static int round = 0;
        static Window* churn = nullptr;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: window churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: window churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            host->postDelayed(tick, 2000);
            return;
        }
        if (!churn) {
            churn = new Window(120, 120, 600, 400);
            churn->setBackgroundColor(0xFF304050);
        } else {
            churn->close();
            churn = nullptr;
            round++;
        }
        host->postDelayed(tick, settle);
    };
    host->postDelayed(tick, settle);
}

/* --ripple N [--kill]: touch-ripple churn — the ONLY animator surface the
 * auto-test soak exercises that programmatic probes miss (every sweep step
 * taps; each press runs RippleForeground's 3-anim enter + exit animators).
 * --kill destroys the host view at the pressed peak (mid-ripple), the
 * discriminator between the leaking apps (tap -> view/page dies instantly)
 * and flat widgetsDemo (taps toggle in place, views survive ripples). */
static void armRippleChurn(Window* host, App& app, std::function<void()>& tick,
        int rounds, long settle, bool killMid) {
    tick = [&tick, &app, host, rounds, settle, killMid]() mutable {
        static int round = 0;
        static bool pressed = false;
        static TextView* v = nullptr;
        if (round >= rounds) {
            if (!sPauseAfterChurn) { LOGD("fkprobe: ripple churn done (%d rounds)", round); app.exit(0); return; }
            if (round == rounds) { LOGD("fkprobe: ripple churn done (%d rounds); PAUSED for census", round); enterPauseOnce(); }
            host->postDelayed(tick, 2000);
            return;
        }
        if (v == nullptr) {
            v = new TextView(&app);
            v->setText("ripple target");
            v->setClickable(true);
            v->setBackground(new RippleDrawable(ColorStateList::valueOf(0x80222222),
                    new ColorDrawable(0x8000FF00), nullptr));
            v->setLayoutParams(new LayoutParams(LayoutParams::MATCH_PARENT, 120));
            host->addView(v);
        }
        const int64_t now = SystemClock::uptimeMillis();
        if (!pressed) {
            MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN, 64.f, 32.f, 0);
            v->dispatchTouchEvent(*down);
            down->recycle();
            pressed = true;
            if (killMid) {   // view dies at the ripple's enter peak
                host->removeView(v);
                delete v;
                v = nullptr;
                pressed = false;
                round++;
            }
        } else {
            MotionEvent* up = MotionEvent::obtain(now - 60, now, MotionEvent::ACTION_UP, 64.f, 32.f, 0);
            v->dispatchTouchEvent(*up);
            up->recycle();
            pressed = false;
            round++;
        }
        host->postDelayed(tick, settle);
    };
    host->postDelayed(tick, settle);
}

int main(int argc, const char* argv[]) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    int fragRounds = 0, vpaRounds = 0, dialogRounds = 0, listRounds = 0, windowRounds = 0, rippleRounds = 0;
    bool killMid = false;
    long settle = 350;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frag") && i + 1 < argc) fragRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--vpa") && i + 1 < argc) vpaRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dialog") && i + 1 < argc) dialogRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--list") && i + 1 < argc) listRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--window") && i + 1 < argc) windowRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ripple") && i + 1 < argc) rippleRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--kill")) killMid = true;
        else if (!strcmp(argv[i], "--slide")) sTransitionKind = 1;
        else if (!strcmp(argv[i], "--pause")) sPauseAfterChurn = true;
        else if (!strcmp(argv[i], "--settle") && i + 1 < argc) settle = atol(argv[++i]);
    }
    App app(argc, argv);
    std::function<void()> tick;   // main-frame owned (see the arm* note)

    if (fragRounds > 0) {
        auto* act = new ProbeActivity();
        armFragChurn(act, app, tick, fragRounds, settle);
    } else if (listRounds > 0) {
        Window* w = new Window(0, 0, -1, -1);
        auto* rv = new RecyclerView(&app);
        rv->setLayoutManager(std::unique_ptr<RecyclerView::LayoutManager>(new GridLayoutManager(&app, 1)));
        auto* adapter = new ProbeListAdapter();
        rv->setAdapter(adapter);
        w->addView(rv);
        armListChurn(w, app, rv, adapter, tick, listRounds, settle, killMid);
    } else if (windowRounds > 0) {
        Window* w = new Window(0, 0, -1, -1);
        TextView* tv = new TextView(&app);
        tv->setText("FK probe host view");
        w->addView(tv);
        armWindowChurn(w, app, tick, windowRounds, settle);
    } else if (rippleRounds > 0) {
        Window* w = new Window(0, 0, -1, -1);
        armRippleChurn(w, app, tick, rippleRounds, settle, killMid);
    } else if (vpaRounds > 0 || dialogRounds > 0) {
        Window* w = new Window(0, 0, -1, -1);
        TextView* tv = new TextView(&app);
        tv->setText("FK probe host view");
        w->addView(tv);
        if (vpaRounds > 0) armVpaChurn(w, app, tv, tick, vpaRounds, settle);
        else armDialogChurn(w, app, tick, dialogRounds, settle);
    } else {
        LOGD("fkprobe: no mode selected (--frag/--vpa/--dialog N)");
        return 0;
    }
    return app.exec();
}
