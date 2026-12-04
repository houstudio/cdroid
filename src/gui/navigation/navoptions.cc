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
#include <navigation/navoptions.h>
namespace cdroid{
namespace {
// Java Boolean.hashCode / String.hashCode conventions (androidx mixes fields with 31).
int javaBoolHash(bool b){ return b ? 1231 : 1237; }
int javaStringHash(const std::string& s){
    int h = 0;
    for(char c : s) h = 31 * h + c;
    return h;
}
}//anonymous

void NavOptions::addPopAnimationsToIntent(Intent& intent,NavOptions* navOptions) {
    if (navOptions != nullptr) {
        //intent.putExtra(KEY_NAV_OPTIONS, navOptions->toBundle());
    }
}

void NavOptions::applyPopAnimationsToPendingTransition(Activity& activity) {
    /*Intent intent = activity.getIntent();
    ... (Android pending transition; stubbed in CDROID) */
}

NavOptions::NavOptions(int launchMode, const std::string& popUpTo, bool popUpToInclusive,
        int enterAnim, int exitAnim, int popEnterAnim, int popExitAnim, int popUpToId)
    : NavOptions(launchMode, popUpTo, popUpToInclusive, enterAnim, exitAnim,
                 popEnterAnim, popExitAnim, false, false, popUpToId){}

NavOptions::NavOptions(int launchMode, const std::string& popUpTo, bool popUpToInclusive,
        int enterAnim, int exitAnim, int popEnterAnim, int popExitAnim,
        bool shouldRestoreState, bool shouldPopUpToSaveState, int popUpToId) {
    mLaunchMode = launchMode;
    mPopUpTo = popUpTo;
    mPopUpToId = popUpToId;
    mPopUpToInclusive = popUpToInclusive;
    mEnterAnim = enterAnim;
    mExitAnim = exitAnim;
    mPopEnterAnim = popEnterAnim;
    mPopExitAnim = popExitAnim;
    mShouldRestoreState = shouldRestoreState;
    mShouldPopUpToSaveState = shouldPopUpToSaveState;
}

bool NavOptions::shouldLaunchSingleTop() const{
    return (mLaunchMode & LAUNCH_SINGLE_TOP) != 0;
}

bool NavOptions::shouldLaunchDocument() const{
    return (mLaunchMode & LAUNCH_DOCUMENT) != 0;
}

bool NavOptions::shouldClearTask() const{
    return (mLaunchMode & LAUNCH_CLEAR_TASK) != 0;
}

// getPopUpTo() moved inline into navoptions.h as the Int popUpToId accessor (androidx
// deprecated getPopUpTo(): Int = popUpToId); the route-string accessor is getPopUpToRoute().

bool NavOptions::isPopUpToInclusive() const{
    return mPopUpToInclusive;
}

int NavOptions::getEnterAnim() const{
    return mEnterAnim;
}

int NavOptions::getExitAnim() const{
    return mExitAnim;
}

int NavOptions::getPopEnterAnim() const{
    return mPopEnterAnim;
}

int NavOptions::getPopExitAnim() const{
    return mPopExitAnim;
}

Bundle* NavOptions::toBundle() {
    Bundle* b = new Bundle();
    b->putInt(KEY_LAUNCH_MODE, mLaunchMode);
    b->putString(KEY_POP_UP_TO, mPopUpTo);
    b->putBoolean(KEY_POP_UP_TO_INCLUSIVE, mPopUpToInclusive);
    b->putInt(KEY_ENTER_ANIM, mEnterAnim);
    b->putInt(KEY_EXIT_ANIM, mExitAnim);
    b->putInt(KEY_POP_ENTER_ANIM, mPopEnterAnim);
    b->putInt(KEY_POP_EXIT_ANIM, mPopExitAnim);
    return b;
}

bool NavOptions::equals(const NavOptions& other) const{
    // androidx (:185-216) value-compares every field; the launchMode int carries the three
    // boolean flags androidx compares individually.
    return mLaunchMode == other.mLaunchMode
        && mShouldRestoreState == other.mShouldRestoreState
        && mPopUpToId == other.mPopUpToId
        && mPopUpTo == other.mPopUpTo
        && mPopUpToInclusive == other.mPopUpToInclusive
        && mShouldPopUpToSaveState == other.mShouldPopUpToSaveState
        && mEnterAnim == other.mEnterAnim && mExitAnim == other.mExitAnim
        && mPopEnterAnim == other.mPopEnterAnim && mPopExitAnim == other.mPopExitAnim;
}

int NavOptions::hashCode() const{
    int h = javaBoolHash(shouldLaunchSingleTop());
    h = 31 * h + javaBoolHash(shouldRestoreState());
    h = 31 * h + mPopUpToId;
    h = 31 * h + javaStringHash(mPopUpTo);
    h = 31 * h + javaBoolHash(mPopUpToInclusive);
    h = 31 * h + javaBoolHash(mShouldPopUpToSaveState);
    h = 31 * h + mEnterAnim;
    h = 31 * h + mExitAnim;
    h = 31 * h + mPopEnterAnim;
    h = 31 * h + mPopExitAnim;
    return h;
}

std::string NavOptions::toString() const{
    // androidx (:218-261) debug rendering.
    std::string s = "NavOptions(";
    if(shouldLaunchSingleTop()) s += "launchSingleTop ";
    if(shouldRestoreState()) s += "restoreState ";
    if(!mPopUpTo.empty()){
        s += "popUpTo(" + mPopUpTo;
        if(mPopUpToInclusive) s += " inclusive";
        if(mShouldPopUpToSaveState) s += " saveState";
        s += ") ";
    }else if(mPopUpToId != -1){
        char buf[64];
        snprintf(buf, sizeof(buf), "popUpTo(0x%x%s%s) ", mPopUpToId,
                 mPopUpToInclusive ? " inclusive" : "", mShouldPopUpToSaveState ? " saveState" : "");
        s += buf;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "anim(enterAnim=0x%x exitAnim=0x%x popEnterAnim=0x%x popExitAnim=0x%x)",
             mEnterAnim, mExitAnim, mPopEnterAnim, mPopExitAnim);
    s += buf;
    s += ")";
    return s;
}

NavOptions* NavOptions::fromBundle(const Bundle& b) {
    return nullptr; // CDROID: Bundle getXxx throws on missing key; restore not used yet.
}

NavOptions::Builder::Builder() {}

NavOptions::Builder& NavOptions::Builder::setLaunchSingleTop(bool singleTop) {
    if (singleTop)
        mLaunchMode |= LAUNCH_SINGLE_TOP;
    else
        mLaunchMode &= ~LAUNCH_SINGLE_TOP;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setLaunchDocument(bool launchDocument) {
    if (launchDocument)
        mLaunchMode |= LAUNCH_DOCUMENT;
    else
        mLaunchMode &= ~LAUNCH_DOCUMENT;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setClearTask(bool clearTask) {
    if (clearTask)
        mLaunchMode |= LAUNCH_CLEAR_TASK;
    else
        mLaunchMode &= ~LAUNCH_CLEAR_TASK;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopUpTo(const std::string& destinationId, bool inclusive) {
    mPopUpTo = destinationId;
    mPopUpToId = -1; // mutually exclusive with the id form
    mPopUpToInclusive = inclusive;
    // androidx JvmOverloads assigns popUpToSaveState = saveState (default false) on EVERY
    // setPopUpTo call — leaving the flag untouched here leaked a saveState=true configured
    // earlier on the same Builder into later 2-arg calls.
    mShouldPopUpToSaveState = false;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopUpTo(const std::string& route, bool inclusive, bool saveState) {
    mPopUpTo = route;
    mPopUpToId = -1; // mutually exclusive with the id form
    mPopUpToInclusive = inclusive;
    mShouldPopUpToSaveState = saveState;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopUpTo(int destinationId, bool inclusive) {
    mPopUpToId = destinationId;
    mPopUpTo.clear(); // mutually exclusive with the route form
    mPopUpToInclusive = inclusive;
    // androidx JvmOverloads: every setPopUpTo assigns the saveState flag (default false).
    mShouldPopUpToSaveState = false;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopUpTo(int destinationId, bool inclusive, bool saveState) {
    mPopUpToId = destinationId;
    mPopUpTo.clear(); // mutually exclusive with the route form
    mPopUpToInclusive = inclusive;
    mShouldPopUpToSaveState = saveState;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setRestoreState(bool restoreState) {
    mShouldRestoreState = restoreState;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setEnterAnim(int enterAnim) {
    mEnterAnim = enterAnim;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setExitAnim(int exitAnim) {
    mExitAnim = exitAnim;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopEnterAnim(int popEnterAnim) {
    mPopEnterAnim = popEnterAnim;
    return *this;
}

NavOptions::Builder& NavOptions::Builder::setPopExitAnim(int popExitAnim) {
    mPopExitAnim = popExitAnim;
    return *this;
}

NavOptions* NavOptions::Builder::build() {
    return new NavOptions(mLaunchMode, mPopUpTo, mPopUpToInclusive,
        mEnterAnim, mExitAnim, mPopEnterAnim, mPopExitAnim,
        mShouldRestoreState, mShouldPopUpToSaveState, mPopUpToId);
}

}/*endof namespace*/
