#include <cityselectionactivity.h>

#include <R.h>

#include <algorithm>
#include <cctype>

#include <core/calendar.h>
#include <core/timezone.h>
#include <core/activityfactory.h>
#include <view/layoutinflater.h>
#include <widget/adapter.h>
#include <widget/autocompletetextview.h>
#include <widget/checkbox.h>
#include <widget/filterable.h>
#include <widget/internal_R.h>
#include <widget/listview.h>
#include <widget/textview.h>

#include <city.h>
#include <datamodel.h>
#include <searchmenuitemcontroller.h>
#include <utils.h>

using namespace ::deskclock;

namespace cdroid {

/** ArrayAdapter text binding for City (the dropdown line = the city name).
 * Fully qualified: an explicit specialization outside its namespace needs
 * the nested-name-specifier. */
template <> struct AdapterItemText<deskclock::data::City> {
    static std::string get(const deskclock::data::City& c) { return c.name; }
};

namespace deskclock {
namespace worldclock {

//
// CitySuggestionAdapter — the ACTV dropdown behind the city search field.
// Filter semantics stay upstream City.matches (case-folded,
// special-characters-stripped containment over name/phonetic forms), NOT the
// stock ArrayFilter prefix rule — the same results the menu SearchView path
// produced, just delivered as you type into the field.
//
class CitySuggestionAdapter : public ArrayAdapter<data::City> {
private:
    class CityFilter : public Filter {
    private:
        CitySuggestionAdapter* mOuter;
    protected:
        std::shared_ptr<FilterResults> performFiltering(const std::string& constraint) override {
            auto results = std::make_shared<FilterResults>();
            if (constraint.empty()) {
                results->count = 0;
                results->values.clear();
                return results;
            }
            std::string folded = constraint;
            std::transform(folded.begin(), folded.end(), folded.begin(),
                    [](unsigned char c) { return (char) std::toupper(c); });
            const std::string query = data::City::removeSpecialCharacters(folded);
            auto* kept = new std::vector<data::City>();
            for (const data::City& city : mOuter->mUnselectedCities) {
                if (city.matches(query)) kept->push_back(city);
            }
            results->count = (int) kept->size();
            results->values.push_back((void*) kept);
            return results;
        }
        void publishResults(const std::string&, FilterResults& results) override {
            if (!results.values.empty()) {
                auto* kept = (std::vector<data::City>*) results.values[0];
                mOuter->replaceAll(*kept);
                delete kept;
            }
            mOuter->notifyDataSetChanged();
        }
    public:
        explicit CityFilter(CitySuggestionAdapter* outer) : mOuter(outer) {}
    };

    std::vector<data::City> mUnselectedCities;
    Filter* mFilter;

    /* ArrayAdapter's list is private; the AOSP way to refill is clear() +
     * addAll() with notifications suppressed around the pair, one notify
     * after — exactly what a Loader swap does upstream. */
    void replaceAll(const std::vector<data::City>& cities) {
        setNotifyOnChange(false);
        clear();
        addAll(cities);
        setNotifyOnChange(true);
        notifyDataSetChanged();
    }

public:
    CitySuggestionAdapter(Context* context, int resource, int textViewResourceId)
        : ArrayAdapter<data::City>(context, resource, textViewResourceId),
          mFilter(new CityFilter(this)) {}
    ~CitySuggestionAdapter() override { delete mFilter; }

    void setUnselectedCities(const std::vector<data::City>& cities) {
        mUnselectedCities = cities;
    }
    Filter* getFilter() override { return mFilter; }

    /** The city behind a dropdown position (borrowed; valid until the next
     * filter round rewrites the list). */
    const data::City* cityAt(int position) {
        return position >= 0 && position < getCount() ? &getItemAt(position) : nullptr;
    }
};

//
// CityAdapter — presents data as [optional Selected-Cities header] + indexed cities.
//

class CitySelectionActivity::CityAdapter : public BaseAdapter {
private:
    Context* mContext;
    LayoutInflater* mInflater;

    /** 12-hour pattern (approximation of DateFormat.getBestDateTimePattern(locale, "hma")). */
    const std::string mPattern12 = "h:mm a";

    /** 24-hour pattern (approximation of getBestDateTimePattern(locale, "Hm")). */
    const std::string mPattern24 = "HH:mm";

