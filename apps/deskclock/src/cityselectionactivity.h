#ifndef __DESKCLOCK_CITYSELECTIONACTIVITY_H__
#define __DESKCLOCK_CITYSELECTIONACTIVITY_H__
/*********************************************************************************
 * Port of com.android.deskclock.worldclock.CitySelectionActivity — allows the
 * user to alter the cities selected for display.
 *
 * CDROID notes: extends Window (the Activity); the SectionIndexer
 * fast-scroll face is not ported (section indexes render, the thumb does
 * not).
 *
 * DELIBERATE DEVIATION from upstream: the search entry is an
 * AutoCompleteTextView above the list instead of a menu SearchView —
 * candidates under the typing point with the same City.matches semantics,
 * one focus domain, remote-control friendly. The SearchMenuItemController
 * stays on the screens that still want it.
 *********************************************************************************/
#include <widget/autocompletetextview.h>
#include <widget/cdwindow.h>
#include <widget/listview.h>

#include <actionbarmenu.h>
#include <dropshadowcontroller.h>

namespace cdroid {
namespace deskclock {
namespace worldclock {

class CitySuggestionAdapter;

class CitySelectionActivity : public Window {
private:
    class CityAdapter;

private:
    /** The list of all selected and unselected cities, indexed and possibly filtered. */
    ListView* mCitiesList = nullptr;

    /** The adapter that presents all of the selected and unselected cities. */
    CityAdapter* mCitiesAdapter = nullptr;

    /** Manages all action bar menu display and click handling. */
    actionbarmenu::OptionsMenuManager mOptionsMenuManager;

    /** The search field: ACTV with the city-name suggestions dropdown. */
    AutoCompleteTextView* mCitySearch = nullptr;

    /** The dropdown adapter behind mCitySearch (owned; defined in the .cc). */
    CitySuggestionAdapter* mCitySuggestions = nullptr;

    /** The controller that shows the drop shadow when content is not scrolled to the top. */
    DropShadowController* mDropShadowController = nullptr;

public:
    CitySelectionActivity();
    ~CitySelectionActivity() override;

    void onCreate(Bundle* savedInstanceState) override;
    void onResume() override;
    void onPause() override;
    bool onCreateOptionsMenu(Menu& menu) override;
    bool onPrepareOptionsMenu(Menu& menu) override;
    bool onOptionsItemSelected(MenuItem& item) override;

    /** SortOrderMenuItemController hook: honor a new city sort order. */
    void onSortOrderChanged();

private:
    /** Fast scrolling is only enabled while no filtering is happening. */
    void updateFastScrolling();
};

} // namespace worldclock
} // namespace deskclock
} // namespace cdroid

#endif // __DESKCLOCK_CITYSELECTIONACTIVITY_H__
