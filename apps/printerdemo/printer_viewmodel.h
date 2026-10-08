/*********************************************************************************
 * Activity-scoped data model for the MFP demo. Port of androidx.lifecycle.ViewModel
 * (viewModelScope / LiveData are not ported; Fragments re-read on view creation,
 * which is enough for nav-driven updates). Nothing in the layouts is hardcoded —
 * the ViewModel is the single source of the device telemetry.
 *********************************************************************************/
#ifndef __PRINTER_VIEWMODEL_H__
#define __PRINTER_VIEWMODEL_H__
#include <lifecycle/viewmodel.h>
#include <lifecycle/viewmodelprovider.h>
#include <core/app.h>
#include "R.h"
#include <cctype>
#include <string>
#include <vector>
#include <algorithm>

namespace printerdemo {

// One ink tank: label is the K/C/M/Y letter for the demo defaults, or the
// IPP marker name verbatim once real telemetry lands ("black cartridge",
// "photo black", "light cyan", ...).
struct InkCartridge {
    std::string label;   // "K" | "C" | "M" | "Y" | IPP marker name
    int level;           // remaining level in tenths of a percent, 0..1000 (850 == 85.0%)
    int color;           // ARGB fill color
    int lowThreshold;    // below this percent the level is flagged "low"
    int percent() const { return (level + 5) / 10; } // rounded to whole percent
};

// Fill color for a marker: the dye the name says (single letters first, then
// substrings so "photo black"/"light cyan" inherit), a gray family, else the
// CMYK cycle so any exotic marker still gets a distinct bar.
inline int markerColor(const std::string& marker, size_t fallbackIndex) {
    std::string n;
    for (char c : marker) n += (char)tolower((unsigned char)c);
    static const int kCycle[] = {(int)0xFF2E3440, (int)0xFF0288D1,
            (int)0xFFD81B60, (int)0xFFF9A825};
    if (n == "k" || n.find("black") != std::string::npos) return (int)0xFF2E3440;
    if (n == "c" || n.find("cyan") != std::string::npos) return (int)0xFF0288D1;
    if (n == "m" || n.find("magenta") != std::string::npos) return (int)0xFFD81B60;
    if (n == "y" || n.find("yellow") != std::string::npos) return (int)0xFFF9A825;
    if (n.find("gra") != std::string::npos) return (int)0xFF9E9E9E;  // gray/grey
    return kCycle[fallbackIndex % 4];
}

// A paper tray: sheets loaded vs. capacity.
struct PaperTray {
    std::string name;    // empty = default tray label, resolved from resources
    int capacity;        // sheets the tray holds
    int remaining;       // sheets currently loaded
    int percent() const { return capacity > 0 ? (remaining * 100 + capacity / 2) / capacity : 0; }
};

// The file awaiting the print-options screen (browser -> options handoff bus).
struct PendingPrintFile {
    std::string path;
    std::string name;
    long long size = 0;
    bool valid = false;
};

// Holds the live device telemetry (ink levels, paper, job counters, status) that
// every Fragment renders or mutates. Scoped to the FragmentActivity, so a single
// instance is shared across the NavHostFragment's sibling destinations.
class PrinterViewModel : public cdroid::lifecycle::ViewModel {
public:
    // Browser -> options handoff: the file the options screen configures.
    PendingPrintFile pendingPrint;
    PrinterViewModel()
        : mInks({ {"K", 850, (int)0xFF2E3440, 20},
                  {"C", 600, (int)0xFF0288D1, 20},
                  {"M", 400, (int)0xFFD81B60, 25},
                  {"Y", 720, (int)0xFFF9A825, 20} })
        , mPaper({"", 250, 200})
        , mStatus("")
        , mNetwork("Wi-Fi · CDROID-Net · 192.168.1.50") {}

    const std::vector<InkCartridge>& getInks() const { return mInks; }
    const PaperTray& getPaper() const { return mPaper; }
    int getTotalPrints() const { return mTotalPrints; }
    int getTotalScans() const { return mTotalScans; }
    int getTotalCopies() const { return mTotalCopies; }
    int getTotalMaintenance() const { return mTotalMaintenance; }
    const std::string& getStatus() const { return mStatus; }
    const std::string& getNetwork() const { return mNetwork; }
    // Display forms: telemetry defaults resolve through resources so every
    // shipped locale renders (the ViewModel outlives the activity — a
    // recreate must NOT pin the startup locale's strings); device-supplied
    // telemetry (applyTelemetry) overrides the defaults verbatim.
    std::string getStatusText() const {
        return mStatus.empty()
                ? cdroid::App::getInstance().getString(R::string::status_ready) : mStatus;
    }
    std::string getPaperTrayName() const {
        return mPaper.name.empty()
                ? cdroid::App::getInstance().getString(R::string::paper_tray) : mPaper.name;
    }

