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
#include <memory>
#include <stdexcept>
#include <navigation/navcontroller.h>
#include <navigation/navaction.h>
#include <navigation/navgraph.h>
#include <navigation/navinflater.h>
#include <navigation/navbackstackentry.h>
#include <navigation/navigatorstate.h>
#include <navigation/navigator.h>
#include <navigation/navoptions.h>
#include <navigation/navdeeplinkrequest.h>
#include <navigation/navdirections.h>
#include <navigation/simplenavigatorprovider.h>
#include <navigation/navgraphnavigator.h>
#include <algorithm>

namespace cdroid{

NavController::NavController(Context* context) : mContext(context){
    // Register the graph navigator by default. The graph navigator resolves the start
    // destination's navigator through THIS provider (androidx NavGraphNavigator(provider)).
    mNavigatorProvider = new SimpleNavigatorProvider();
    mNavigatorProvider->addNavigator(new NavGraphNavigator(mNavigatorProvider));
}

NavController::~NavController(){
    for(auto& kv : mNavigatorStates) delete kv.second;
    mNavigatorStates.clear();
    // Owns the inflated NavGraph (set via setGraph) and, transitively, every NavDestination in it
    // (~NavGraph frees its nodes; NavDestination's virtual dtor frees deep links/actions/arguments
    // and recurses into nested NavGraph children). NavHostFragment owns this NavController.
    delete mGraph;
    // Owns the SimpleNavigatorProvider (new in ctor) and, transitively, the Navigators it holds
    // (NavGraphNavigator/FragmentNavigator/DialogFragmentNavigator — added via addNavigator, owned
    // by SimpleNavigatorProvider::mNavigators). ~SimpleNavigatorProvider deletes each Navigator*.
    delete mNavigatorProvider;
    // Owns every NavBackStackEntry in mBackStack (navigate push). Each entry owns its args Bundle
    // (~NavBackStackEntry deletes mArguments) + LifecycleRegistry/ViewModelStore/SavedStateRegistry.
    for(NavBackStackEntry* entry : mBackStack) delete entry;
    mBackStack.clear();
}

// --- navigator-state pop model (androidx NavControllerImpl navigatorState + handlers) ---

NavigatorState* NavController::getOrCreateNavigatorState(Navigator* navigator){
    if(!navigator) return nullptr;
    auto it = mNavigatorStates.find(navigator);
    if(it != mNavigatorStates.end()) return it->second;
    NavigatorState* state = new NavigatorState(this, navigator);
    mNavigatorStates[navigator] = state;
    navigator->onAttach(state);
    return state;
}

void NavController::push(NavigatorState* state, NavBackStackEntry* entry){
    // androidx NavControllerImpl.push: the handler mutates the merged back queue first
    // (addEntryToBackStack), then the navigator's own state is appended (addInternal). The handler
    // is installed only during navigate(); a push outside that scope is ignored.
    if(mAddToBackStackHandler){
        mAddToBackStackHandler(entry);
        state->addInternal(entry);
    } else {
        LOGD("NavController.push: ignoring push of entry %p outside navigate()", (void*)entry);
    }
}

void NavController::pop(NavigatorState* state, NavBackStackEntry* popUpTo, bool saveState){
    // androidx NavControllerImpl.pop: the handler mutates the merged back queue first
    // (popEntryFromBackStack), then the navigator's own state is trimmed (popInternal). The handler
    // is installed only during popBackStack().
    if(mPopFromBackStackHandler){
        mPopFromBackStackHandler(popUpTo);
        state->popInternal(popUpTo);
    }
    (void)saveState;
}

void NavController::setGraph(NavGraph* graph, Bundle* startDestinationArgs){
    LOGD("NavController.setGraph graph=%p startRoute='%s' startDestId=%d",
         graph, graph ? graph->getStartDestinationRoute().c_str() : "(null)",
         graph ? graph->getStartDestination() : 0);
    if(mGraph && mGraph == graph){
        // androidx setGraph same-instance path (:894-919): re-point the live back-stack entries
        // at the re-inflated nodes and do NOT re-navigate (the stack keeps its position).
        for(NavBackStackEntry* entry : mBackStack){
            NavDestination* d = entry->getDestination();
            if(!d) continue;
            const std::string& route = d->getRoute();
            NavDestination* fresh = !route.empty() ? graph->findNode(route, false)
                                                   : graph->findNode(d->getId(), false);
            if(fresh) entry->setDestination(fresh);
        }
        return;
    }
    if(mGraph){
        // androidx different-graph path (:883-893): clear every saved chain, then pop the WHOLE
        // old stack (inclusive of the old root graph entry) before installing the new graph.
        // The old code kept stale old-graph entries stranded mid-stack and never freed the old
        // graph object (the controller owns it — ~NavController deletes only the current one).
        mBackStackMap.clear();
        mBackStackStates.clear();
        popBackStack(mGraph->getId(), true, false);
        delete mGraph;
    }
    mGraph = graph;
    if(!mGraph) return;
    // androidx NavControllerImpl.setGraph: clear saved back-stack chains from a previous graph
    // so stale state doesn't leak into the new graph's navigation.
    mBackStackMap.clear();
    mBackStackStates.clear();
    // onGraphCreated (androidx NavControllerImpl.kt:964-973): attach a NavigatorState to every
    // registered navigator so its navigate()/popBackStack() can drive this controller's back queue
    // through the push/pop handlers. The registry accessor now lives on the BASE NavigatorProvider
    // (androidx NavigatorProvider.navigators) — the old dynamic_cast silently skipped the
    // navigators of any custom provider subclass.
    for(auto& kv : mNavigatorProvider->getNavigators()){
        getOrCreateNavigatorState(kv.second);
    }
    // androidx onGraphCreated (:974-979): auto-navigate to the start destination only when the
    // back stack is EMPTY (after the teardown above it is; a caller that pre-populated keeps it).
    if(!mBackStack.empty()) return;
    if(!mGraph->getStartDestinationRoute().empty()){
        navigate(mGraph->getStartDestinationRoute(), nullptr);
    }else if(mGraph->getStartDestination() != 0){
        navigate(mGraph->getStartDestination(), startDestinationArgs, nullptr);
    }
}

void NavController::setGraph(int graphResId, Bundle* startDestinationArgs){
    NavInflater inflater(mContext, mNavigatorProvider);
    NavGraph* graph = inflater.inflate(graphResId);
    setGraph(graph, startDestinationArgs);
}

// Search a graph and recurse into nested child <navigation> graphs for a route (androidx
// resolveDest traverses the hierarchy; NavGraph::findNode only walks searchParents upward).
static NavDestination* searchGraphForRoute(NavGraph* g, const std::string& route){
    NavDestination* d = g->findNode(route, false);
    if(d) return d;
    for(auto it = g->begin(); it != g->end(); ++it){
        NavGraph* child = dynamic_cast<NavGraph*>((*it).second);
        if(child){
            NavDestination* found = searchGraphForRoute(child, route);
            if(found) return found;
        }
    }
    return nullptr;
}

NavDestination* NavController::findDestination(const std::string& route){
    return mGraph ? searchGraphForRoute(mGraph, route) : nullptr;
}

NavDestination* NavController::getCurrentDestination(){
    NavBackStackEntry* entry = getCurrentBackStackEntry();
    return entry ? entry->getDestination() : nullptr;
}

NavBackStackEntry* NavController::getCurrentBackStackEntry() const{
    return mBackStack.empty() ? nullptr : mBackStack.back();
}

void NavController::navigate(const std::string& route, Bundle* args, NavOptions* options){
    NavDestination* node = findDestination(route);
    // androidx NavControllerImpl.kt:1560: an unresolvable route fails fast instead of no-op'ing
    // (a typo'd route used to be a silent no-op here).
    if(!node){
        NavDestination* current = getCurrentDestination();
        throw std::invalid_argument("Navigation destination that matches route " + route
                + " cannot be found in the current destination "
                + (current ? current->getRoute() : std::string("(none)")));
    }
    // androidx: extract route params (e.g. "detail/42" → {id:42}) and merge with caller args.
    // matchRouteArgs returns a FRESH bundle (nullptr for a plain route); navigate(node,...)
    // treats args as borrowed, so free it here.
    Bundle* routeArgs = node->matchRouteArgs(route);
    if(routeArgs && args) routeArgs->putAll(*args);  // caller overrides route params
    Bundle* merged = routeArgs ? routeArgs : args;
    std::unique_ptr<Bundle> routeArgsOwner(routeArgs);
    navigate(node, merged, options);
}

void NavController::navigate(int resId, Bundle* args, NavOptions* options){
    if(!mGraph) return;
    // resId may name an action declared on the current destination: resolve it first so the
    // action's destination id + NavOptions (e.g. popUpTo, singleTop) take effect (androidx).
    NavDestination* currentDest = getCurrentDestination();
    int destId = resId;
    NavAction* action = currentDest ? currentDest->getAction(resId) : nullptr;
    if(action){
        destId = action->getDestinationId();
        if(options == nullptr) options = action->getNavOptions();
        LOGD("NavController.navigate action 0x%x -> destId=0x%x", resId, destId);
    }
    NavDestination* node = mGraph->findNode(destId);
    // androidx fails fast on an unresolvable id/action target (same contract as the route form).
    if(!node){
        char buf[160];
        snprintf(buf, sizeof(buf), "Navigation destination that matches id 0x%x cannot be found"
                 " in the graph", destId);
        throw std::invalid_argument(buf);
    }
    navigate(node, args, options);
}

void NavController::navigate(NavDestination* node, Bundle* args, NavOptions* options){
    LOGD("NavController.navigate route='%s'", node ? node->getRoute().c_str() : "(null)");
    // androidx NavControllerImpl.navigate (:1160-1231) — strict order: popUpTo runs FIRST
    // (honoring shouldPopUpToSaveState), then restoreState, then launchSingleTop, else push;
    // one dispatch at the end when anything happened. (The old order ran restore/singleTop
    // first and hardcoded saveState=false, so popUpTo was skipped on restore/singleTop hits
    // and the NavigationUI bottom-nav save/restore round-trip never saved anything.)
    bool popped = false;
    bool launchSingleTop = false;
    bool navigated = false;
    if(options){
        if(options->getPopUpToId() != -1){
            LOGD("NavController.navigate popUpTo id=0x%x inclusive=%d saveState=%d",
                 options->getPopUpToId(), options->isPopUpToInclusive(), options->shouldPopUpToSaveState());
            popped = popBackStack(options->getPopUpToId(), options->isPopUpToInclusive(),
                                  options->shouldPopUpToSaveState());
        } else if(!options->getPopUpToRoute().empty()){
            LOGD("NavController.navigate popUpTo route='%s' inclusive=%d saveState=%d",
                 options->getPopUpToRoute().c_str(), options->isPopUpToInclusive(), options->shouldPopUpToSaveState());
            popped = popBackStack(options->getPopUpToRoute(), options->isPopUpToInclusive(),
                                  options->shouldPopUpToSaveState());
        }
    }
    // androidx: merge default arguments ONCE (:1186); both the restore path and a new entry
    // consume finalArgs. addInDefaultArgs returns the CALLER's pointer untouched when the
    // destination has no defaults, or a fresh merged Bundle — free only the fresh one at scope
    // exit. `args` stays BORROWED throughout (androidx hands the same GC reference around);
    // every NavBackStackEntry takes its OWN deep copy (the entry dtor deletes its copy).
    Bundle* finalArgs = node->addInDefaultArgs(args);
    std::unique_ptr<Bundle> finalArgsOwner(finalArgs == args ? nullptr : finalArgs);
    if(options && options->shouldRestoreState() && mBackStackMap.count(node->getId())){
        // androidx :1201-1202 — restore the saved chain (re-runs the saved transactions with
        // original entry ids → FragmentNavigator.restoreBackStack) instead of pushing.
        navigated = restoreStateInternal(node->getId(), finalArgs, options);
    } else {
        // androidx :1204-1223 — launchSingleTopInternal REPLACES the matching top run with
        // fresh entries (ids preserved) instead of pushing a duplicate.
        launchSingleTop = options && options->shouldLaunchSingleTop()
                          && launchSingleTopInternal(node, args);
        if(!launchSingleTop){
            // V2: push the leaf + any parent-graph entries not already on the stack, link them,
            // then let updateBackStackLifecycle drive per-entry lifecycle.
            NavBackStackEntry* leafEntry = new NavBackStackEntry(node,
                    finalArgs ? new Bundle(*finalArgs) : nullptr);
            // androidx navigateInternal: install the push handler, dispatch through the
            // destination's Navigator (its navigate(entries) commits the fragment and calls
            // state.push(leafEntry), which fires the handler = addEntryToBackStack, then
            // appends to the navigator's own state), clear it.
            Navigator& navigator = node->getNavigator();
            getOrCreateNavigatorState(&navigator);
            std::vector<NavBackStackEntry*> entries = { leafEntry };
            NavBackStackEntry* pushedEntry = nullptr;
            mAddToBackStackHandler = [this, node, finalArgs, &pushedEntry](NavBackStackEntry* e){
                addEntryToBackStack(node, finalArgs, e);
                pushedEntry = e;
            };
            navigator.navigate(entries, options, nullptr);
            mAddToBackStackHandler = nullptr;
            // GC-parity at the dispatch boundary: if this navigator never pushed the entry
            // (NavGraphNavigator pushes the START's entry, not the graph's; ActivityNavigator
            // fires-and-forgets), the caller reclaims it — androidx lets GC collect it.
            if(pushedEntry != leafEntry){
                delete leafEntry;
            }
            navigated = pushedEntry != nullptr;
        }
    }
    // androidx :1225-1231: dispatch when anything happened, otherwise just refresh lifecycle.
    if(popped || navigated || launchSingleTop){
        dispatchOnDestinationChanged();
    } else {
        updateBackStackLifecycle();
    }
}

// androidx NavControllerImpl.launchSingleTopInternal (:1234-1277): when the target (or, for a
// NavGraph target, its exact childHierarchy run) is already the top of the back stack, REPLACE
// that run with fresh entries — ids preserved so navigator-side savedIds keep matching — and
// let each navigator swap its own bookkeeping (onLaunchSingleTop). Returns true when handled.
bool NavController::launchSingleTopInternal(NavDestination* node, Bundle* args){
    int nodeIndex = -1;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        if(mBackStack[i]->getDestination() == node){ nodeIndex = i; break; }
    }
    if(nodeIndex == -1) return false;
    if(NavGraph* graphTarget = dynamic_cast<NavGraph*>(node)){
        std::vector<NavDestination*> children = graphTarget->childHierarchy();
        if((int)mBackStack.size() - nodeIndex != (int)children.size()) return false;
        for(size_t k = 0; k < children.size(); ++k){
            if(mBackStack[nodeIndex + k]->getDestination() != children[k]) return false;
        }
    } else if(mBackStack.empty() || mBackStack.back()->getDestination() != node){
        return false;
    }
    // Pop the run top-down, rebuilding each entry (fresh args merged via addInDefaultArgs),
    // then push the rebuilt run back bottom-up and relink parents. Old entries are deleted
    // only AFTER the navigator state swap below — the navigator's back stack was their last
    // remaining reference besides this queue.
    std::vector<NavBackStackEntry*> rebuilt;
    std::vector<NavBackStackEntry*> oldEntries;
    while((int)mBackStack.size() - 1 >= nodeIndex){
        NavBackStackEntry* oldEntry = mBackStack.back();
        mBackStack.pop_back();
        unlinkChildFromParent(oldEntry);
        Bundle* reArgs = oldEntry->getDestination()->addInDefaultArgs(args);
        std::unique_ptr<Bundle> reArgsOwner(reArgs == args ? nullptr : reArgs);
        NavBackStackEntry* newEntry = new NavBackStackEntry(oldEntry->getDestination(),
                reArgs ? new Bundle(*reArgs) : nullptr);
        newEntry->mId = oldEntry->mId; // androidx NavBackStackEntry.create(oldEntry, ...) keeps the id
        rebuilt.insert(rebuilt.begin(), newEntry);
        oldEntries.push_back(oldEntry);
    }
    for(NavBackStackEntry* newEntry : rebuilt){
        if(NavGraph* parent = newEntry->getDestination()->getParent()){
            if(NavBackStackEntry* parentEntry = findBackStackEntry(parent->getId())){
                linkChildToParent(newEntry, parentEntry);
            }
        }
        mBackStack.push_back(newEntry);
    }
    // The replaced run's old entries die below — take them out of any transition set first.
    for(NavBackStackEntry* oldEntry : oldEntries) scrubTransitionsInProgress(oldEntry);
    // androidx :1267-1272: swap the navigator-side entries only after the queue is final.
    for(NavBackStackEntry* newEntry : rebuilt){
        Navigator& navigator = newEntry->getDestination()->getNavigator();
        navigator.onLaunchSingleTop(newEntry);
    }
    for(NavBackStackEntry* oldEntry : oldEntries) delete oldEntry;
    return true;
}