    /** True when time should honor mPattern24; mPattern12 otherwise. */
    bool mIs24HoursMode = false;

    /** A calendar used to format time in a particular timezone. */
    std::unique_ptr<Calendar> mCalendar;

    /** The list of cities which may be filtered by a search term. */
    std::vector<data::City> mFilteredCities;

    /** The set of cities currently selected by the user (insertion-ordered). */
    std::vector<data::City> mUserSelectedCities;

    /** The number of user selections at the top of the adapter to avoid indexing. */
    int mOriginalUserSelectionCount = 0;

    static constexpr int VIEW_TYPE_SELECTED_CITIES_HEADER = 0;
    static constexpr int VIEW_TYPE_CITY = 1;

    /** Cache the child views of each city item view. */
    struct CityItemHolder {
        TextView* index;
        TextView* name;
        TextView* time;
        CheckBox* selected;
        /* Stable-address copy backing the CheckBox tag: getCity() returns a
         * reference into mFilteredCities, which filter() reallocates — a tag
         * borrowing that address dangles until the next rebind (upstream's
         * GC keeps the old City object alive instead). */
        std::unique_ptr<data::City> city;
    };

    /** One CityItemHolder per inflated item view (its convertView tag).
     * Upstream leans on GC; the adapter owns them here. */
    std::vector<CityItemHolder*> mItemHolders;

public:
    explicit CityAdapter(Context* context)
        : mContext(context), mInflater(LayoutInflater::from(context)) {
        mCalendar = Calendar::getInstance();
        mCalendar->setTimeInMillis(SystemClock::currentTimeMillis());
    }

    ~CityAdapter() {
        for (CityItemHolder* holder : mItemHolders) delete holder;
    }

    // --- upstream SectionIndexer is not ported (no fast-scroll thumb); the
    // index column still renders per-row via getShowIndex(). ---

    int getCount() const override {
        const int headerCount = hasHeader() ? 1 : 0;
        return headerCount + (int) mFilteredCities.size();
    }

    void* getItem(int position) const override {
        return (void*) &getCity(position);
    }

    long getItemId(int position) const override {
        return position;
    }

    int getViewTypeCount() const override {
        return 2;
    }

    int getItemViewType(int position) const override {
        return (hasHeader() && position == 0) ? VIEW_TYPE_SELECTED_CITIES_HEADER : VIEW_TYPE_CITY;
    }

    View* getView(int position, View* convertView, ViewGroup* parent) override {
        const int itemViewType = getItemViewType(position);
        if (itemViewType == VIEW_TYPE_SELECTED_CITIES_HEADER) {
            return convertView != nullptr ? convertView
                    : mInflater->inflate(R::layout::city_list_header, parent, false);
        }

        const data::City& city = getCity(position);
        const TimeZone& timeZone = city.timeZone;

        // Inflate a new view if necessary.
        if (convertView == nullptr) {
            convertView = mInflater->inflate(R::layout::city_list_item, parent, false);
            CityItemHolder* holder = new CityItemHolder();
            holder->index = (TextView*) convertView->findViewById(R::id::index);
            holder->name = (TextView*) convertView->findViewById(R::id::city_name);
            holder->time = (TextView*) convertView->findViewById(R::id::city_time);
            holder->selected = (CheckBox*) convertView->findViewById(R::id::city_onoff);
            convertView->setTag(holder);
            mItemHolders.push_back(holder);
        }

        // Bind data into the child views.
        CityItemHolder* holder = (CityItemHolder*) convertView->getTag();
        holder->city = std::make_unique<data::City>(city);
        holder->selected->setTag((void*) holder->city.get());
        holder->selected->setChecked(isSelected(city));
        holder->selected->setContentDescription(city.name);
        holder->selected->setOnCheckedChangeListener([this](CompoundButton& b, bool isChecked) {
            onCheckedChanged(b, isChecked);
        });
        holder->name->setText(city.name);
        holder->time->setText(getTimeString(timeZone));

        const bool showIndex = getShowIndex(position);
        holder->index->setVisibility(showIndex ? View::VISIBLE : View::INVISIBLE);
        if (showIndex) {
            if (data::DataModel::getDataModel().getCitySort() == data::CitySort::NAME) {
                holder->index->setText(city.indexString);
                holder->index->setTextSize(TypedValue::COMPLEX_UNIT_SP, 24.0f);
            } else {
                holder->index->setText(Utils::getGMTHourOffset(timeZone.getRawOffset(), false));
                holder->index->setTextSize(TypedValue::COMPLEX_UNIT_SP, 14.0f);
            }
        }

        // Skip checkbox and other animations.
        convertView->jumpDrawablesToCurrentState();
        convertView->setOnClickListener([this](View& v) { onClick(v); });
        return convertView;
    }

