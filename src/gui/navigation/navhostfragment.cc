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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (widgetex_styleable.h is this TU's first cdroid header)
#include <widgetEx/widgetex_styleable.h>
#include <navigation/navhostfragment.h>
#include <navigation/navigation.h>
#include <navigation/fragmentnavigator.h>
#include <navigation/dialogfragmentnavigator.h>
#include <navigation/activitynavigator.h>
#include <navigation/navigatorprovider.h>
#include <navigation/navgraph.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmentfactory.h>
#include <widget/framelayout.h>

namespace cdroid{

NavHostFragment::NavHostFragment(int graphResId) : mGraphResId(graphResId){}

NavHostFragment::~NavHostFragment(){
    delete mNavController;
}

void NavHostFragment::onCreate(Bundle* savedInstanceState){
    Fragment::onCreate(savedInstanceState);
    mNavController = onCreateNavController();
    if(mNavController){
        mNavController->setLifecycleOwner(this);
        // androidx NavHostFragment.onCreate (NavHostFragment.kt:85): the controller shares the
        // host fragment's ViewModelStore — the old code never wired it, so the controller-level
        // store stayed null.
        mNavController->setViewModelStore(&getViewModelStore());
        // androidx findContainerId (NavHostFragment.kt:245-253): an id-less NavHostFragment
        // falls back to R.id.nav_host_fragment_container — "We specifically can't use
        // View.NO_ID ... so we need to make sure we return a valid ID".
        mContainerId = getId() != 0 ? getId() : (int)internal::R::id::nav_host_fragment_container;
        // Register the FragmentNavigator bound to this host's child FragmentManager.
        FragmentNavigator* fragNav = new FragmentNavigator(getChildFragmentManager(), mContainerId);
        mNavController->getNavigatorProvider()->addNavigator(fragNav);
        // Register the DialogFragmentNavigator for <dialog> destinations (androidx NavHostFragment
        // registers both "fragment" and "dialog" navigators).
        DialogFragmentNavigator* dialogNav = new DialogFragmentNavigator(getContext(), getChildFragmentManager());
        mNavController->getNavigatorProvider()->addNavigator(dialogNav);
        // Register the ActivityNavigator for <activity> destinations (androidx cross-Activity nav).
        // CDROID maps Activity to Window; navigate() builds the Intent and calls Context.startActivity,
        // a no-op seam until the className->Window-factory + launch wiring is added.
        ActivityNavigator* activityNav = new ActivityNavigator(getContext(), getActivity());
        mNavController->getNavigatorProvider()->addNavigator(activityNav);
    }
    // Apply the graph captured at construction, auto-navigating to its startDestination (androidx
    // reads app:navGraph in onInflate and calls setGraph in onCreate). setGraph -> navigate ->
    // FragmentNavigator.navigate -> child-FM commit is now DEFERRED: it posts to the host Handler
    // and runs on the next main-loop iteration, by which time onCreateView has built the child
    // container (the parent drives this fragment CREATED -> VIEW_CREATED -> ... synchronously
    // inside its moveToExpectedState, before the looper runs the posted commit).
    if(mGraphResId != 0 && !mGraphLoaded && mNavController){
        mGraphLoaded = true;
        mNavController->setGraph(mGraphResId, mStartDestinationArgs);
    }
}

NavHostFragment* NavHostFragment::create(int graphResId, Bundle* startDestinationArgs){
    // androidx companion create(graphResId, startDestinationArgs) (NavHostFragment.kt:372-394):
    // the args ride along in the fragment's arguments; CDROID stores the borrowed pointer and
    // hands it to setGraph alongside the graph ref.
    NavHostFragment* host = new NavHostFragment(graphResId);
    host->mStartDestinationArgs = startDestinationArgs;
    return host;
}

NavController* NavHostFragment::findNavController(Fragment* fragment){
    // androidx companion findNavController(fragment) (:336-362): walk the parent chain for a
    // NavHostFragment; on the way, any fragment's view carrying the controller tag resolves it.
    for(Fragment* f = fragment; f != nullptr; f = f->getParentFragment()){
        if(auto* host = dynamic_cast<NavHostFragment*>(f)){
            return host->getNavController();
        }
        if(View* v = f->getView()){
            if(NavController* controller = Navigation::getViewNavController(v)){
                return controller;
            }
        }
    }
    return nullptr;
}

void NavHostFragment::onResume(){
    Fragment::onResume();
}

NavController* NavHostFragment::onCreateNavController(){
    return new NavController(getContext());
}

cdroid::View* NavHostFragment::onCreateView(cdroid::LayoutInflater* inflater,
                                            cdroid::ViewGroup* /*container*/,
                                            cdroid::Bundle* /*savedInstanceState*/){
    // The NavHost's own view is a FrameLayout that serves as the container for the
    // child Fragments FragmentNavigator swaps in (identified by this Fragment's id).
    // androidx: FrameLayout(inflater.context)
    cdroid::FrameLayout* view = new cdroid::FrameLayout(inflater->getContext());
    view->setId(mContainerId != 0 ? mContainerId : getId());
    return view;
}

void NavHostFragment::onViewCreated(View* view, Bundle* savedInstanceState){
    Fragment::onViewCreated(view, savedInstanceState);
    // Publish this host's NavController on the host View so any descendant — e.g. a button
    // inside a destination Fragment swapped in by FragmentNavigator — resolves it through
    // Navigation::findNavController(view) (androidx NavHostFragment.onViewCreated).
    Navigation::setViewNavController(view, mNavController);
    // Also publish it on any ancestor whose id equals this NavHost's id. When the host sits in
    // a container tagged with the fragment's id (the XML/FragmentContainerView and programmatic
    // add cases), this lets callers outside the host's own subtree — siblings of the NavHost —
    // find the same controller. The view is already attached to its container by this point
    // (FragmentStateManager addView runs before performViewCreated), so the parent chain is live.
    ViewGroup* parent = view->getParent();
    while(parent != nullptr){
        if(parent->getId() == getId()){
            Navigation::setViewNavController(parent, mNavController);
        }
        parent = parent->getParent();
    }
}

void NavHostFragment::onDestroyView(){
    // Tear down the tags published in onViewCreated: clear the controller from any id-matching
    // ancestor, but only when that ancestor still carries *this* controller (a newer host may
    // have superseded it). The host View's own tag is dropped together with the View. Note the
    // CDROID state machine detaches the view (removeView) before performDestroyView, so by here
    // getView()->getParent() is usually null and this walk is a harmless no-op — matching the
    // androidx shape rather than its exact firing point.
    View* view = getView();
    if(view != nullptr){
        ViewGroup* parent = view->getParent();
        while(parent != nullptr){
            if(parent->getId() == getId()
                    && Navigation::getViewNavController(parent) == mNavController){
                Navigation::setViewNavController(parent, nullptr);
            }
            parent = parent->getParent();
        }
    }
    Fragment::onDestroyView();
}

void NavHostFragment::setGraph(NavGraph* graph){
    if(mNavController && graph) mNavController->setGraph(graph);
}

}//namespace cdroid
