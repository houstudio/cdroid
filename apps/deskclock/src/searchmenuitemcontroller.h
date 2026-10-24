#ifndef __DESKCLOCK_SEARCHMENUITEMCONTROLLER_H__
#define __DESKCLOCK_SEARCHMENUITEMCONTROLLER_H__
/*********************************************************************************
 * Port of com.android.deskclock.actionbarmenu.SearchMenuItemController.kt
 * (android-12 tree: packages/apps/DeskClock) and NavUpMenuItemController.
 * The action view is a cdroid SearchView (ported 2026-10): the host's
 * query listener passes through, the search plate tracks its open/closed
 * mode, and the live query stays readable for the adapter's re-filtering.
 *
 * SEAM: upstream restores the query/search-mode across recreation from a
 * Bundle; the cdroid Bundle carries only parcelable/bundle values (no
 * primitive put/get), so save/restore is not wired - same seam note as the
 * activity, which has no onSaveInstanceState hook either.
 *********************************************************************************/
#include <string>

#include <widget/cdwindow.h>
#include <widget/searchview.h>

#include <actionbarmenu.h>

namespace cdroid {
namespace deskclock {
namespace actionbarmenu {

class SearchMenuItemController : public MenuItemController {
public:
    /** androidx SearchView.OnQueryTextListener (upstream CitySelection uses change only). */
    typedef std::function<bool(const std::string&)> OnQueryTextChange;

private:
    int mId;
    Context* mContext;
    std::string mQueryText;
    OnQueryTextChange mOnQueryTextChange;
    SearchView* mSearchView = nullptr;
    /** Upstream mSearchMode: true while the search plate is open (search-click set, close cleared). */
    bool mSearchMode = false;

public:
    SearchMenuItemController(Context* context, const OnQueryTextChange& onQueryTextChange);
    ~SearchMenuItemController() override = default;

    int getId() const override { return mId; }
    void onCreateOptionsItem(Menu& menu) override;
    void onPrepareOptionsItem(MenuItem& item) override;
    bool onOptionsItemSelected(MenuItem& item) override;

    const std::string& getQueryText() const { return mQueryText; }
};

/** Sets home-as-up; the Window folds the home click into onNavigateUp. */
class NavUpMenuItemController : public MenuItemController {
private:
    Window* mActivity;

public:
    explicit NavUpMenuItemController(Window* activity) : mActivity(activity) {}

    int getId() const override { return 0; /* android.R.id.home, folded by the Window */ }
    void onCreateOptionsItem(Menu& menu) override;
    void onPrepareOptionsItem(MenuItem& item) override;
    bool onOptionsItemSelected(MenuItem& item) override { return false; }
};

} // namespace actionbarmenu
} // namespace deskclock
} // namespace cdroid

#endif // __DESKCLOCK_SEARCHMENUITEMCONTROLLER_H__