void NavController::navigate(NavDeepLinkRequest* /*request*/, NavOptions* /*options*/){
    // MVP: deep-link navigation deferred — use handleDeepLink(request) (it matches the graph's
    // uri links and navigates to the best match).
}

void NavController::navigate(NavDirections* directions, NavOptions* options){
    // androidx navigate(NavDirections): the action id + the directions' arguments.
    if(!directions) return;
    navigate(directions->getActionId(), directions->getArguments(), options);
}

bool NavController::clearBackStack(const std::string& route){
    // androidx clearBackStackInternal (:349-355): restore the saved chain for the route, then pop
    // it inclusive with saveState=false. No saved chain → false (androidx still attempts).
    NavDestination* node = findDestination(route);
    bool restored = false;
    if(node && mBackStackMap.count(node->getId())){
        restored = restoreStateInternal(node->getId(), nullptr, nullptr);
    }
    if(!restored) return false;
    return popBackStack(route, true, false);
}

bool NavController::handleDeepLink(NavDeepLinkRequest* request){
    // androidx handleDeepLink(NavDeepLinkRequest) (:339): match the graph's deep links and
    // navigate to the best match, recording the outcome for checkDeepLinkHandled().
    mDeepLinkHandled = false;
    if(!request || !mGraph || request->getUri().empty()) return false;
    std::pair<NavDestination*, Bundle*>* match = mGraph->matchDeepLink(request->getUri());
    if(match == nullptr) return false;
    navigate(match->first, match->second, nullptr); // args borrowed (entry deep-copies)
    delete match->second;
    delete match;
    mDeepLinkHandled = true;
    return true;
}

