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
#include <navigation/navuri.h>

namespace cdroid{

static std::vector<std::string> split(const std::string& s, char delim){
    std::vector<std::string> out;
    std::string cur;
    for(char c : s){
        if(c == delim){ out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

NavUri::NavUri(const std::string& uriString) : mUri(uriString){
    // Split off fragment (#) — stored decoded (android.net.Uri.getFragment decodes).
    std::string rest = uriString;
    size_t hash = rest.find('#');
    if(hash != std::string::npos){
        mFragment = decode(rest.substr(hash + 1));
        rest = rest.substr(0, hash);
    }
    // Split off query (?).
    size_t q = rest.find('?');
    if(q != std::string::npos){
        mQuery = rest.substr(q + 1);
        rest = rest.substr(0, q);
    }
    mPath = rest;
    // Path segments: strip scheme://authority when the scheme is REAL — android.net.Uri
    // (Uri.java:642, findSchemeSeparator) recognizes a scheme only when the ':' precedes the
    // first '/', so a relative path containing "://" keeps its segments.
    std::string p = mPath;
    const size_t colon = p.find(':');
    const size_t firstSlash = p.find('/');
    const bool hasScheme = colon != std::string::npos
                        && (firstSlash == std::string::npos || colon < firstSlash)
                        && colon + 2 < p.size() && p[colon + 1] == '/' && p[colon + 2] == '/';
    if(hasScheme){
        p = p.substr(colon + 3);
        const size_t slash = p.find('/');
        p = (slash == std::string::npos) ? std::string() : p.substr(slash);
    }
    for(const std::string& seg : split(p, '/')){
        if(!seg.empty()) mPathSegments.push_back(decode(seg));
    }
    // Query parameters — keys and values decoded (Uri.java:~1700); a component without '='
    // contributes "" for its key rather than being dropped.
    if(!mQuery.empty()){
        for(const std::string& pair : split(mQuery, '&')){
            const size_t eq = pair.find('=');
            if(eq != std::string::npos){
                mQueryParams[decode(pair.substr(0, eq))].push_back(decode(pair.substr(eq + 1)));
            }else{
                mQueryParams[decode(pair)].push_back("");
            }
        }
    }
}

std::vector<std::string> NavUri::getQueryParameters(const std::string& key) const{
    auto it = mQueryParams.find(key);
    if(it == mQueryParams.end()) return {};
    return it->second;
}

std::set<std::string> NavUri::getQueryParameterNames() const{
    std::set<std::string> names;
    for(const auto& kv : mQueryParams) names.insert(kv.first);
    return names;
}

// androidx NavUriUtils.encode/decode, mirroring android.net.Uri.encode/decode with the default
// keep-set: unreserved characters (letters, digits) plus "_-!.~'()*".
std::string NavUri::encode(const std::string& s){
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size());
    for(unsigned char c : s){
        const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                          || c == '_' || c == '-' || c == '!' || c == '.' || c == '~'
                          || c == '\'' || c == '(' || c == ')' || c == '*';
        if(keep){
            out += (char)c;
        }else{
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0xF];
        }
    }
    return out;
}

std::string NavUri::decode(const std::string& s){
    std::string out;
    out.reserve(s.size());
    for(size_t i = 0; i < s.size(); ++i){
        if(s[i] == '%' && i + 2 < s.size()){
            const auto hexval = [](char h)->int{
                if(h >= '0' && h <= '9') return h - '0';
                if(h >= 'a' && h <= 'f') return h - 'a' + 10;
                if(h >= 'A' && h <= 'F') return h - 'A' + 10;
                return -1;
            };
            const int hi = hexval(s[i + 1]), lo = hexval(s[i + 2]);
            if(hi >= 0 && lo >= 0){
                out += (char)((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        out += s[i];
    }
    return out;
}

}//namespace cdroid
