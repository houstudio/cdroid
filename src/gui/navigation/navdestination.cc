/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <content/typedarray.h>
#include <navigation/navdestination.h>
#include <widgetEx/widgetex_styleable.h>
#include <navigation/navaction.h>
#include <navigation/navgraph.h>
#include <navigation/navigator.h>
#include <navigation/navdeeplink.h>
#include <navigation/navdeeplinkrequest.h>
#include <navigation/navargument.h>
#include <porting/cdlog.h>
#include <algorithm>
#include <stdexcept>
namespace cdroid{

std::string NavDestination::getDisplayName(Context* context, int id) {
    return "";
}

NavDestination::NavDestination(Navigator* navigator) {
    mNavigator = navigator;
}

NavDestination::NavDestination(const std::string& navigatorName) {
    mNavigator = nullptr;
    mNavigatorName = navigatorName;
}

NavDestination::~NavDestination(){
    // Owns its deep links, actions and arguments (added via addDeepLink / putAction / addArgument).
    for(NavDeepLink* dl : mDeepLinks) delete dl;
    for(int i = 0; i < mActions.size(); i++) delete mActions.valueAt(i);
    for(auto& kv : mArguments) delete kv.second;
}

void NavDestination::addArgument(const std::string& name, NavArgument* argument) {
    // androidx GCs the replaced NavArgument; CDROID owns its arguments — free the old one
    // (a duplicate <argument name> used to leak the previous instance).
    auto it = mArguments.find(name);
    if(it != mArguments.end() && it->second != argument) delete it->second;
    mArguments[name] = argument;
}

void NavDestination::removeArgument(const std::string& name) {
    mArguments.erase(name);
}

void NavDestination::onInflate(Context* context, const AttributeSet& attrs) {
    // androidx reads R.styleable.NavDestination (android:id/label framework,
    // route is a 0x02 navigation attr).
    namespace ns = internal::R::styleable;
    auto ta = context->obtainStyledAttributes(attrs, ns::NavDestination);
    setId(ta->getResourceId(ns::NavDestination_id, 0));
    setLabel(ta->getString(ns::NavDestination_label));   // cold utf8-stored chain
    const std::string route = ta->getString(ns::NavDestination_route);
    if(!route.empty()) setRoute(route);
}

void NavDestination::setParent(NavGraph* parent) {
    mParent = parent;
}

NavGraph* NavDestination::getParent() {
    return mParent;
}

int NavDestination::getId() const{
    return mId;
}

void NavDestination::setId(int id) {
    mId = id;
}

/* Java String.hashCode (h = 31*h + c) — androidx derives destination ids with it. */
static int javaStringHash(const std::string& s) {
    int h = 0;
    for (unsigned char c : s) h = 31 * h + static_cast<int>(c);
    return h;
}

/* androidx NavDestinationImpl route setter (:52-71): a destination with a route gets its
 * id SYNTHESIZED from the route (id = route.hashCode()). That synthesis matters because
 * NavGraph's node table is id-keyed (SparseArray) and findNode walks those nodes —
 * without a derived id every route-only destination sits on id 0 and they clobber each
 * other in the table (the gui_test NavController family regressions, 2026-10-07:
 * three route-only destinations collapsed to one surviving node).
 * Deviation, deliberate: an id that was already set explicitly (XML android:id graphs)
 * is kept — androidx's setter clobbers it, but id-based graphs (navdemo) predate this
 * and renumbering them would touch saved-state semantics for no gain. An empty route
 * (the port's "no route") leaves the id alone instead of zeroing it, same reason. */
void NavDestination::setRoute(const std::string& route) {
    mRoute = route;
    if (!route.empty() && mId == 0) {
        mId = javaStringHash(route);
    }
}

void NavDestination::setLabel(const std::string&label) {
    mLabel = label;
}

const std::string NavDestination::getLabel() const{
    return mLabel;
}

Navigator& NavDestination::getNavigator() {
    return *mNavigator;
}

/*@NonNull*/ Bundle NavDestination::getDefaultArguments() {
    return mDefaultArgs;
}

void NavDestination::setDefaultArguments(Bundle& args) {
    mDefaultArgs = args;
}

void NavDestination::addDefaultArguments(Bundle& args) {
    //getDefaultArguments().putAll(args);
}

void NavDestination::addDeepLink(const std::string& uriPattern) {
    addDeepLink(new NavDeepLink(uriPattern, std::string(), std::string()));
}

void NavDestination::addDeepLink(NavDeepLink* link) {
    // androidx addDeepLink(NavDeepLink) (NavDestinationImpl.kt:84-93): reject a deep link whose
    // pattern omits a REQUIRED argument (non-nullable, no default) at add time.
    std::string missing;
    for(const auto& kv : mArguments){
        const NavArgument* argument = kv.second;
        if(!argument || argument->isNullable() || argument->isDefaultValuePresent()) continue;
        const std::vector<std::string>& names = link->getArgumentNames();
        if(std::find(names.begin(), names.end(), kv.first) == names.end()){
            if(!missing.empty()) missing += ", ";
            missing += kv.first;
        }
    }
    if(!missing.empty()){
        const std::string pattern = link->getUriPattern().empty()
                ? (link->getAction().empty() ? link->getMimeType() : link->getAction()) : link->getUriPattern();
        delete link;
        throw std::invalid_argument("Deep link " + pattern + " can't be used to open destination "
                + getRoute() + ".\nFollowing required arguments are missing: [" + missing + "]");
    }
    mDeepLinks.push_back(link);
}

std::pair<NavDestination*, Bundle*>* NavDestination::matchDeepLink(/*@NonNull Uri*/const std::string& uri) {
    if (mDeepLinks.empty()){// == nullptr) {
        return nullptr;
    }
    // androidx keeps the BEST match across all deep links (NavDestinationImpl.kt:113-152,
    // DeepLinkMatch.compareTo NavDestination.android.kt:59-93): prefer exact links, then more
    // matching path segments, then more matching arguments. The old loop returned the FIRST
    // match. Action/mimeType keys do not apply to the plain-uri form.
    NavDeepLink* best = nullptr;
    Bundle* bestArgs = nullptr;
    for (NavDeepLink* deepLink : mDeepLinks) {
        // androidx NavDestinationImpl.matchDeepLink: getMatchingArguments(uri, arguments) —
        // the destination's <argument> types drive extraction, so {id} declared as integer
        // lands as getInt (the untyped form put strings and broke typed consumers).
        Bundle* matchingArguments = deepLink->getMatchingArguments(uri, mArguments);
        if (matchingArguments == nullptr) continue;
        if(best == nullptr
                || (deepLink->isExactDeepLink() && !best->isExactDeepLink())
                || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                    && deepLink->getStaticPathSegmentCount() > best->getStaticPathSegmentCount())
                || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                    && deepLink->getStaticPathSegmentCount() == best->getStaticPathSegmentCount()
                    && deepLink->getArgumentNames().size() > best->getArgumentNames().size())){
            delete bestArgs;
            best = deepLink;
            bestArgs = matchingArguments;
        }else{
            delete matchingArguments;
        }
    }
    if(best == nullptr) return nullptr;
    return new std::pair<NavDestination*, Bundle*>{this, bestArgs};
}