bool NavController::checkDeepLinkHandled(){
    bool handled = mDeepLinkHandled;
    mDeepLinkHandled = false;
    return handled;
}

NavBackStackEntry* NavController::getBackStackEntry(const std::string& route){
    // androidx getBackStackEntry(route) (NavControllerImpl: walks the queue top-down, matching
    // entry.destination or any of its parents via hasRoute) — throws when absent.
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        NavDestination* d = mBackStack[i]->getDestination();
        for(NavDestination* h : d ? d->hierarchy() : std::vector<NavDestination*>{}){
            if(h->hasRoute(route)) return mBackStack[i];
        }
    }
    throw std::invalid_argument("No destination with route " + route + " was found on the back stack.");
}

NavBackStackEntry* NavController::getBackStackEntry(int destinationId){
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        NavDestination* d = mBackStack[i]->getDestination();
        if(d && d->getId() == destinationId) return mBackStack[i];
    }
    char buf[96];
    snprintf(buf, sizeof(buf), "No destination with id 0x%x was found on the back stack.", destinationId);
    throw std::invalid_argument(buf);
}

NavBackStackEntry* NavController::getPreviousBackStackEntry(){
    // androidx previousBackStackEntry: the entry directly below the current one.
    return mBackStack.size() >= 2 ? mBackStack[mBackStack.size() - 2] : nullptr;
}