    void onCheckedChanged(CompoundButton& buttonView, bool isChecked) {
        const data::City* cityPtr = (const data::City*) buttonView.getTag();
        if (cityPtr == nullptr) return;
        data::City city = *cityPtr;
        if (isChecked) {
            if (!isSelected(city)) mUserSelectedCities.push_back(city);
            buttonView.announceForAccessibility(
                    mContext->getResources().getString(R::string::city_checked, {city.name}));
        } else {
            removeSelection(city);
            buttonView.announceForAccessibility(
                    mContext->getResources().getString(R::string::city_unchecked, {city.name}));
        }
    }

    void onClick(View& v) {
        CheckBox* b = (CheckBox*) v.findViewById(R::id::city_onoff);
        b->setChecked(!b->isChecked());
    }

    /** Rebuilds all internal data structures from scratch. */
    void refresh() {
        // Update the 12/24 hour mode.
        mIs24HoursMode = data::DataModel::getDataModel().is24HourFormat();

        // Refresh the user selections.
        const std::vector<data::City>& selected =
                data::DataModel::getDataModel().getSelectedCities();
        mUserSelectedCities = selected;
        mOriginalUserSelectionCount = (int) selected.size();

        // Recompute filtered cities (last active query).
        filter(mQueryText);
    }

    /** The active search text (empty = full browsable list). */
    std::string mQueryText;

    /** Filter the cities using the given queryText. */
    void filter(const std::string& queryText) {
        mQueryText = queryText;
        std::string query = data::City::removeSpecialCharacters(toUpperCase(queryText));

        // Compute the filtered list of cities.
        if (query.empty()) {
            mFilteredCities = data::DataModel::getDataModel().getAllCities();
        } else {
            mFilteredCities.clear();
            for (const data::City& city : data::DataModel::getDataModel().getUnselectedCities()) {
                if (city.matches(query)) {
                    mFilteredCities.push_back(city);
                }
            }
        }

        // Swap in the filtered list of cities and notify of the data change.
        notifyDataSetChanged();
    }

    bool isFiltering() const {
        return !trim(mQueryText).empty();
    }

    /** Toggle a city's selected state (the ACTV pick action). */
    void toggleSelection(const data::City& city) {
        if (!isSelected(city)) {
            mUserSelectedCities.push_back(city);
        } else {
            removeSelection(city);
        }
    }

    const std::vector<data::City>& getSelectedCities() const {
        return mUserSelectedCities;
    }

private:
    bool hasHeader() const {
        return !isFiltering() && mOriginalUserSelectionCount > 0;
    }

    /** @return the City at the given list position (header-aware). */
    const data::City& getCity(int position) const {
        return mFilteredCities[hasHeader() ? position - 1 : position];
    }

    data::CitySort getCitySort() const {
        return data::DataModel::getDataModel().getCitySort();
    }

    bool isSelected(const data::City& city) const {
        for (const data::City& c : mUserSelectedCities) {
            if (c.id == city.id) return true;
        }
        return false;
    }

    void removeSelection(const data::City& city) {
        for (auto it = mUserSelectedCities.begin(); it != mUserSelectedCities.end(); ++it) {
            if (it->id == city.id) {
                mUserSelectedCities.erase(it);
                return;
            }
        }
    }

    std::string getTimeString(const TimeZone& timeZone) {
        mCalendar->setTimeZone(*cdroid::TimeZone::getTimeZone(timeZone.getID()));
        const int hour = mCalendar->get(Calendar::HOUR_OF_DAY);
        const int minute = mCalendar->get(Calendar::MINUTE);
        char buf[32];
        if (mIs24HoursMode) {
            snprintf(buf, sizeof(buf), "%02d:%02d", hour, minute);
        } else {
            const int hour12 = hour % 12;
            snprintf(buf, sizeof(buf), "%d:%02d %s", hour12 == 0 ? 12 : hour12, minute,
                     hour < 12 ? "AM" : "PM");
        }
        return buf;
    }

