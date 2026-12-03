/*********************************************************************************
 * dialogfragstress: quantify the container-less DialogFragment reclamation gap.
 * Drives the exact PreferenceFragment.onDisplayPreferenceDialog lifecycle —
 * DialogFragment::show(FragmentManager, tag) then a dialog-side dismiss — N
 * times, counting live fragment instances (ctor ++ / dtor --). After each cycle
 * the count must drop back to 0: hard-removed container-less fragments are
 * reclaimed at the end of the exec path; without that sweep every cycle strands
 * one instance until the dispatchDestroy destroy-sweep. Throwaway verification
 * sample for the ListPreferenceDialogFragment leak report.
 *
 * Phase 2 (2026-10-10 deskclock label-dialog leak): the back-stack variant —
 * show through an UNNAMED back-stack entry (addToBackStack(null) + show(tx, tag),
 * the AOSP-DeskClock LabelDialogFragment pattern) then dismiss. dismissInternal
 * must pop that record BY ID so the record is deleted and the fragment reclaimed;
 * a stranded unnamed record vetoes reclamation and strands one instance per cycle.
 *********************************************************************************/
#include <cdroid.h>
#include <fragment/dialogfragment.h>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmenttransaction.h>
#include <app/alertdialog.h>
#include <porting/cdlog.h>
#include <cstdlib>
#include <string>
#include <vector>
using namespace cdroid;

using cdroid::DialogFragment;
using cdroid::FragmentActivity;

static int gLive = 0;
static const std::string DIALOG_TAG = "stress_dialog";

class StressDialogFragment : public cdroid::DialogFragment{
public:
    StressDialogFragment(){ ++gLive; }
    ~StressDialogFragment() override{ --gLive; }

    cdroid::Dialog* onCreateDialog(cdroid::Bundle*) override{
        cdroid::AlertDialog::Builder b(requireContext());
        b.setTitle("dialogfragstress");
        std::vector<std::string> items = {"one", "two", "three"};
        b.setSingleChoiceItems(items, 0, [](cdroid::Dialog&, int){});
        return b.create();
    }
};

class StressWindow : public FragmentActivity{
    int mCycles;
    int mDone = 0;
    int mDone2 = 0;
    bool mStarted = false;
public:
    explicit StressWindow(int cycles) : FragmentActivity(0, 0, -1, -1), mCycles(cycles){}

    void onResume() override{
        FragmentActivity::onResume();
        if(mStarted) return;
        mStarted = true;
        postDelayed([this]{ showOne(); }, 40);
    }

    void showOne(){
        auto* f = new StressDialogFragment();
        f->show(getSupportFragmentManager(), DIALOG_TAG);   // posts the add commit
        postDelayed([this, f]{
            // Dialog-side dismissal — the ListPreferenceDialogFragment item-click exit
            // (Dialog::dismiss -> dismiss listener -> DialogFragment::onDismiss). By the
            // time this lambda runs the add commit has drained (same-handler FIFO); the
            // removal commit it posts drains before settleOne below, where f is gone.
            if(f->getDialog()) f->getDialog()->dismiss();
            else               f->dismiss();
            postDelayed([this]{ settleOne(); }, 40);
        }, 40);
    }

    void settleOne(){
        LOGD("cycle %d/%d: live fragments = %d", mDone + 1, mCycles, gLive);
        if(++mDone < mCycles){
            postDelayed([this]{ showOne(); }, 40);
        }else{
            LOGD("RESULT: live_after_final_dismiss=%d (0 = reclaimed per cycle)", gLive);
            postDelayed([this]{ showOneBackStack(); }, 40);
        }
    }

    void showOneBackStack(){
        // The deskclock LabelDialogFragment pattern: the ADD lands on an UNNAMED back-stack
        // entry, so dismissInternal must take the pop-by-id path (mBackStackId from
        // commit()/allocBackStackIndex). The popped record is deleted and the fragment
        // reclaimed; a stranded record vetoes reclamation (one leak per cycle).
        auto* f = new StressDialogFragment();
        cdroid::FragmentManager* fm = getSupportFragmentManager();
        cdroid::FragmentTransaction* tx = fm->beginTransaction();
        if(cdroid::Fragment* existing = fm->findFragmentByTag(DIALOG_TAG)) tx->remove(existing);
        tx->addToBackStack(std::string());
        f->show(tx, DIALOG_TAG);   // mBackStackId = commit()'s back-stack entry id
        postDelayed([this, f]{
            f->dismiss();   // exercises the dismiss-by-id pop from inside a dialog callback
            postDelayed([this]{ settleOneBackStack(); }, 40);
        }, 40);
    }

    void settleOneBackStack(){
        LOGD("backstack cycle %d/%d: live fragments = %d", mDone2 + 1, mCycles, gLive);
        if(++mDone2 < mCycles){
            postDelayed([this]{ showOneBackStack(); }, 40);
        }else{
            LOGD("RESULT-BACKSTACK: live_after_final_dismiss=%d (0 = popped record reclaimed)",
                 gLive);
            close();   // full window teardown: exercises FM dispatchDestroy + destroy-sweep
            // Standalone Handler, NOT View::post: close() purges the window's post queue and
            // would drop the exit (same idiom as DialogFragment::onDestroyView's dialog delete).
            cdroid::Handler* h = new cdroid::Handler();
            h->postDelayed([h]{ delete h; ::exit(0); }, 300);
        }
    }
};

int main(int argc, const char* argv[]){
    setvbuf(stdout, nullptr, _IONBF, 0);
    const int cycles = (argc > 1) ? atoi(argv[1]) : 30;
    cdroid::App app(argc, argv);
    new StressWindow(cycles);
    return app.exec();
}
