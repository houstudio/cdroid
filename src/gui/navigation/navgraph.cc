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
#include <navigation/navgraph.h>
#include <content/typedarray.h>
#include <widgetEx/widgetex_styleable.h>
#include <navigation/navgraphnavigator.h>
#include <navigation/navdeeplink.h>
#include <navigation/navdeeplinkrequest.h>
#include <navigation/navigatorprovider.h>
namespace cdroid{

NavGraph::NavGraph(/*@NonNull*/ NavigatorProvider* navigatorProvider)
    :NavGraph((NavGraphNavigator*)navigatorProvider->getNavigator("navigation")) {
}

/**
 * Construct a new NavGraph. This NavGraph is not valid until you
 * {@link #addDestination(NavDestination) add a destination} and
 * {@link #setStartDestination(int) set the starting destination}.
 *
 * @param navGraphNavigator The {@link NavGraphNavigator} which this destination
 *                          will be associated with. Generally retrieved via a
 *                          {@link NavController}'s
 *                          {@link NavigatorProvider#getNavigator(Class)} method.
 */
NavGraph::NavGraph(/*@NonNull*/ NavGraphNavigator* navGraphNavigator)
   :NavDestination(navGraphNavigator){
}

NavGraph::~NavGraph(){
    // Owns every NavDestination in mNodes (added via addDestination). Delete each; a child that is
    // itself a NavGraph recurses through its own ~NavGraph via NavDestination's virtual dtor.
    for(int i = 0; i < mNodes.size(); i++) delete mNodes.valueAt(i);
    mNodes.clear();
}

void NavGraph::onInflate(Context* context, const AttributeSet& attrs){
    NavDestination::onInflate(context, attrs);
    // androidx reads R.styleable.NavGraph: startDestination is a route string
    // or a destination-id reference (0x02 navigation attr).
    namespace ns = internal::R::styleable;
    auto ta = context->obtainStyledAttributes(attrs, ns::NavGraph);
    const std::string startRoute = ta->getString(ns::NavGraph_startDestination);
    if(!startRoute.empty()) setStartDestination(startRoute);
    else setStartDestination(ta->getResourceId(ns::NavGraph_startDestination, 0));
}

std::pair<NavDestination*, Bundle*>* NavGraph::matchDeepLink(NavDeepLinkRequest* request) {
    // Same comprehensive best-match as the uri form, over the request matcher (action/mime
    // aware). Each candidate destination already applied the full DeepLinkMatch ordering
    // internally; the cross-destination compare re-derives each winner's ordering keys.
    if(request == nullptr) return nullptr;
    const std::string& uri = request->getUri();
    const std::string& action = request->getAction();
    const std::string& mimeType = request->getMimeType();
    // Winning-link score: exact > path segments > action hit > mime rating (androidx
    // DeepLinkMatch.compareTo order, packed lexicographically).
    auto score = [&](NavDestination* dest)->int{
        int bestScore = -1;
        for(NavDeepLink* dl : dest->getDeepLinks()){
            if(!dl->matchesRequest(uri, action, mimeType)) continue;
            int s = dl->isExactDeepLink() ? 1 : 0;
            s = (s << 8) | (dl->getStaticPathSegmentCount() & 0xff);
            s = (s << 1) | ((!action.empty() && action == dl->getAction()) ? 1 : 0);
            s = (s << 4) | ((mimeType.empty() ? 0 : dl->getMimeTypeMatchRating(mimeType) + 1) & 0xf);
            if(s > bestScore) bestScore = s;
        }
        return bestScore;
    };
    std::pair<NavDestination*, Bundle*>* best = NavDestination::matchDeepLink(request);
    for(int i = 0; i < mNodes.size(); i++){
        NavDestination* child = mNodes.valueAt(i);
        std::pair<NavDestination*, Bundle*>* childResult = child->matchDeepLink(request);
        if(childResult == nullptr) continue;
        if(best == nullptr){ best = childResult; continue; }
        if(score(childResult->first) > score(best->first)){
            delete best->second; delete best;
            best = childResult;
        }else{
            delete childResult->second; delete childResult;
        }
    }
    return best;
}

std::pair<NavDestination*, Bundle*>* NavGraph::matchDeepLink(/*@NonNull Uri*/const std::string& uri) {
    // androidx matchDeepLinkComprehensive (NavGraphImpl.kt:106): the best match across this
    // graph's own links AND every child's — maxOrNull by the DeepLinkMatch ordering, not the
    // first child hit. The pair's Bundle is the loser's to free, so losers are unwrapped and
    // their arguments deleted.
    std::pair<NavDestination*, Bundle*>* best = NavDestination::matchDeepLink(uri);
    const size_t size = mNodes.size();
    for(int i = 0; i < size; i++){
        NavDestination* child = mNodes.valueAt(i);
        std::pair<NavDestination*, Bundle*>* childResult = child->matchDeepLink(uri);
        if(childResult == nullptr) continue;
        if(best == nullptr){
            best = childResult;
            continue;
        }
        // Keep the better match (same ordering keys as NavDestination::matchDeepLink; the
        // per-destination scan already applied them inside each child, so compare the winners
        // by exactness first — a child's exact link beats a parent's pattern link).
        NavDeepLink* bestLink = nullptr;
        for(NavDeepLink* dl : best->first->getDeepLinks()){
            if(dl->matches(uri)){ bestLink = dl; break; }
        }
        NavDeepLink* childLink = nullptr;
        for(NavDeepLink* dl : childResult->first->getDeepLinks()){
            if(dl->matches(uri)){ childLink = dl; break; }
        }
        const bool childExact = childLink && childLink->isExactDeepLink();
        const bool bestExact = bestLink && bestLink->isExactDeepLink();
        const int childSegs = childLink ? childLink->getStaticPathSegmentCount() : 0;
        const int bestSegs = bestLink ? bestLink->getStaticPathSegmentCount() : 0;
        if((childExact && !bestExact)
                || (childExact == bestExact && childSegs > bestSegs)){
            delete best->second;
            delete best;
            best = childResult;
        }else{
            delete childResult->second;
            delete childResult;
        }
    }
    return best;
}

/**
 * Adds a destination to this NavGraph. The destination must have an
 * {@link NavDestination#getId()} id} set.
 *
 * <p>The destination must not have a {@link NavDestination#getParent() parent} set. If
 * the destination is already part of a {@link NavGraph navigation graph}, call
 * {@link #remove(NavDestination)} before calling this method.</p>
 *
 * @param node destination to add
 */
void NavGraph::addDestination(/*@NonNull*/ NavDestination* node) {
    if (node->getId() == 0 && node->getRoute().empty()) {
        throw std::runtime_error("Destinations must have an id or a route."
                " Call setId()/setRoute() or include android:id/app:route in your navigation XML.");
    }
    // androidx (NavGraphImpl.kt:128-133): a destination cannot have the same id OR the same
    // route as the graph itself — the route invariant used to be missing entirely.
    if (node->getId() != 0 && node->getId() == getId()) {
        char buf[256];
        snprintf(buf, sizeof(buf), "Destination %d cannot have the same id as graph %d",
                 node->getId(), getId());
        throw std::runtime_error(buf);
    }
    if (!getRoute().empty() && node->getRoute() == getRoute()) {
        throw std::runtime_error("Destination " + node->getRoute()
                + " cannot have the same route as graph " + getRoute());
    }
    NavDestination* existingDestination = mNodes.get(node->getId());
    if (existingDestination == node) {
        return;
    }
    if (node->getParent() != nullptr) {
        throw std::runtime_error("Destination already has a parent set."
                " Call NavGraph.remove() to remove the previous parent.");
    }
    if (existingDestination != nullptr) {
        existingDestination->setParent(nullptr);
    }
    node->setParent(this);
    mNodes.put(node->getId(), node);
}

/**
 * Adds multiple destinations to this NavGraph. Each destination must have an
 * {@link NavDestination#getId()} id} set.
 *
 * <p> Each destination must not have a {@link NavDestination#getParent() parent} set. If
 * any destination is already part of a {@link NavGraph navigation graph}, call
 * {@link #remove(NavDestination)} before calling this method.</p>
 *
 * @param nodes destinations to add
 */
void NavGraph::addDestinations(const std::vector<NavDestination*>& nodes) {
    for (NavDestination* node : nodes) {
        if (node == nullptr) {
            continue;
        }
        addDestination(node);
    }
}

/**
 * Finds a destination in the collection by ID. This will recursively check the
 * {@link #getParent() parent} of this navigation graph if node is not found in
 * this navigation graph.
 *
 * @param resid ID to locate
 * @return the node with ID resid
 */
NavDestination* NavGraph::findNode(int resid) {
    return findNode(resid, true);
}

NavDestination* NavGraph::findNode(int resid, bool searchParents) {
    NavDestination* destination = mNodes.get(resid);
    // Search the parent for the NavDestination if it is not a child of this navigation graph
    // and searchParents is true
    return destination ? destination
            : searchParents && getParent() ? getParent()->findNode(resid) : nullptr;
}

NavGraph::Iterator NavGraph::begin() const {
    return Iterator((NavGraph*)this,0);
}

NavGraph::Iterator NavGraph::end() const {
    return Iterator((NavGraph*)this,mNodes.size());
};

/**
 * Add all destinations from another collection to this one. As each destination has at most
 * one parent, the destinations will be removed from the given NavGraph.
 *
 * @param other collection of destinations to add. All destinations will be removed from this
 * graph after being added to this graph.
 */
void NavGraph::addAll(NavGraph* other) {
    // androidx: "each destination has at most one parent, the destinations will be removed from the
    // given NavGraph." Transfer ownership from `other` to this. addDestination() throws if a node
    // still carries a parent, so detach every node from `other` first, then re-add here. The
    // destinations are NOT deleted during the detach — they move to this. (Previously this left both
    // graphs pointing at the same NavDestination*, so freeing either would double-free.)
    std::vector<NavDestination*> moved;
    moved.reserve(other->mNodes.size());
    for(int i = 0; i < other->mNodes.size(); i++) moved.push_back(other->mNodes.valueAt(i));
    for(NavDestination* d : moved){
        if(d->getParent() == other) d->setParent(nullptr);
    }
    other->mNodes.clear();
    for(NavDestination* d : moved) addDestination(d);  // setParent(this) + insert into this
}

/**
 * Remove a given destination from this NavGraph
 *
 * @param node the destination to remove.
 */
void NavGraph::remove(NavDestination* node) {
    int index = mNodes.indexOfKey(node->getId());
    if (index >= 0) {
        mNodes.valueAt(index)->setParent(nullptr);
        mNodes.removeAt(index);
    }
}

/**
 * Clear all destinations from this navigation graph.
 */
void NavGraph::clear() {
    // Detach every child WITHOUT deleting — this is the ownership-transfer / generic-remove path
    // (used by addAll). ~NavGraph is what deletes the destinations this graph still owns. The old
    // body was a no-op stub (iterated but never removed), which is why clear() leaked.
    for(int i = 0; i < mNodes.size(); i++){
        NavDestination* d = mNodes.valueAt(i);
        if(d->getParent() == this) d->setParent(nullptr);
    }
    mNodes.clear();
}

/**
 * Returns the starting destination for this NavGraph. When navigating to the NavGraph, this
 * destination is the one the user will initially see.
 * @return
 */
int NavGraph::getStartDestination() const{
    return mStartDestId;
}

/**
 * Sets the starting destination for this NavGraph.
 *
 * @param startDestId The id of the destination to be shown when navigating to this NavGraph.
 */
void NavGraph::setStartDestination(int startDestId) {
    // androidx: the start destination cannot use the same id as the graph itself.
    if (startDestId != 0 && startDestId == getId()) {
        char buf[256];
        snprintf(buf, sizeof(buf), "Start destination %d cannot use the same id as the graph %d",
                 startDestId, getId());
        throw std::runtime_error(buf);
    }
    // androidx setter (NavGraphImpl.kt:287-298): setting the id clears a previously set start
    // ROUTE — one source of truth (findStartDestination reads route-first, childHierarchy too).
    mStartDestinationRoute.clear();
    mStartDestId = startDestId;
}

void NavGraph::setStartDestination(const std::string& route) {
    // androidx route setter (NavGraphImpl.kt:341-357): not the graph's own route, not blank.
    if (!getRoute().empty() && route == getRoute()) {
        throw std::runtime_error("Start destination " + route
                + " cannot use the same route as the graph " + getRoute());
    }
    if (route.empty() || route.find_first_not_of(" \t\n\r") == std::string::npos) {
        throw std::invalid_argument("Cannot have an empty start destination route");
    }
    mStartDestinationRoute = route;
    mStartDestId = 0; // route form — the id is not a parallel source (androidx keeps id unset)
}

NavDestination* NavGraph::findNode(const std::string& route) {
    return findNode(route, true);
}

NavDestination* NavGraph::findNode(const std::string& route, bool searchParents) {
    // androidx NavGraphImpl.findNode(route) (:215-227): per-node equals-or-match in node order —
    // `nodes.valueIterator().firstOrNull { it.route == route || it.matchRoute(route) != null }`.
    // The old exact-map-first lookup changed the tie-break: a literal "home/42" child beat a
    // lower-id "home/{id}" pattern child that androidx returns first.
    NavDestination* destination = nullptr;
    for(auto i = begin(); i != end(); ++i){
        NavDestination* d = (*i).second;
        if(d && d->matchRoute(route)){ destination = d; break; }  // matchRoute covers exact + pattern
    }
    return destination ? destination
        : (searchParents && getParent() ? getParent()->findNode(route) : nullptr);
}

std::vector<NavDestination*> NavGraph::childHierarchy(){
    // graph -> graph.startDest -> startDest.startDest -> ... until a non-graph leaf.
    std::vector<NavDestination*> chain;
    NavGraph* g = this;
    chain.push_back(g);
    while(g){
        // androidx NavGraph.android.kt:284-291: the start of each level resolves route-first,
        // then by id (an id-set start leaves the route empty).
        NavDestination* start = nullptr;
        const std::string& route = g->getStartDestinationRoute();
        if(!route.empty()) start = g->findNode(route, false);
        if(start == nullptr && g->getStartDestination() != 0) start = g->findNode(g->getStartDestination(), false);
        if(!start) break;
        chain.push_back(start);
        g = dynamic_cast<NavGraph*>(start);
    }
    return chain;
}

NavGraph::Iterator::Iterator(NavGraph*g,int iter):mGraph(g){
    mIter=iter;
}

NavGraph::Iterator& NavGraph::Iterator::operator++() {
    ++mIter;
    return *this;
}

NavGraph::Iterator NavGraph::Iterator::operator++(int) {
    Iterator temp(mGraph,mIter);
    ++(*this);
    return temp;
}

std::pair<int, NavDestination*> NavGraph::Iterator::operator*() const {
    // mIter is a positional index (0..size), NOT a key — use valueAt/keyAt, not get(key).
    return {mGraph->mNodes.keyAt(mIter), mGraph->mNodes.valueAt(mIter)};
}

bool NavGraph::Iterator::operator!=(const Iterator& other) const {
    return mIter != other.mIter;
}


// androidx NavGraph.findStartDestination(): walk nested graphs until the
// start destination is a plain destination.
NavDestination* NavGraph::findStartDestination(NavGraph* graph) {
    // androidx NavGraph.android.kt:281: resolve each nested graph's start destination
    // ROUTE-first (setStartDestination("route") never assigns an id), then by id — the
    // id-only form returned the graph itself for every route-based start.
    NavDestination* startDestination = graph;
    while (auto* g = dynamic_cast<NavGraph*>(startDestination)) {
        NavDestination* next = nullptr;
        const std::string& route = g->getStartDestinationRoute();
        if(!route.empty()) next = g->findNode(route, false);
        if(next == nullptr && g->getStartDestination() != 0) next = g->findNode(g->getStartDestination(), false);
        if(next == nullptr) break;  // malformed graph; stop at the graph node
        startDestination = next;
    }
    return startDestination;
}

}/*endof namesapce*/