std::pair<NavDestination*, Bundle*>* NavDestination::matchDeepLink(NavDeepLinkRequest* request){
    // androidx NavDestinationImpl.matchDeepLink(navDeepLinkRequest) (:113-152): filter links by
    // matches(request), then keep the best by the DeepLinkMatch ordering. A link matches with NO
    // arguments when its action/mime hit and every required argument is satisfiable from the
    // link's placeholders (androidx hasRequiredArguments).
    if(request == nullptr || mDeepLinks.empty()) return nullptr;
    const std::string& uri = request->getUri();
    const std::string& action = request->getAction();
    const std::string& mimeType = request->getMimeType();
    NavDeepLink* best = nullptr;
    Bundle* bestArgs = nullptr;
    int bestAction = 0;
    int bestMimeLevel = -1;
    for(NavDeepLink* deepLink : mDeepLinks){
        if(!deepLink->matchesRequest(uri, action, mimeType)) continue;
        Bundle* matchingArguments = uri.empty() ? nullptr
                : deepLink->getMatchingArguments(uri, mArguments);
        const bool matchingAction = !action.empty() && action == deepLink->getAction();
        const int mimeTypeMatchLevel = mimeType.empty() ? -1 : deepLink->getMimeTypeMatchRating(mimeType);
        const bool hasRequiredArguments = [&]{
            for(const auto& kv : mArguments){
                const NavArgument* argument = kv.second;
                if(!argument || argument->isNullable() || argument->isDefaultValuePresent()) continue;
                const std::vector<std::string>& names = deepLink->getArgumentNames();
                if(std::find(names.begin(), names.end(), kv.first) == names.end()) return false;
            }
            return true;
        }();
        if(matchingArguments == nullptr && !((matchingAction || mimeTypeMatchLevel > -1) && hasRequiredArguments)){
            delete matchingArguments;
            continue;
        }
        const bool better = best == nullptr
            || (deepLink->isExactDeepLink() && !best->isExactDeepLink())
            || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                && deepLink->getStaticPathSegmentCount() > best->getStaticPathSegmentCount())
            || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                && deepLink->getStaticPathSegmentCount() == best->getStaticPathSegmentCount()
                && ((matchingArguments != nullptr) > (bestArgs != nullptr)))
            || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                && deepLink->getStaticPathSegmentCount() == best->getStaticPathSegmentCount()
                && ((matchingArguments != nullptr) == (bestArgs != nullptr))
                && (matchingAction > bestAction))
            || (deepLink->isExactDeepLink() == best->isExactDeepLink()
                && deepLink->getStaticPathSegmentCount() == best->getStaticPathSegmentCount()
                && ((matchingArguments != nullptr) == (bestArgs != nullptr))
                && matchingAction == bestAction
                && mimeTypeMatchLevel > bestMimeLevel);
        if(better){
            delete bestArgs;
            best = deepLink;
            bestArgs = matchingArguments;
            bestAction = matchingAction ? 1 : 0;
            bestMimeLevel = mimeTypeMatchLevel;
        }else{
            delete matchingArguments;
        }
    }
    if(best == nullptr) return nullptr;
    return new std::pair<NavDestination*, Bundle*>{this, bestArgs};
}

