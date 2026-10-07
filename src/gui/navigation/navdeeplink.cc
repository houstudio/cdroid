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
    // pattern exists; an action/mimeType-only link matches every uri.
    if(!mUriPattern.empty()) buildRegex(uriPattern);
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
    // androidx wraps the typed parse in try/catch(IllegalArgumentException) and
    // returns null args when a value fails to parse for its declared type.
    try{
        for(size_t i = 0; i < mArgNames.size() && (i + 1) < sm.size(); i++){
            const std::string& name = mArgNames[i];
            const std::string value = sm[i + 1].str();
            auto it = arguments.find(name);
            if(it != arguments.end() && it->second){
                switch(it->second->getType()){
                    case NavTypeKind::INT:    result->putInt(name,    IntType().parseValue(value)); break;
                    case NavTypeKind::LONG:   result->putLong(name,   LongType().parseValue(value)); break;
                    case NavTypeKind::FLOAT:  result->putFloat(name,  FloatType().parseValue(value)); break;
                    case NavTypeKind::BOOL:   result->putBoolean(name, BoolType().parseValue(value)); break;
                    // androidx parseArgument routes EVERY argument through its declared NavType
                    // (NavDeepLink.kt:373-378) — ReferenceType is an int, not a string.
                    case NavTypeKind::REFERENCE: result->putInt(name, ReferenceType().parseValue(value)); break;
                    default:                  result->putString(name, value); break;
                }
            }else{
                result->putString(name, value);
            }
        }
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

}//namespace cdroid