    bool getShowIndex(int position) const {
        // Indexes are never displayed on filtered cities.
        if (isFiltering()) {
            return false;
        }

        if (hasHeader()) {
            // None of the original user selections should show their index.
            if (position <= mOriginalUserSelectionCount) {
                return false;
            }

            // The first item after the original user selections must always show its index.
            if (position == mOriginalUserSelectionCount + 1) {
                return true;
            }
        } else {
            // None of the original user selections should show their index.
            if (position < mOriginalUserSelectionCount) {
                return false;
            }

            // The first item after the original user selections must always show its index.
            if (position == mOriginalUserSelectionCount) {
                return true;
            }
        }

        // Otherwise compare the city with its predecessor to test if it is a header.
        const data::City& priorCity = getCity(position - 1);
        const data::City& city = getCity(position);
        auto comparator = data::DataModel::getDataModel().getCityIndexComparator();
        return comparator(priorCity, city) != 0;
    }

    static std::string toUpperCase(const std::string& s) {
        std::string out = s;
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
            return (char) std::toupper(c);
        });
        return out;
    }

    static std::string trim(const std::string& s) {
        const size_t b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return std::string();
        const size_t e = s.find_last_not_of(" \t\r\n");
        return s.substr(b, e - b + 1);
    }
};

//
// SortOrderMenuItemController
//

namespace {
/** Toggles NAME <-> UTC_OFFSET and refreshes the adapter. */
class SortOrderMenuItemController : public actionbarmenu::MenuItemController {
private:
    CitySelectionActivity* mActivity;

public:
    explicit SortOrderMenuItemController(CitySelectionActivity* activity) : mActivity(activity) {}

    int getId() const override { return R::id::menu_item_sort; }

    void onCreateOptionsItem(Menu& menu) override {
        menu.add(Menu::NONE, R::id::menu_item_sort, Menu::NONE,
                 mActivity->getResources().getString(R::string::menu_item_sort_by_gmt_offset))
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
    }

    void onPrepareOptionsItem(MenuItem& item) override {
        item.setTitle(mActivity->getResources().getString(
                data::DataModel::getDataModel().getCitySort() == data::CitySort::NAME
                        ? R::string::menu_item_sort_by_gmt_offset
                        : R::string::menu_item_sort_by_name));
    }

