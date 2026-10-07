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
#ifndef __NAV_DEEPLINK_H__
#define __NAV_DEEPLINK_H__
/*********************************************************************************
 * Port of androidx.navigation.NavDeepLink (rewritten). Compiles a uriPattern
 * with {arg} placeholders into a regex; matches() tests a uri, getMatchingArguments()
 * extracts placeholder values (typed via NavArgument when provided).
 * Keeps the legacy (string)-only overloads so existing navdestination.cc compiles.
 *********************************************************************************/
#include <string>
#include <vector>
#include <map>
#include <regex>
#include <core/bundle.h>
namespace cdroid{

class NavArgument;

class NavDeepLink{
public:
    explicit NavDeepLink(const std::string& uriPattern);
    // androidx primary ctor (NavDeepLink.kt:45-56): uriPattern/action/mimeType, any of which
    // may be absent (C++ face: empty string = null). At least one must be set (Builder.build()
    // requires it).
    NavDeepLink(const std::string& uriPattern, const std::string& action, const std::string& mimeType);
    const std::string& getUriPattern() const { return mUriPattern; }
    const std::string& getAction() const { return mAction; }
    const std::string& getMimeType() const { return mMimeType; }
    bool isExactDeepLink() const;
    bool matches(const std::string& deepLink) const;
    // androidx matches(NavDeepLinkRequest) (:126-130) — a field absent on the LINK matches
    // anything; a field present on the link but absent on the REQUEST never matches.
    bool matchesRequest(const std::string& uri, const std::string& action, const std::string& mimeType) const;
    // androidx getMimeTypeMatchRating (:152-157): -1 when this link has no mime or it does not
    // match; otherwise the MimeType rating — type equal +2, subtype equal +1 (0..3).
    int getMimeTypeMatchRating(const std::string& mimeType) const;
    // androidx argumentsNames: the placeholder names declared by the pattern (used by
    // NavDestination.addDeepLink's missing-required-arguments validation).
    const std::vector<std::string>& getArgumentNames() const { return mArgNames; }
    // Ordering key for best-match comparison (androidx DeepLinkMatch.matchingPathSegments):
    // the count of STATIC path segments in the pattern. The path part only — query/fragment
    // placeholders do not count.
    int getStaticPathSegmentCount() const { return mStaticPathSegments; }
    // Legacy: no type map; placeholders returned as strings.
    Bundle* getMatchingArguments(const std::string& deepLink);
    // Modern: typed extraction via the destination's arguments map.
    Bundle* getMatchingArguments(const std::string& deepLink,
                                 const std::map<std::string, NavArgument*>& arguments) const;
private:
    void buildRegex(const std::string& pattern);
    void parseMime();
    std::string mUriPattern;
    std::string mAction;
    std::string mMimeType;
    std::regex mRegex;
    bool mHasUriRegex = false;
    std::regex mMimeRegex;
    bool mHasMimeRegex = false;
    std::vector<std::string> mArgNames;
    // androidx NavDeepLink.isExactDeepLink (:734) is computed on the BUILT PATH REGEX (no
    // wildcard, no path placeholder) — a query-only-placeholder pattern is exact there.
    bool mIsExactDeepLink = true;
    int mStaticPathSegments = 0;
};

}//namespace cdroid
#endif/*__NAV_DEEPLINK_H__*/
