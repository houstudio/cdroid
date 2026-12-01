#include <app/searchableinfo.h>
#include <content/componentname.h>

namespace cdroid{

SearchableInfo::SearchableInfo(ComponentName* searchActivity)
    : mSearchActivity(searchActivity) {
}

SearchableInfo::~SearchableInfo() = default;   /* search activity is borrowed */

const SearchableInfo::ActionKeyInfo* SearchableInfo::findActionKey(int /*keyCode*/)const{
    /* TODO(search): action-key metadata is not parsed — no key ever matches. */
    return nullptr;
}

ComponentName* SearchableInfo::getSearchActivity()const{
    return mSearchActivity;
}

}/*endof namespace*/
