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
#include <core/cdroidefs.h>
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
class NavUri;

class CDROID_PUBLIC_API NavDeepLink{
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
    // androidx argumentsNames (:84): the placeholder names declared by the pattern — path
    // AND query AND fragment (NavDestination.addDeepLink's missing-required-arguments
    // validation needs the union).
    const std::vector<std::string>& getArgumentNames() const { return mAllArgNames; }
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
    /* androidx query/fragment machinery (NavDeepLink.kt:63-84, 174-215, 220-330, 741-790,
     * 905-914): the path regex only TOLERATES a query/fragment in its tail — the pattern's
     * query section ("?{arg}" / "?key={arg}") and fragment ("#{arg}") are matched
     * separately, per query parameter, with their own value regexes. Without this, every
     * query/fragment placeholder stayed unset and the required-argument check rejected the
     * whole match (the NavDeepLink gui_test regressions, 2026-10-07). */
    struct CDROID_PUBLIC_API ParamQuery {
        std::vector<std::string> argNames;   // {placeholders} in this param's value pattern
        std::string paramRegex;              // regex for the param VALUE ("" = literal empty)
    };
    void parseQuery();
    void parseFragment();
    bool getMatchingQueryArguments(const NavUri& uri, Bundle* out,
                                   const std::map<std::string, NavArgument*>& arguments) const;
    void getMatchingUriFragment(const std::string& fragment, Bundle* out,
                                const std::map<std::string, NavArgument*>& arguments) const;
    bool parseInputParams(const std::vector<std::string>& inputParams, const ParamQuery& stored,
                          Bundle* out, const std::map<std::string, NavArgument*>& arguments) const;
    /* androidx parseArgument (:373-378): a value routes through its declared NavType's
     * parseValue (throws on a bad value — callers treat that as a non-match); an undeclared
     * argument stays a string. */
    static void parseArgumentInto(Bundle* out, const std::string& name, const std::string& value,
                                  const NavArgument* argument);
    std::string mUriPattern;
    std::string mAction;
    std::string mMimeType;
    std::regex mRegex;
    bool mHasUriRegex = false;
    std::regex mMimeRegex;
    bool mHasMimeRegex = false;
    std::vector<std::string> mArgNames;
    std::vector<std::string> mAllArgNames;   // path + query + fragment placeholder names
    bool mIsParameterizedQuery = false;      // pattern has a query section (QUERY_PATTERN)
    bool mIsSingleQueryParamValueOnly = false; // "?{arg}": the whole query is one value
    std::map<std::string, ParamQuery> mQueryArgsMap;
    std::vector<std::string> mFragArgs;
    std::string mFragRegex;
    // androidx NavDeepLink.isExactDeepLink (:734) is computed on the BUILT PATH REGEX (no
    // wildcard, no path placeholder) — a query-only-placeholder pattern is exact there.
    bool mIsExactDeepLink = true;
    int mStaticPathSegments = 0;
};

}//namespace cdroid
#endif/*__NAV_DEEPLINK_H__*/