bool NavController::popBackStack(){
    // androidx popBackStack() (:318-325) = popBackStack(currentDestination.id, inclusive = true).
    // The back-interception guard androidX puts on OnBackPressedCallback.isEnabled —
    // "destinationCountOnBackStack > 1" (non-graph destinations only, NavController.android.kt
    // :1115-1118 and :441-442) — is expressed HERE as returning false: with a single real
    // destination left (the start screen, [rootGraph, start]), back falls through to the host
    // activity's close in ONE press. The old code popped the start leaf, dispatched the root
    // graph as the current destination, and needed a second press.
    int destinationCount = 0;
    for(NavBackStackEntry* e : mBackStack){
        if(dynamic_cast<NavGraph*>(e->getDestination()) == nullptr) destinationCount++;
    }
    if(mBackStack.empty() || destinationCount <= 1) return false;
    NavDestination* dest = getCurrentDestination();
    if(!dest) return false;
    return popBackStack(dest->getId(), true, false);
}

bool NavController::popBackStack(const std::string& route, bool inclusive, bool saveState){
    // androidx popBackStackInternal(route, inclusive, saveState): build popOperations walking the
    // back stack top-down to the topmost entry whose destination has the route.
    std::vector<Navigator*> popOperations;
    bool found = false;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        NavDestination* d = mBackStack[i]->getDestination();
        if(d && (d->hasRoute(route) || d->matchRoute(route))){
            if(inclusive) popOperations.push_back(&d->getNavigator());
            found = true;
            break;
        }
        if(d) popOperations.push_back(&d->getNavigator());
    }
    if(!found) return false;
    // androidx popBackStack (:336-343): only return true if the pop succeeded AND the change to
    // the new destination was dispatched (an emptied stack dispatches nothing → false).
    return executePopOperations(popOperations, saveState) && dispatchOnDestinationChanged();
}