    bool onOptionsItemSelected(MenuItem& item) override {
        // Save the new sort order.
        data::DataModel::getDataModel().toggleCitySort();

        // Honor the new sort order in the adapter (section headers recomputed inside).
        mActivity->onSortOrderChanged();
        return true;
    }
};
} // namespace

//
// CitySelectionActivity
//

CitySelectionActivity::CitySelectionActivity() : Window(0, 0, -1, -1) {
}

CitySelectionActivity::~CitySelectionActivity() {
    // This activity IS the Window: the base dtor tears the view tree down
    // AFTER this body — detach both adapter views first (adapters provably
    // alive), or the ListView / AutoCompleteTextView teardown walks freed
    // adapters (adapter-outlives-views contract; the popup's observer
    // unregister faults loudly through a freed one).
    if (mCitiesList != nullptr) mCitiesList->setAdapter(nullptr);
    if (mCitySearch != nullptr) mCitySearch->setAdapter(nullptr);
    delete mCitiesAdapter;
    delete mCitySuggestions;
    delete mDropShadowController;
}

void CitySelectionActivity::onCreate(Bundle* savedInstanceState) {
    Window::onCreate(savedInstanceState);

    View* content = LayoutInflater::from(getContext())
            ->inflate(R::layout::cities_activity, nullptr, false);
    // Opaque base layer: without one, SRC_OVER smears whatever was under the window.
    Utils::setDefaultBackground(content);
    addView(content);

    // DELIBERATE DEVIATION (upstream: menu SearchView filtering the list):
    // an AutoCompleteTextView above the list. Candidates appear under the
    // typing point with the same City.matches semantics; picking one toggles
    // its selection; an empty query keeps the full browsable list (upstream
    // behavior intact). The SearchMenuItemController stays for the other
    // screens; this screen no longer hosts a search menu item.
    mCitiesAdapter = new CityAdapter(getContext());
    mOptionsMenuManager.addMenuItemController(
            {new actionbarmenu::NavUpMenuItemController(this),
             new SortOrderMenuItemController(this),
             new actionbarmenu::SettingsMenuItemController(this)});
    mCitiesList = (ListView*) findViewById(R::id::cities_list);
    mCitiesList->setAdapter(mCitiesAdapter);

    mCitySearch = (AutoCompleteTextView*) findViewById(R::id::city_search);
    mCitySuggestions = new CitySuggestionAdapter(getContext(),
            cdroid::internal::R::layout::simple_dropdown_item_1line, 0);
    mCitySuggestions->setUnselectedCities(
            data::DataModel::getDataModel().getUnselectedCities());
    mCitySearch->setAdapter(mCitySuggestions);
    mCitySearch->setOnItemClickListener([this](AdapterView& parent, View& view,
                int position, long id) {
        const data::City* city = mCitySuggestions->cityAt(position);
        if (city == nullptr) return;
        mCitiesAdapter->toggleSelection(*city);
        mCitySearch->setText("");
        updateFastScrolling();
    });
    // Text changes still drive the full-list filtering (upstream path), so
    // the browsable list narrows as you type even with the popup closed.
    TextWatcher textDrivesList;
    textDrivesList.onTextChanged =
            [this](CharSequence& s, int, int, int) {
                mCitiesAdapter->filter(std::string(s));
                updateFastScrolling();
            };
    mCitySearch->addTextChangedListener(textDrivesList);

    updateFastScrolling();
}

void CitySelectionActivity::onResume() {
    Window::onResume();

    // Recompute the contents of the adapter before displaying on screen.
    mCitiesAdapter->refresh();
    if (mCitySuggestions != nullptr) {
        mCitySuggestions->setUnselectedCities(
                data::DataModel::getDataModel().getUnselectedCities());
    }

    mDropShadowController = new DropShadowController(*findViewById(R::id::drop_shadow),
            uidata::UiDataModel::getUiDataModel(), *mCitiesList);
}

void CitySelectionActivity::onPause() {
    Window::onPause();

    // Same discipline as the other three owners (deskclock/settings/ringtone):
    // stop unregisters the UiDataModel tab-scroll listener (it captures this),
    // and the delete pairs with onResume's fresh controller — leaving the
    // pointer alive made the next resume overwrite-leak the whole controller.
    // Null-guarded like the siblings: WindowManager has three pause dispatch
    // sites (two posted) and a historical double-dispatch record.
    if (mDropShadowController != nullptr) {
        mDropShadowController->stop();
        delete mDropShadowController;
        mDropShadowController = nullptr;
    }

    // Save the selected cities.
    data::DataModel::getDataModel().setSelectedCities(mCitiesAdapter->getSelectedCities());
}

bool CitySelectionActivity::onCreateOptionsMenu(Menu& menu) {
    mOptionsMenuManager.onCreateOptionsMenu(menu);
    return true;
}

bool CitySelectionActivity::onPrepareOptionsMenu(Menu& menu) {
    mOptionsMenuManager.onPrepareOptionsMenu(menu);
    return true;
}

bool CitySelectionActivity::onOptionsItemSelected(MenuItem& item) {
    return mOptionsMenuManager.onOptionsItemSelected(item) ||
           Window::onOptionsItemSelected(item);
}

void CitySelectionActivity::updateFastScrolling() {
    const bool enabled = !mCitiesAdapter->isFiltering();
    mCitiesList->setFastScrollAlwaysVisible(enabled);
    mCitiesList->setFastScrollEnabled(enabled);
}

void CitySelectionActivity::onSortOrderChanged() {
    // Upstream also clears section headers here; the adapter's filter recomputes them.
    mCitiesAdapter->filter(mCitySearch != nullptr ? std::string(mCitySearch->getText())
                                                   : std::string());
}

} // namespace worldclock
} // namespace deskclock

// Registered under the bare class name ClockFragment's Intent ComponentName carries
// (REGISTER_ACTIVITY would stringify the qualified name).
static const int _cdroid_act_reg_cityselection =
    (::cdroid::ActivityFactory::registerActivity("CitySelectionActivity",
        []() -> ::cdroid::Window* {
            ::cdroid::Window* w = new ::cdroid::deskclock::worldclock::CitySelectionActivity();
            w->setActivityName("CitySelectionActivity");
            return w;
        }), 0);

} // namespace cdroid
