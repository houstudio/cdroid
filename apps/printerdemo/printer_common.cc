/*********************************************************************************
 * Definitions for the cross-page helpers declared in printer_common.h.
 *********************************************************************************/
#include <core/app.h>
#include "printer_common.h"
#include <cdroid.h>
#include <navigation/navhostfragment.h>
#include <navigation/navcontroller.h>
#include <fragment/fragment.h>
#include <algorithm>
#include <cstdlib>
#include <fragment/fragmentactivity.h>
#include <lifecycle/viewmodelprovider.h>
#include <R.h>
#include "printer_viewmodel.h"

// First-boot locale: derived from LANG/LC_ALL when they name one of the
// shipped tables (zh-CN / zh-TW / en-*), else the Simplified default.
// "zh_TW.UTF-8" / "zh-TW" / "en_US.UTF-8" all normalize here.
static std::string initialLocaleTag() {
    const char* env = getenv("LC_ALL");
    if (!env || !*env) env = getenv("LANG");
    if (!env || !*env) return "zh-CN";
    std::string tag = env;
    const size_t dot = tag.find('.');
    if (dot != std::string::npos) tag = tag.substr(0, dot);   // strip .UTF-8
    std::replace(tag.begin(), tag.end(), '_', '-');
    if (tag.compare(0, 3, "zh-") == 0)
        return tag.rfind("TW") != std::string::npos ? "zh-TW" : "zh-CN";
    if (tag.compare(0, 2, "en") == 0) return "en-US";
    return "zh-CN";
}
std::string sLocaleTag = initialLocaleTag();

uint32_t themedColor(cdroid::Context& ctx, uint32_t attrId, uint32_t fallback) {
    const uint32_t attrs[2] = {attrId, 0};   // sentinel-terminated
    auto ta = ctx.obtainStyledAttributes(attrs);
    return ta ? ta->getColor(0, fallback) : fallback;
}

cdroid::NavController* navControllerOf(cdroid::Fragment* f){
    cdroid::NavHostFragment* host = dynamic_cast<cdroid::NavHostFragment*>(f->getParentFragment());
    return host ? host->getNavController() : nullptr;
}

// ---------------------------------------------------------------------------
// Device data model (androidx.lifecycle.ViewModel).
//   sharedPrinterVM() returns the single activity-scoped PrinterViewModel: HomeFragment
//   renders it, Copy/Scan/Maintain mutate it. Scoped to the FragmentActivity that
//   hosts the NavHostFragment, so the instance survives Fragment view destruction
//   (Home -> Copy -> back rebuilds Home's view and re-reads the updated counters/ink).
//   Mirrors ViewModelProvider(requireActivity()).get(PrinterViewModel::class.java).
// ---------------------------------------------------------------------------
printerdemo::PrinterViewModel* sharedPrinterVM(cdroid::Fragment* f){
    static printerdemo::PrinterViewModelFactory sFactory;
    auto* act = dynamic_cast<cdroid::FragmentActivity*>(f->getActivity());
    if(!act) return nullptr;
    cdroid::lifecycle::ViewModelProvider provider(&act->getViewModelStore(), &sFactory, nullptr);
    return provider.get<printerdemo::PrinterViewModel>("PrinterViewModel");
}

void applyLocale(const std::string& tag){
    if(tag == sLocaleTag) return;
    sLocaleTag = tag;
    cdroid::Configuration c = cdroid::App::getInstance().getResources().getConfiguration();
    c.setLocales(cdroid::LocaleList(std::vector<cdroid::Locale>{
            cdroid::Locale::forLanguageTag(tag)}));
    cdroid::App::getInstance().handleConfigurationChanged(c);
}

namespace printerdemo {
// Moved from printer_viewmodel.h so the header carries no R.h (resource
// ids stay in .cc per the include-hygiene rule).
std::string PrinterViewModel::getStatusText() const {
    return mStatus.empty()
            ? cdroid::App::getInstance().getString(R::string::status_ready) : mStatus;
}
std::string PrinterViewModel::getPaperTrayName() const {
    return mPaper.name.empty()
            ? cdroid::App::getInstance().getString(R::string::paper_tray) : mPaper.name;
}
} // namespace printerdemo