bool NavDestination::matchRoute(const std::string& route) const {
    if(mRoute.empty()) return false;
    if(mRoute == route) return true; // exact match covers no-argument routes
    if(mRoute.find('{') == std::string::npos) return false; // no placeholder -> cannot match
    NavDeepLink dl(mRoute); // reuse the {arg} -> regex machinery from NavDeepLink
    return dl.matches(route);
}

bool NavDestination::hasDeepLink(const std::string& uri){
    std::pair<NavDestination*, Bundle*>* match = matchDeepLink(uri);
    if(match == nullptr) return false;
    delete match->second;
    delete match;
    return true;
}

bool NavDestination::hasDeepLink(NavDeepLinkRequest* request){
    // androidx hasDeepLink(request) = matchDeepLink(request) != null (NavDestination.android.kt:173).
    std::pair<NavDestination*, Bundle*>* match = matchDeepLink(request);
    if(match == nullptr) return false;
    delete match->second;
    delete match;
    return true;
}

std::vector<NavDestination*> NavDestination::hierarchy(){
    std::vector<NavDestination*> chain;
    NavDestination* current = this;
    while(current){
        chain.push_back(current);
        current = current->getParent(); // NavGraph* -> NavDestination*
    }
    return chain; // { this, parent, ..., root }
}