    // Applies live device telemetry read over IPP (printer-state / marker
    // levels / media / address). Plain parameters so this header stays free
    // of print-stack includes; PrinterPortal does the caps -> value mapping.
    void applyTelemetry(const std::string& status,
            const std::vector<std::pair<std::string, int>>& inks,
            const std::string& paperName, int paperRemaining, int paperCapacity,
            const std::string& network) {
        if (!status.empty()) mStatus = status;
        if (inks.size() == mInks.size()) {
            for (size_t i = 0; i < inks.size(); ++i) {
                mInks[i].level = inks[i].second * 10;  // percent -> tenths
            }
        } else if (!inks.empty()) {
            // Real marker set (any count): rebuild the tank list verbatim —
            // a mono laser shows one bar, a photo printer six.
            mInks.clear();
            for (size_t i = 0; i < inks.size(); ++i) {
                mInks.push_back(InkCartridge{inks[i].first, inks[i].second * 10,
                        markerColor(inks[i].first, i), 20});
            }
        }
        if (!paperName.empty()) mPaper.name = paperName;
        if (paperCapacity > 0) mPaper.capacity = paperCapacity;
        mPaper.remaining = paperRemaining;
        if (!network.empty()) mNetwork = network;
    }

    // Lifetime print counter from the real device: IPP completed-job
    // impressions (pages), falling back to the completed-job count when the
    // printer reports no per-job impressions. No IPP surface exists for
    // scans — that counter stays session-local.
    void applyJobCounters(int completedJobs, int impressions) {
        // Monotonic: a later poll without per-job impressions falls back to the
        // completed-job COUNT, which is far smaller — never let the lifetime
        // counter rewind (the "thousand-page counter rewinds" V3 review note).
        if (impressions > 0) mTotalPrints = std::max(mTotalPrints, impressions);
        else if (completedJobs > 0) mTotalPrints = std::max(mTotalPrints, completedJobs);
    }

    // Each page/event drains 1% from the relevant tanks (INK_UNIT tenths = 1.0%).
    static constexpr int INK_UNIT = 10;

    // A copy job: bumps the copy/print counters by `copies`, feeds that many sheets,
    // and drains 1% per job (K always; C/M/Y too when color). Clamped at 0.
    void recordCopy(int copies, bool color) {
        if (copies <= 0) return;
        mTotalCopies += copies;
        mTotalPrints += copies;
        mPaper.remaining = std::max(0, mPaper.remaining - copies);
        for (auto& ink : mInks) {
            if (ink.label == "K" || color)
                ink.level = std::max(0, ink.level - INK_UNIT); // 1% per copy job
        }
    }
    // A scan: bumps the scan counter and drains 1% from every tank.
    void recordScan() {
        mTotalScans++;
        for (auto& ink : mInks) ink.level = std::max(0, ink.level - INK_UNIT);
    }
    // A maintenance cycle (clean / nozzle check / alignment / self-test).
    void recordMaintenance() { mTotalMaintenance++; }

private:

    std::vector<InkCartridge> mInks;
    PaperTray mPaper;
    // Lifetime page/event counters as read off a working machine's service menu.
    int mTotalPrints = 12480;
    int mTotalScans = 3206;
    int mTotalCopies = 5012;
    int mTotalMaintenance = 36;
    std::string mStatus;
    std::string mNetwork;
};

// C++ has no reflection, so the caller supplies the class-name -> instance map
// (see ViewModelProvider::Factory). Only PrinterViewModel is needed here.
class PrinterViewModelFactory : public cdroid::lifecycle::ViewModelProvider::Factory {
public:
    cdroid::lifecycle::ViewModel* create(const std::string& modelClass,
                                         cdroid::lifecycle::CreationExtras&) override {
        if (modelClass == "PrinterViewModel") return new PrinterViewModel();
        return nullptr;
    }
};

} // namespace printerdemo
#endif