bool NavController::popBackStack(int destinationId, bool inclusive, bool saveState){
    // androidx popBackStackInternal(destinationId, inclusive, saveState).
    std::vector<Navigator*> popOperations;
    bool found = false;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        NavDestination* d = mBackStack[i]->getDestination();
        if(d && d->getId() == destinationId){
            if(inclusive) popOperations.push_back(&d->getNavigator());
            found = true;
            break;
        }
        if(d) popOperations.push_back(&d->getNavigator());
    }
    if(!found) return false;
    // androidx popBackStack (:331-343): popped && dispatchOnDestinationChanged().
    return executePopOperations(popOperations, saveState) && dispatchOnDestinationChanged();
}

bool NavController::executePopOperations(std::vector<Navigator*>& popOperations, bool saveState){
    // androidx NavControllerImpl.executePopOperations (:478-546): for each navigator, pop the
    // current top entry via its entry-based popBackStack. The pop handler (popEntryFromBackStack)
    // runs only if the navigator actually popped (receivedPop); stop on the first that doesn't.
    // With saveState, each popped entry is captured into a NavBackStackEntryState chain (Level A).
    bool popped = false;
    std::vector<NavBackStackEntryState> savedChain; // built bottom-to-top (prepend as we pop top-down)
    for(Navigator* navigator : popOperations){
        if(!navigator || mBackStack.empty()) break;
        NavBackStackEntry* topEntry = mBackStack.back();
        bool receivedPop = false;
        mPopFromBackStackHandler = [this, &receivedPop, saveState, &savedChain](NavBackStackEntry* e){
            if(saveState){
                NavDestination* d = e->getDestination();
                NavBackStackEntryState st(e->getId(), d ? d->getId() : 0, e->getArguments());
                e->saveState(st.savedState); // capture SavedStateRegistry contents (androidx)
                savedChain.insert(savedChain.begin(), std::move(st));
            }
            popEntryFromBackStack(e);
            receivedPop = true;
        };
        navigator->popBackStack(topEntry, saveState);
        mPopFromBackStackHandler = nullptr;
        if(!receivedPop) break;   // navigator refused (did not call state.pop) — stop, no desync
        popped = true;
    }
    if(saveState && !savedChain.empty()){
        // androidx :518-541: index the saved chain by its bottom entry's id and map that entry's
        // destination id to it (so navigate(destId, restoreState) can find + restore the chain).
        const std::string chainId = savedChain.front().id;
        int chainDestId = savedChain.front().destinationId;
        mBackStackStates[chainId] = std::move(savedChain);
        mBackStackMap[chainDestId] = chainId;
    }
    // androidx executePopOperations (:478-546) pops only; the popBackStack overloads dispatch
    // via `popped && dispatchOnDestinationChanged()` (:336-343).
    return popped;
}

