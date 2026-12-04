#include <searchmenuitemcontroller.h>

#include <R.h>
#include <widget/internal_R.h>

#include <widget/actionbar.h>
#include <menu/menu.h>

using namespace ::deskclock;

namespace cdroid {
namespace deskclock {
namespace actionbarmenu {

SearchMenuItemController::SearchMenuItemController(Context* context,
                                                   const OnQueryTextChange& onQueryTextChange)
    : mId(R::id::menu_item_search), mContext(context),
      mOnQueryTextChange(onQueryTextChange) {
}

void SearchMenuItemController::onCreateOptionsItem(Menu& menu) {
    /* SearchMenuItemController.kt:55-69, in order. */
    mSearchView = new SearchView(mContext);
    mSearchView->setImeOptions(0x01000000 /* EditorInfo.IME_FLAG_NO_EXTRACT_UI */);
    mSearchView->setInputType(0x0001 /* InputType.TYPE_CLASS_TEXT */
            | 0x00002000 /* InputType.TYPE_TEXT_FLAG_CAP_WORDS */);
    mSearchView->setQuery(mQueryText, false);

    /* SearchModeChangeListener: the plate opens -> searching; closes ->
       default (not consumed) collapse. */
    View::OnClickListener searchClick = [this](View&) { mSearchMode = true; };
    mSearchView->setOnSearchClickListener(searchClick);
    SearchView::OnCloseListener close;
    close.onClose = [this]() { mSearchMode = false; return false; };
    mSearchView->setOnCloseListener(close);

    /* Upstream passes the host listener straight through; our port carries a
       single change-callback (upstream CitySelection's submit returns false). */
    SearchView::OnQueryTextListener listener;
    listener.onQueryTextSubmit = [](const std::string&) { return false; };
    listener.onQueryTextChange = [this](const std::string& query) {
        mQueryText = query;
        return mOnQueryTextChange ? mOnQueryTextChange(query) : false;
    };
    mSearchView->setOnQueryTextListener(listener);

    MenuItem* item = menu.add(Menu::NONE, mId, Menu::FIRST,
            mContext->getString(cdroid::internal::R::string::search_go));
    item->setActionView(mSearchView);
    item->setShowAsAction(MenuItem::SHOW_AS_ACTION_IF_ROOM);

    /* Upstream re-opens the expanded search plate here when the saved
       mSearchMode is true; no saved state rides the cdroid Bundle yet (see
       the header seam note). */
}

void SearchMenuItemController::onPrepareOptionsItem(MenuItem& /*item*/) {
}

bool SearchMenuItemController::onOptionsItemSelected(MenuItem& /*item*/) {
    /* Handled by the search view itself. */
    return false;
}

void NavUpMenuItemController::onCreateOptionsItem(Menu& /*menu*/) {
    ActionBar* actionBar = mActivity->getActionBar();
    if (actionBar != nullptr) {
        actionBar->setDisplayOptions(ActionBar::DISPLAY_HOME_AS_UP,
                                     ActionBar::DISPLAY_HOME_AS_UP | ActionBar::DISPLAY_SHOW_TITLE);
    }
}

void NavUpMenuItemController::onPrepareOptionsItem(MenuItem& /*item*/) {
}

} // namespace actionbarmenu
} // namespace deskclock
} // namespace cdroid