std::vector<int> NavDestination::buildDeepLinkIds(NavDestination* previousDestination) {
    // androidx NavDestination.android.kt:201-225: build the hierarchy from the root (or from the
    // previous destination's common ancestor) down to this destination. The sibling short-circuit
    // stops at the first destination the previous destination's parent can resolve — synthetic
    // deep links between siblings then produce only the sibling's id, not the whole chain.
    std::vector<NavDestination*> hierarchy;
    NavDestination* current = this;
    do {
        NavGraph* parent = current->getParent();
        if (previousDestination && previousDestination->getParent()
                && previousDestination->getParent()->findNode(current->getId()) == current) {
            hierarchy.insert(hierarchy.begin(), current);
            break;
        }
        if (parent == nullptr || parent->getStartDestination() != current->getId()) {
            hierarchy.insert(hierarchy.begin(),current);//addFirst(current);
        }
        if (parent == previousDestination) {
            break;
        }
        current = parent;
    } while (current != nullptr);
    std::vector<int>deepLinkIds;
    for (NavDestination* destination : hierarchy) {
        deepLinkIds.push_back(destination->getId());
    }
    return deepLinkIds;
}


NavAction* NavDestination::getAction(int id) {
    NavAction* destination = mActions.size()==0 ? nullptr : mActions.get(id);
    // Search the parent for the given action if it is not found in this destination
    return destination != nullptr ? destination
            : getParent() != nullptr ? getParent()->getAction(id) : nullptr;
}

void NavDestination::putAction(int actionId, int destId) {
    putAction(actionId, new NavAction(destId));
}

void NavDestination::putAction(int actionId, NavAction* action) {
    // androidx putAction (NavDestination.android.kt:272-282): terminal destinations (e.g.
    // ActivityNavigator.Destination overrides supportsActions() to false) reject actions with
    // UnsupportedOperationException; the id-0 require is an IllegalArgumentException.
    if (!supportsActions()) {
        throw std::runtime_error("Cannot add action to a destination that does not support actions,"
                " indicating that it is a terminal destination in your navigation graph and"
                " will never trigger actions.");
    }
    if (actionId == 0) {
        throw std::invalid_argument("Cannot have an action with actionId 0");
    }
    // SparseArray::put drops the previous pointer — free it (androidx relies on GC).
    NavAction* old = mActions.get(actionId);
    if (old != nullptr && old != action) delete old;
    mActions.put(actionId, action);
}

void NavDestination::removeAction(int actionId) {
    if (mActions.size() == 0) {
        return;
    }
    NavAction* old = mActions.get(actionId);
    mActions.remove(actionId);
    delete old; // androidx relies on GC; CDROID owns its actions.
}

void NavDestination::navigate(/*@Nullable*/ Bundle* args, /*@Nullable*/ NavOptions* navOptions) {
    LOGD("NavDestination.navigate route='%s' mNavigator=%p navigatorName='%s'",
         getRoute().c_str(), mNavigator, getNavigatorName().c_str());
    mNavigator->navigate(this, args, navOptions);
}

Bundle* NavDestination::addInDefaultArgs(Bundle* args){
    // androidx NavDestinationImpl.addInDefaultArgs (:189-211): defaults live in the ARGUMENTS
    // map — each NavArgument carries its own default payload — and are merged only for keys the
    // caller did not provide. The old mDefaultArgs bundle was never populated anywhere, so
    // <argument android:defaultValue> never reached navigation args.
    Bundle* result = args;
    for(const auto& kv : mArguments){
        NavArgument* argument = kv.second;
        if(!argument || !argument->isDefaultValuePresent()) continue;
        if(result == nullptr) result = new Bundle();
        if(!result->containsKey(kv.first)) argument->putDefaultValue(kv.first, *result);
    }
    return result;
}

Bundle* NavDestination::matchRouteArgs(const std::string& route) const{
    // Extract path-param arguments from a filled route (e.g. "detail/42" vs pattern "detail/{id}").
    // Returns nullptr if this destination's route has no {param} placeholders.
    if(mRoute.empty() || mRoute.find('{') == std::string::npos) return nullptr;
    NavDeepLink link(mRoute);
    return link.getMatchingArguments(route);
}
}/*endof namespace*/