bool NavController::restoreStateInternal(int destinationId, Bundle* /*args*/, NavOptions* options){
    // androidx NavControllerImpl.restoreStateInternal (:1282-1298) + instantiateBackStack +
    // executeRestoreState: consume the saved chain keyed by destinationId, rebuild each
    // NavBackStackEntry preserving its original id (so the navigator-side savedIds matches and
    // FragmentNavigator.restoreBackStack fires), then dispatch each rebuilt entry through its
    // navigator's navigate (Level B restore).
    auto mit = mBackStackMap.find(destinationId);
    if(mit == mBackStackMap.end()) return false;
    const std::string chainId = mit->second;
    // Consume-once: strip every map entry pointing at this chain, then take the chain.
    for(auto it = mBackStackMap.begin(); it != mBackStackMap.end(); ){
        if(it->second == chainId) it = mBackStackMap.erase(it); else ++it;
    }
    auto sit = mBackStackStates.find(chainId);
    if(sit == mBackStackStates.end()) return false;
    std::vector<NavBackStackEntryState> chain = std::move(sit->second);
    mBackStackStates.erase(sit);
    if(!mGraph) return false;
    // Rebuild entries (preserving ids), group by navigator, and dispatch each group forward — the
    // FragmentNavigator.navigate restoreState gate matches the saved id → restoreBackStack (Level B).
    for(NavBackStackEntryState& st : chain){
        NavDestination* dest = mGraph->findNode(st.destinationId);
        // androidx instantiateBackStack (NavControllerImpl.kt:1390-1394): a saved chain naming a
        // destination that is no longer in the graph fails loudly instead of silently dropping
        // that part of the restored stack.
        if(!dest){
            char buf[160];
            snprintf(buf, sizeof(buf), "Restore State failed: destination 0x%x cannot be found"
                     " from the current destination", st.destinationId);
            throw std::runtime_error(buf);
        }
        // Each rebuilt entry deep-copies the saved arguments: the state `st` stays owned by the
        // local `chain` (its dtor deletes st.arguments at function exit) — androidx relies on GC
        // here, the port must copy at the ownership boundary.
        NavBackStackEntry* entry = new NavBackStackEntry(dest,
                st.arguments ? new Bundle(*st.arguments) : nullptr);
        entry->mId = st.id; // preserve original id (friend access) — navigator savedIds match
        entry->restoreState(st.savedState); // restore SavedStateRegistry contents (androidx)
        Navigator& navigator = dest->getNavigator();
        getOrCreateNavigatorState(&navigator);
        std::vector<NavBackStackEntry*> entries = { entry };
        mAddToBackStackHandler = [this, dest, &st](NavBackStackEntry* e){ addEntryToBackStack(dest, st.arguments, e); };
        navigator.navigate(entries, options, nullptr); // options has shouldRestoreState → FragmentNavigator restoreState gate fires
        mAddToBackStackHandler = nullptr;
        // No per-entry dispatch: androidx dispatches ONCE at the end of navigate() with the
        // final top entry (executeRestoreState never notifies mid-restore).
    }
    updateBackStackLifecycle();
    return true;
}

