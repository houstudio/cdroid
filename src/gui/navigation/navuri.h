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
#ifndef __NAVURI_H__
#define __NAVURI_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation.NavUri (actual type = android.net.Uri). Platform-agnostic
 * URI (path?query#fragment) with segment/query-parameter access. NOTE: NavDeepLink does
 * its own regex matching — this class is currently consumed only via encode/decode (the
 * NavType string serialization); the parse side is ported for parity with android.net.Uri
 * (decoded accessors, '='-less query components, scheme-before-first-slash).
 *********************************************************************************/
#include <string>
#include <vector>
#include <map>
#include <set>
namespace cdroid{

class CDROID_PUBLIC_API NavUri{
public:
    explicit NavUri(const std::string& uriString);
    const std::string& getFragment() const { return mFragment; }
    const std::string& getQuery() const { return mQuery; }
    const std::vector<std::string>& getPathSegments() const { return mPathSegments; }
    std::vector<std::string> getQueryParameters(const std::string& key) const;
    // android.net.Uri.getQueryParameterNames(): the decoded key set (NavUri.kt:31).
    std::set<std::string> getQueryParameterNames() const;
    const std::string& toString() const { return mUri; }
    static NavUri* parse(const std::string& s){ return new NavUri(s); }
    // androidx NavUriUtils.encode/decode (percent-coding): unreserved = letters, digits and
    // "_-!.~'()*" (android.net.Uri.encode's default keep-set); everything else becomes %XX.
    static std::string encode(const std::string& s);
    static std::string decode(const std::string& s);
private:
    std::string mUri;
    std::string mPath;
    std::string mQuery;
    std::string mFragment;
    std::vector<std::string> mPathSegments;
    std::map<std::string, std::vector<std::string>> mQueryParams;
};

}//namespace cdroid
#endif
