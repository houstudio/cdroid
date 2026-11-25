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
#ifndef __NAV_OPTIONS_H__
#define __NAV_OPTIONS_H__
#include <core/cdroidefs.h>
#include <core/bundle.h>
#include <string>
namespace cdroid{
class Window;
class Intent;
typedef Window Activity;
class CDROID_PUBLIC_API NavOptions {
private:
    static constexpr const char*const KEY_LAUNCH_MODE = "launchMode";
    static constexpr const char*const KEY_POP_UP_TO = "popUpTo";
    static constexpr const char*const KEY_POP_UP_TO_INCLUSIVE = "popUpToInclusive";
    static constexpr const char*const KEY_ENTER_ANIM = "enterAnim";
    static constexpr const char*const KEY_EXIT_ANIM = "exitAnim";
    static constexpr const char*const KEY_POP_ENTER_ANIM = "popEnterAnim";
    static constexpr const char*const KEY_POP_EXIT_ANIM = "popExitAnim";
public:
    static constexpr int LAUNCH_SINGLE_TOP = 0x1;
    static constexpr int LAUNCH_DOCUMENT = 0x2;
    static constexpr int LAUNCH_CLEAR_TASK = 0x4;
private:
    int mLaunchMode;
    bool mPopUpToInclusive;
    std::string mPopUpTo;            // also serves as popUpToRoute (modern)
    int mPopUpToId = -1;             // popUpTo by destination id (-1 = none); mutually exclusive with mPopUpTo
    // androidx NavOptions.android.kt:274-280: the four anims default to -1 ("-1 if none"), not 0.
    int mEnterAnim = -1;
    int mExitAnim = -1;
    int mPopEnterAnim = -1;
    int mPopExitAnim = -1;
    bool mShouldRestoreState = false;
    bool mShouldPopUpToSaveState = false;
    Bundle* toBundle();
    static NavOptions* fromBundle(const Bundle& b);
public:
    class Builder;
    static void addPopAnimationsToIntent(Intent& intent, NavOptions* navOptions);
    static void applyPopAnimationsToPendingTransition(Activity& activity);
    NavOptions(int launchMode, const std::string& popUpTo, bool popUpToInclusive,
        int enterAnim, int exitAnim, int popEnterAnim, int popExitAnim,
        int popUpToId = -1);
    NavOptions(int launchMode, const std::string& popUpTo, bool popUpToInclusive,
        int enterAnim, int exitAnim, int popEnterAnim, int popExitAnim,
        bool shouldRestoreState, bool shouldPopUpToSaveState, int popUpToId = -1);
    bool shouldLaunchSingleTop() const;
    bool shouldLaunchDocument() const;
    bool shouldClearTask() const;
    // androidx deprecated getPopUpTo() (NavOptions.android.kt:79-81): the Int accessor for
    // popUpToId. The route-string form is getPopUpToRoute(); the old CDROID getPopUpTo()
    // returned the route under the same name — ported code read different data.
    int getPopUpTo() const { return mPopUpToId; }
    bool isPopUpToInclusive() const;
    int getEnterAnim() const;
    int getExitAnim() const;
    int getPopEnterAnim() const;
    int getPopExitAnim() const;
    bool shouldRestoreState() const { return mShouldRestoreState; }
    bool shouldPopUpToSaveState() const { return mShouldPopUpToSaveState; }
    const std::string& getPopUpToRoute() const { return mPopUpTo; }
    int getPopUpToId() const { return mPopUpToId; }
    // androidx equals/hashCode/toString (NavOptions.android.kt:185-261): value semantics over
    // all fields (popUpToRouteClass/object have no C++ face — noted omission).
    bool equals(const NavOptions& other) const;
    int hashCode() const;
    std::string toString() const;
};

class CDROID_PUBLIC_API NavOptions::Builder {
    int mLaunchMode = 0;
    std::string mPopUpTo;
    int mPopUpToId = -1;
    bool mPopUpToInclusive = false;
    // androidx Builder anims also default to -1 (NavOptions.android.kt:274-280).
    int mEnterAnim = -1;
    int mExitAnim = -1;
    int mPopEnterAnim = -1;
    int mPopExitAnim = -1;
    bool mShouldRestoreState = false;
    bool mShouldPopUpToSaveState = false;
public:
    Builder();
    Builder& setLaunchSingleTop(bool singleTop);
    Builder& setLaunchDocument(bool launchDocument);
    Builder& setClearTask(bool clearTask);
    Builder& setPopUpTo(const std::string& destinationId, bool inclusive);
    Builder& setPopUpTo(const std::string& route, bool inclusive, bool saveState);
    Builder& setPopUpTo(int destinationId, bool inclusive);
    Builder& setPopUpTo(int destinationId, bool inclusive, bool saveState);
    Builder& setRestoreState(bool restoreState);
    Builder& setEnterAnim(int enterAnim);
    Builder& setExitAnim(int exitAnim);
    Builder& setPopEnterAnim(int popEnterAnim);
    Builder& setPopExitAnim(int popExitAnim);
    NavOptions* build();
};

}/*endof namespace*/
#endif/*__NAV_OPTIONS_H__*/