bool NavController::navigateUp(){
    return popBackStack();
}

void NavController::addOnDestinationChangedListener(const OnDestinationChangedListener& listener){
    // Dedup only the vector; the dispatch below stays unconditional
    // (androidx informs the listener on every add, duplicate or not).
    if (std::find(mOnDestinationChangedListeners.begin(), mOnDestinationChangedListeners.end(), listener)
            == mOnDestinationChangedListeners.end()) {
        mOnDestinationChangedListeners.push_back(listener);
    }
    // Inform the new listener of the current destination, if any (androidx NavControllerImpl:
    // on add, dispatch the current top entry to just this listener). Dispatch via the just-stored
    // copy: CallbackBase::operator() is non-const, and the stored element is a mutable value.
    if(!mBackStack.empty()){
        NavBackStackEntry* top = mBackStack.back();
        mOnDestinationChangedListeners.back()(*this, *top->getDestination(), top->getArguments());
    }
}
void NavController::removeOnDestinationChangedListener(const OnDestinationChangedListener& listener){
    auto it = std::find(mOnDestinationChangedListeners.begin(), mOnDestinationChangedListeners.end(), listener);
    if(it != mOnDestinationChangedListeners.end()) mOnDestinationChangedListeners.erase(it);
}
bool NavController::dispatchOnDestinationChanged(){
    // androidx dispatchOnDestinationChanged (:676-679): "We never want to leave NavGraphs on
    // the top of the stack" — pop ALL graph entries on top, the root graph included (an empty
    // back stack dispatches nothing).
    while(!mBackStack.empty() && dynamic_cast<NavGraph*>(mBackStack.back()->getDestination())){
        popEntryFromBackStack(mBackStack.back());
    }
    NavBackStackEntry* lastBackStackEntry = mBackStack.empty() ? nullptr : mBackStack.back();
    if(lastBackStackEntry != nullptr){
        mBackStackEntriesToDispatch.push_back(lastBackStackEntry);
    }
    // androidx (:691-698): run the lifecycle update inside the reentrancy guard — a listener
    // (or lifecycle observer) triggering a nested navigate/pop during dispatch accumulates in
    // mBackStackEntriesToDispatch; only the OUTERMOST call delivers, after lifecycles settle.
    mDispatchReentrantCount++;
    updateBackStackLifecycle();
    mDispatchReentrantCount--;
    if(mDispatchReentrantCount == 0){
        std::vector<NavBackStackEntry*> dispatchList = std::move(mBackStackEntriesToDispatch);
        mBackStackEntriesToDispatch.clear();
        for(NavBackStackEntry* entry : dispatchList){
            // androidx iterates its listeners on a CopyOnWriteArrayList — a listener may remove
            // itself during dispatch (NavigationUI's weak-reference-cleared branches do exactly
            // that). Iterate a snapshot: self-removal neither invalidates this loop nor destroys
            // the executing functor (the snapshot's copy keeps the shared functor state alive).
            std::vector<OnDestinationChangedListener> listeners = mOnDestinationChangedListeners;
            for(auto& l : listeners){
                l(*this, *entry->getDestination(), entry->getArguments());
            }
        }
    }
    return lastBackStackEntry != nullptr;
}

// --- V2 nested-graph back stack helpers (androidx NavControllerImpl) ---

void NavController::linkChildToParent(NavBackStackEntry* child, NavBackStackEntry* parent){
    if(!child || !parent) return;
    mChildToParent[child] = parent;
    mParentToChildCount[parent]++;
}

NavBackStackEntry* NavController::unlinkChildFromParent(NavBackStackEntry* child){
    auto it = mChildToParent.find(child);
    if(it == mChildToParent.end()) return nullptr;
    NavBackStackEntry* parent = it->second;
    mChildToParent.erase(it);
    auto cit = mParentToChildCount.find(parent);
    if(cit != mParentToChildCount.end()){
        cit->second--;
        if(cit->second <= 0) mParentToChildCount.erase(cit);
    }
    return parent;
}

NavBackStackEntry* NavController::findBackStackEntry(int destinationId){
    for(NavBackStackEntry* e : mBackStack){
        if(e && e->getDestination() && e->getDestination()->getId() == destinationId) return e;
    }
    return nullptr;
}

