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
#include <navigation/navdeeplink.h>
#include <navigation/navargument.h>
#include <navigation/navtype.h>
#include <navigation/navuri.h>
#include <stdexcept>

namespace cdroid{

NavDeepLink::NavDeepLink(const std::string& uriPattern) : NavDeepLink(uriPattern, std::string(), std::string()){
}

NavDeepLink::NavDeepLink(const std::string& uriPattern, const std::string& action, const std::string& mimeType)
    : mUriPattern(uriPattern), mAction(action), mMimeType(mimeType){
    if(mUriPattern.empty() && mAction.empty() && mMimeType.empty()){
        throw std::invalid_argument("Deep link must have an uri, action, or mimeType");
    }
    // androidx init { parsePath(); parseMime() } — parsePath only builds a regex when a uri
    // pattern exists; an action/mimeType-only link matches every uri. parseQuery/parseFragment
    // (androidx lazy vals :71-84) decompose the pattern's query/fragment sections.
    if(!mUriPattern.empty()){
        buildRegex(uriPattern);
        parseQuery();
        parseFragment();
        mAllArgNames = mArgNames;
        for(const auto& kv : mQueryArgsMap)
            mAllArgNames.insert(mAllArgNames.end(), kv.second.argNames.begin(), kv.second.argNames.end());
        mAllArgNames.insert(mAllArgNames.end(), mFragArgs.begin(), mFragArgs.end());
    }
    parseMime();
}

void NavDeepLink::buildRegex(const std::string& pattern){
    // Convert {arg} placeholders into capture groups; escape regex metacharacters. The path
    // part ends at the first '?' or '#' (androidx NavDeepLink.parsePath :722-737): the regex
    // is built from the path prefix and closed with "($|(\?(.)*)|(#(.)*))" — end of string, or
    // a query string, or a fragment, each with anything after it. The old hard '$' anchor
    // rejected every URI carrying a query or fragment, so those never matched.
    static const std::string kSpecial = "\\^$.|?*+()[]";
    std::string pathPart = pattern;
    const size_t tail = pattern.find_first_of("?#");
    if(tail != std::string::npos) pathPart = pattern.substr(0, tail);
    // androidx isExactDeepLink (:734) = the built path regex has no wildcard and no path
    // placeholder: no '{' and no '*' in the PATH portion (query placeholders don't count).
    mIsExactDeepLink = pathPart.find('{') == std::string::npos
                    && pathPart.find('*') == std::string::npos;
    // Static (non-placeholder) path segments — the DeepLinkMatch ordering key.
    std::vector<std::string> segs;
    std::string cur;
    for(char ch : pathPart){
        if(ch == '/'){ segs.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    segs.push_back(cur);
    for(const std::string& seg : segs){
        if(!seg.empty() && seg.find('{') == std::string::npos) mStaticPathSegments++;
    }
    std::string regexStr = "^";
    for(size_t i = 0; i < pathPart.size();){
        char c = pathPart[i];
        if(c == '{'){
            size_t end = pathPart.find('}', i);
            if(end != std::string::npos){
                mArgNames.push_back(pathPart.substr(i + 1, end - i - 1));
                regexStr += "([^/#?]+)";
                i = end + 1;
                continue;
            }
        }
        if(kSpecial.find(c) != std::string::npos) regexStr += '\\';
        regexStr += c;
        i++;
    }
    regexStr += "($|(\\?(.)*)|(#(.)*))";
    // androidx compiles the path pattern with RegexOption.IGNORE_CASE (:61); CDROID carries a
    // single pattern object, so the whole matcher is case-insensitive (query/fragment too).
    mRegex = std::regex(regexStr, std::regex::icase);
    mHasUriRegex = true;
}

bool NavDeepLink::isExactDeepLink() const{
    return mIsExactDeepLink;
}

bool NavDeepLink::matches(const std::string& deepLink) const{
    try{
        return mHasUriRegex && std::regex_match(deepLink, mRegex);
    }catch(...){
        return false;
    }
}

bool NavDeepLink::matchesRequest(const std::string& uri, const std::string& action,
                                 const std::string& mimeType) const{
    // matchUri (:134-140): a link without a uri pattern matches any request; a request without
    // a uri never matches a link that has one.
    if(mHasUriRegex){
        if(uri.empty()) return false;
        try{
            if(!std::regex_match(uri, mRegex)) return false;
        }catch(...){
            return false;
        }
    }
    // matchAction (:142-148): exact string equality.
    if(!mAction.empty()){
        if(action.empty() || action != mAction) return false;
    }
    // matchMimeType (:150-156).
    if(mHasMimeRegex){
        if(mimeType.empty()) return false;
        try{
            if(!std::regex_match(mimeType, mMimeRegex)) return false;
        }catch(...){
            return false;
        }
    }
    return true;
}

void NavDeepLink::parseMime(){
    // androidx parseMime (:800-813): validate "type/subtype", then build
    // ^(type|[\s\S]+)/(subtype|[\s\S]+)$ where a "*" component matches anything.
    if(mMimeType.empty()) return;
    static const std::regex kMimeShape("^[\\s\\S]+/[\\s\\S]+$");
    if(!std::regex_match(mMimeType, kMimeShape)){
        throw std::invalid_argument("The given mimeType " + mMimeType
                + " does not match to required \"type/subtype\" format");
    }
    const size_t slash = mMimeType.find('/');
    const std::string type = mMimeType.substr(0, slash);
    const std::string subType = mMimeType.substr(slash + 1);
    static const std::string kSpecial = "\\^$.|?*+()[]";
    auto component = [](const std::string& part)->std::string{
        if(part == "*") return "[\\s\\S]+"; // wildcard component matches anything
        std::string out;
        for(char c : part){
            if(kSpecial.find(c) != std::string::npos) out += '\\';
            out += c;
        }
        return out;
    };
    mMimeRegex = std::regex("^(" + component(type) + "|[\\s\\S]+)/(" + component(subType) + "|[\\s\\S]+)$");
    mHasMimeRegex = true;
}

int NavDeepLink::getMimeTypeMatchRating(const std::string& mimeType) const{
    // androidx (:152-157): -1 without a pattern or on mismatch; otherwise MimeType.compareTo —
    // type equal +2, subtype equal +1.
    if(!mHasMimeRegex) return -1;
    try{
        if(!std::regex_match(mimeType, mMimeRegex)) return -1;
    }catch(...){
        return -1;
    }
    int rating = 0;
    const size_t slash = mMimeType.find('/');
    const std::string type = mMimeType.substr(0, slash);
    const std::string subType = mMimeType.substr(slash + 1);
    const size_t reqSlash = mimeType.find('/');
    const std::string reqType = mimeType.substr(0, reqSlash);
    const std::string reqSubType = mimeType.substr(reqSlash + 1);
    if(type == reqType) rating += 2;
    if(subType == reqSubType) rating += 1;
    return rating;
}

Bundle* NavDeepLink::getMatchingArguments(const std::string& deepLink){
    return getMatchingArguments(deepLink, std::map<std::string, NavArgument*>());
}

Bundle* NavDeepLink::getMatchingArguments(const std::string& deepLink,
                                          const std::map<std::string, NavArgument*>& arguments) const{
    std::smatch sm;
    if(!std::regex_match(deepLink, sm, mRegex)) return nullptr;
    Bundle* result = new Bundle();
    // androidx getMatchingArguments (:174-197): path groups first, then the query params of a
    // parameterized pattern, then the (optional) fragment; the typed parses are wrapped in
    // try/catch(IllegalArgumentException) and a bad value means NO arguments (no match).
    try{
        for(size_t i = 0; i < mArgNames.size() && (i + 1) < sm.size(); i++){
            auto it = arguments.find(mArgNames[i]);
            parseArgumentInto(result, mArgNames[i], sm[i + 1].str(),
                              it != arguments.end() ? it->second : nullptr);
        }
        NavUri* uri = NavUri::parse(deepLink);
        if(mIsParameterizedQuery
                && !getMatchingQueryArguments(*uri, result, arguments)){
            delete uri;
            delete result;
            return nullptr;
        }
        // "no match on optional fragment should not prevent a link from matching otherwise"
        // (androidx :187) — fragment extraction never fails the match; a required fragment
        // arg left unset is caught by the required check below.
        getMatchingUriFragment(uri->getFragment(), result, arguments);
        delete uri;
    }catch(const std::exception&){
        delete result;
        return nullptr;
    }
    // androidx NavDeepLink.getMatchingArguments (:190-193): a pattern match that leaves a
    // REQUIRED argument (non-nullable, no default value) unset produces NO arguments — the
    // deep link does not match.
    for(const auto& kv : arguments){
        const NavArgument* argument = kv.second;
        if(argument && !argument->isNullable() && !argument->isDefaultValuePresent()
                && !result->containsKey(kv.first)){
            delete result;
            return nullptr;
        }
    }
    return result;
}

/* androidx parseArgument (NavDeepLink.kt:373-378): every value routes through its declared
 * NavType's parseValue — ReferenceType is an int, not a string. An undeclared argument
 * stays a string. Throws on a bad value (callers treat that as a non-match). */
void NavDeepLink::parseArgumentInto(Bundle* out, const std::string& name, const std::string& value,
                                    const NavArgument* argument){
    if(argument){
        switch(argument->getType()){
            case NavTypeKind::INT:        out->putInt(name,    IntType().parseValue(value)); break;
            case NavTypeKind::LONG:       out->putLong(name,   LongType().parseValue(value)); break;
            case NavTypeKind::FLOAT:      out->putFloat(name,  FloatType().parseValue(value)); break;
            case NavTypeKind::BOOL:       out->putBoolean(name, BoolType().parseValue(value)); break;
            case NavTypeKind::REFERENCE:  out->putInt(name,    ReferenceType().parseValue(value)); break;
            default:                      out->putString(name, value); break;
        }
    }else{
        out->putString(name, value);
    }
}

/* androidx parseQuery (NavDeepLink.kt:741-790): decompose the PATTERN's query section per
 * query parameter. Each param's VALUE pattern ("{arg}", "lit{arg}", or a plain literal)
 * becomes its own regex with its {placeholders} recorded. A param with no value ("?{arg}" —
 * the whole query string is one placeholder) sets isSingleQueryParamValueOnly. Literal
 * params end up with a placeholder-free regex: at match time the input value must equal
 * the literal exactly. */
void NavDeepLink::parseQuery(){
    // QUERY_PATTERN = "^[^?#]+\?([^#]*).*" — the pattern has a query section at all.
    static const std::regex kQueryPresent("^[^?#]+\\?([^#]*).*");
    if(!std::regex_match(mUriPattern, kQueryPresent)) return;
    mIsParameterizedQuery = true;

    NavUri* uri = NavUri::parse(mUriPattern);
    static const std::string kSpecial = "\\^$.|?*+()[]";
    for(const std::string& paramName : uri->getQueryParameterNames()){
        ParamQuery param;
        const std::vector<std::string> values = uri->getQueryParameters(paramName);
        if(values.size() > 1){
            delete uri;
            throw std::invalid_argument("Query parameter " + paramName
                    + " must only be present once in " + mUriPattern
                    + ". To support repeated query parameters, use an array type for your"
                    " argument and the pattern provided in your URI will be used to parse"
                    " each query parameter instance.");
        }
        std::string queryParam;
        if(values.empty() || values.front().empty()){
            // example of singleQueryParamValueOnly: "www.example.com?{arg}"
            queryParam = paramName;
            mIsSingleQueryParamValueOnly = true;
        }else{
            queryParam = values.front();
        }
        std::string regexStr;
        for(size_t i = 0; i < queryParam.size();){
            char c = queryParam[i];
            if(c == '{'){
                const size_t end = queryParam.find('}', i);
                if(end != std::string::npos){
                    param.argNames.push_back(queryParam.substr(i + 1, end - i - 1));
                    regexStr += "([^/?#&]*)";
                    i = end + 1;
                    continue;
                }
            }
            if(kSpecial.find(c) != std::string::npos) regexStr += '\\';
            regexStr += c;
            i++;
        }
        param.paramRegex = regexStr;
        mQueryArgsMap[paramName] = param;
    }
    delete uri;
}

/* androidx parseFragment (:905-914): the pattern's fragment ("#{arg}") gets its own regex.
 * Absent fragment → no pattern (an input fragment then never blocks, never extracts). */
void NavDeepLink::parseFragment(){
    NavUri* uri = NavUri::parse(mUriPattern);
    const std::string fragment = uri->getFragment();
    if(fragment.empty()){
        delete uri;
        return;
    }
    static const std::string kSpecial = "\\^$.|?*+()[]";
    std::string regexStr;
    for(size_t i = 0; i < fragment.size();){
        char c = fragment[i];
        if(c == '{'){
            const size_t end = fragment.find('}', i);
            if(end != std::string::npos){
                mFragArgs.push_back(fragment.substr(i + 1, end - i - 1));
                regexStr += "([^/?#]*)";
                i = end + 1;
                continue;
            }
        }
        if(kSpecial.find(c) != std::string::npos) regexStr += '\\';
        regexStr += c;
        i++;
    }
    mFragRegex = regexStr;
    delete uri;
}

/* androidx getMatchingQueryArguments (:244-267): every pattern query parameter must match
 * the input URI's query. The singleQueryParamValueOnly pattern reads the RAW query string
 * as its one value. */
bool NavDeepLink::getMatchingQueryArguments(const NavUri& uri, Bundle* out,
                                            const std::map<std::string, NavArgument*>& arguments) const{
    for(const auto& kv : mQueryArgsMap){
        std::vector<std::string> inputParams = uri.getQueryParameters(kv.first);
        if(mIsSingleQueryParamValueOnly){
            const std::string& argValue = uri.getQuery();
            if(!argValue.empty()) inputParams.assign(1, argValue);
        }
        if(!parseInputParams(inputParams, kv.second, out, arguments)) return false;
    }
    return true;
}

/* androidx parseInputParams (:269-310): every input value under this query parameter name
 * must matchEntire the param's value regex; each match fills the placeholder args.
 * Deviation: the port has no collection NavTypes, so repeated values overwrite instead of
 * accumulating (androidx parseArgumentForRepeatedParam). */
bool NavDeepLink::parseInputParams(const std::vector<std::string>& inputParams, const ParamQuery& stored,
                                   Bundle* out, const std::map<std::string, NavArgument*>& arguments) const{
    for(const std::string& inputParam : inputParams){
        const std::regex argRegex("^" + stored.paramRegex + "$", std::regex::icase);
        std::smatch am;
        if(!std::regex_match(inputParam, am, argRegex)) return false;
        for(size_t k = 0; k < stored.argNames.size() && (k + 1) < am.size(); k++){
            auto it = arguments.find(stored.argNames[k]);
            parseArgumentInto(out, stored.argNames[k], am[k + 1].str(),
                              it != arguments.end() ? it->second : nullptr);
        }
    }
    return true;
}

/* androidx getMatchingUriFragment (:218-241): fragment values are percent-decoded before
 * the typed parse; a non-matching fragment never fails the match. */
void NavDeepLink::getMatchingUriFragment(const std::string& fragment, Bundle* out,
                                         const std::map<std::string, NavArgument*>& arguments) const{
    if(mFragRegex.empty()) return;
    const std::regex fragRegex("^" + mFragRegex + "$", std::regex::icase);
    std::smatch fm;
    if(!std::regex_match(fragment, fm, fragRegex)) return;
    for(size_t k = 0; k < mFragArgs.size() && (k + 1) < fm.size(); k++){
        auto it = arguments.find(mFragArgs[k]);
        parseArgumentInto(out, mFragArgs[k], NavUri::decode(fm[k + 1].str()),
                          it != arguments.end() ? it->second : nullptr);
    }
}

}//namespace cdroid
