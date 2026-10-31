/*********************************************************************************
 * animstyleleak: deterministic hammer for the sAnimStyleCache unbounded growth
 * (the PathInterpolator +273/h residual family seen accumulating in ALL five
 * soak apps; root-caused 2026-10-01 against build 1999af101).
 *
 * Mechanism under test: Window::applyWindowAnimationStyle (cdwindowtransitions.cc)
 * keys the process-wide window-animation style cache on the theme ENGINE ADDRESS
 * ((handle << 32) ^ styleRes), and every AlertDialog::Builder(Context[, theme])
 * mints a fresh ContextThemeWrapper (alertdialog.cc "new ContextThemeWrapper(...)
 * in the Builder ctor) -> lazily a fresh Theme -> a fresh handle. So every dialog
 * show with a never-seen (handle, styleRes) pair adds one cache entry holding two
 * deep-cloned interpolators (enter+exit), never evicted until process exit.
 * The auto-test sweep only accumulates a few hundred per hour; this hammer drives
 * the same path rounds x families times in minutes.
 *
 * Protocol:
 *   ./animstyleleak [rounds] [mallocStats] [hold]
 *     rounds       default 240; each round shows+dismisses one dialog per family
 *     mallocStats  default 1; glibc malloc_stats() at post-warmup baseline and
 *                  at HOLD (stderr) — the in-use delta isolates this leak in the
 *                  log alone, no gdb needed for a quick yes/no.
 *     hold         default 1; after the last round the process IDLES instead of
 *                  exiting (the cache dtor frees everything at exit, so a heap
 *                  census MUST be taken while alive):
 *                      gdb -batch -p <pid> -ex "dump memory h.bin <heap> ..."
 *                      python3 /tmp/vtcount.py <pid> h.bin | grep -E \
 *                          "PathInterpolator|Accelerate|Decelerate"
 *                  then SIGINT.
 *
 * Expected readings:
 *   pre-fix  : interpolator counts scale LINEARLY with rounds (2x rounds -> ~2x
 *              count; a bounded cache would plateau) and malloc in-use grows by
 *              a few hundred bytes per round.
 *   post-fix : counts independent of rounds, malloc in-use delta ~0.
 *********************************************************************************/
#include <cdroid.h>
#include <cdlog.h>
#include <app/alertdialog.h>
#include <widget/internal_R.h>
#include <core/handler.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
using namespace cdroid;

namespace {
struct Family {
    const char* name;
    int themeResId;   /* 0 = Builder's resolveDialogTheme default */
};
const Family FAMILIES[] = {
    { "alert",    0 },                                                        /* alert-curve family    */
    { "holo",     (int)cdroid::internal::R::style::Theme_Holo_Dialog },      /* dialog decel-pair set */
    { "material", (int)cdroid::internal::R::style::Theme_Material_Dialog },  /* pathInterpolator set  */
};
const int NFAMILIES = (int)(sizeof(FAMILIES) / sizeof(FAMILIES[0]));

int   gRounds      = 240;
int   gDone        = 0;
bool  gMallocStats = true;
bool  gHold        = true;
bool  gBaseline    = false;

void dumpStats(const char* tag) {
    if (!gMallocStats) return;
    fprintf(stderr, "MALLOC-STATS %s\n", tag);
    fflush(stderr);
    malloc_stats();
    fflush(stderr);
}

void finish(cdroid::Handler* h) {
    fprintf(stderr, "RESULT: rounds=%d families=%d\n", gDone, NFAMILIES);
    dumpStats("final");
    if (gHold) {
        /* Stay alive for the external heap census; the operator SIGINTs us. */
        fprintf(stderr, "HOLDING pid=%d for heap census (vtcount), then SIGINT\n", (int)getpid());
        fflush(stderr);
    } else {
        /* Standalone Handler, dialog-queue-drain idiom (cf. dialogfragstress). */
        h->postDelayed([h]{ delete h; ::exit(0); }, 300);
    }
}

/* One dialog: show -> brief settle -> dismiss -> drain -> delete -> next.
 * The style extraction (and the cache insert under test) happens on the show
 * path; the generous delete delay only keeps window teardown out of the exit
 * animation's way. */
void runNext(cdroid::Handler* h) {
    if (gDone >= gRounds) { finish(h); return; }
    const int round = gDone++;
    const Family& fam = FAMILIES[round % NFAMILIES];

    cdroid::AlertDialog::Builder b(&cdroid::App::getInstance(), fam.themeResId);
    cdroid::Dialog* dlg = b.setTitle("animstyleleak")
        .setMessage(std::string("hammer round ") + std::to_string(round + 1)
                    + " family " + fam.name)
        .setPositiveButton("OK", [](cdroid::DialogInterface&, int){})
        .show();
    LOGD("HAMMER [%d/%d] family=%s", round + 1, gRounds, fam.name);

    /* Post-warmup baseline: after the first round per family has paid the
     * resource/theme warmup so the final delta isolates steady-state growth. */
    if (!gBaseline && gDone >= NFAMILIES) { gBaseline = true; dumpStats("baseline-after-warmup"); }

    h->postDelayed([h, dlg]{
        dlg->dismiss();
        h->postDelayed([h, dlg]{
            delete dlg;
            h->postDelayed([h]{ runNext(h); }, 20);
        }, 250);
    }, 60);
}
} // namespace

int main(int argc, const char* argv[]) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1) gRounds      = atoi(argv[1]);
    if (argc > 2) gMallocStats = (atoi(argv[2]) != 0);
    if (argc > 3) gHold        = (atoi(argv[3]) != 0);

    cdroid::App app(argc, argv);
    cdroid::Handler* h = new cdroid::Handler();
    h->postDelayed([h]{ runNext(h); }, 40);
    return app.exec();
}