void NavController::addEntryToBackStack(NavDestination* /*node*/, Bundle* args, NavBackStackEntry* leafEntry){
    // Collect parent graph entries that need to be on the stack (root -> ... -> immediate parent).
    std::vector<NavBackStackEntry*> hierarchyEntries;
    NavDestination* dest = leafEntry->getDestination();
    while(dest){
        NavGraph* parent = dest->getParent();
        if(!parent) break;
        bool onStack = false;
        for(NavBackStackEntry* e : mBackStack){
            if(e->getDestination() == parent){ onStack = true; break; }
        }
        if(!onStack){
            // Each hierarchy entry owns its OWN copy of args (the leaf owns another): the dtor
            // of every entry deletes its bundle, so sharing one pointer double-frees.
            hierarchyEntries.insert(hierarchyEntries.begin(),
                    new NavBackStackEntry(parent, args ? new Bundle(*args) : nullptr));
        }
        dest = parent;
    }
    // Root graph guarantee: the root graph must be the bottom of the stack — but only if the
    // walk above didn't already collect it (a leaf directly under root => root is in hierarchy).
    bool rootInHierarchy = !hierarchyEntries.empty() && hierarchyEntries.front()->getDestination() == mGraph;
    bool rootOnStack = !mBackStack.empty() && mBackStack.front()->getDestination() == mGraph;
    if(mGraph && !rootInHierarchy && !rootOnStack){
        hierarchyEntries.insert(hierarchyEntries.begin(),
                new NavBackStackEntry(mGraph, args ? new Bundle(*args) : nullptr));
    }
    // Push hierarchy (parent graphs first), then the leaf on top.
    for(NavBackStackEntry* ge : hierarchyEntries) mBackStack.push_back(ge);
    mBackStack.push_back(leafEntry);
    // Link each newly-added entry to its parent graph's entry (increments parentToChildCount).
    auto linkIfHasParent = [this](NavBackStackEntry* e){
        NavGraph* p = e->getDestination()->getParent();
        if(p){
            NavBackStackEntry* pe = findBackStackEntry(p->getId());
            if(pe) linkChildToParent(e, pe);
        }
    };
    for(NavBackStackEntry* e : hierarchyEntries) linkIfHasParent(e);
    linkIfHasParent(leafEntry);
    LOGD("NavController.addEntryToBackStack: stack size=%d", (int)mBackStack.size());
    std::string routes;
    for(NavBackStackEntry* e : mBackStack){
        if(!routes.empty())
            routes += ",";
        routes += (e->getDestination() ? e->getDestination()->getRoute() : "?");
    }
    LOGD("NavController.backStack: [%s]", routes.c_str());
}

void NavController::popEntryFromBackStack(NavBackStackEntry* entry){
    if(mBackStack.empty() || mBackStack.back() != entry) return;
    mBackStack.pop_back();
    unlinkChildFromParent(entry);
    scrubTransitionsInProgress(entry);
    entry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_DESTROY);
    delete entry;
}

void NavController::scrubTransitionsInProgress(NavBackStackEntry* entry){
    for(auto& kv : mNavigatorStates){
        kv.second->mTransitionsInProgress.erase(entry);
    }
}

void NavController::updateBackStackLifecycle(){
    if(mBackStack.empty()) return;
    using S = lifecycle::Lifecycle::State;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        NavBackStackEntry* e = mBackStack[i];
        NavDestination* d = e->getDestination();
        bool isGraph = dynamic_cast<NavGraph*>(d) != nullptr;
        S target;
        if(i == (int)mBackStack.size() - 1){
            target = S::RESUMED;                              // top leaf
        } else if(isGraph && mParentToChildCount.count(e) > 0){
            target = S::STARTED;                              // graph with live children
        } else {
            target = S::CREATED;                              // off-path
        }
        // androidx transition-period capping: an entry in ANY navigator state's
        // transitionsInProgress set cannot pass STARTED until markTransitionComplete —
        // pushWithTransition/popWithTransition hold both the outgoing and the incoming
        // entry there while their transitions run.
        bool transitioning = false;
        for(const auto& kv : mNavigatorStates){
            if(kv.second->getTransitionsInProgress().count(e) != 0){ transitioning = true; break; }
        }
        if(transitioning && target == S::RESUMED) target = S::STARTED;
        // Host first, then the cap — both settle on min(target, target) via updateState.
        e->setCurrentState(target);
        e->setMaxLifecycle(target);
    }
}

void NavController::onTransitionSettle(){
    updateBackStackLifecycle();
}

}//namespace cdroid
