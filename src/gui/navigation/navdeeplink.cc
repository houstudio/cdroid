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

namespace cdroid{

NavDeepLink::NavDeepLink(const std::string& uriPattern) : mUriPattern(uriPattern){
    buildRegex(uriPattern);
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
}

bool NavDeepLink::isExactDeepLink() const{
    return mIsExactDeepLink;
}

bool NavDeepLink::matches(const std::string& deepLink) const{
    try{
        return std::regex_match(deepLink, mRegex);
    }catch(...){
        return false;
    }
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
