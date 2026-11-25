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
#ifndef __NAVDEEPLINKREQUEST_H__
#define __NAVDEEPLINKREQUEST_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation.NavDeepLinkRequest. A (uri, action, mimeType)
 * triple used to match against NavDeepLink patterns and to navigate.
 *********************************************************************************/
#include <regex>
#include <stdexcept>
#include <string>
namespace cdroid{

class CDROID_PUBLIC_API NavDeepLinkRequest{
public:
    class Builder;
    NavDeepLinkRequest(const std::string& uri, const std::string& action, const std::string& mimeType)
        : mUri(uri), mAction(action), mMimeType(mimeType){}
    const std::string& getUri() const { return mUri; }
    const std::string& getAction() const { return mAction; }
    const std::string& getMimeType() const { return mMimeType; }
private:
    std::string mUri;
    std::string mAction;
    std::string mMimeType;
};

class CDROID_PUBLIC_API NavDeepLinkRequest::Builder{
public:
    Builder& setUri(const std::string& uri){ mUri = uri; return *this; }
    // androidx (NavDeepLinkRequest.kt:94-98): an empty action is rejected.
    Builder& setAction(const std::string& action){
        if(action.empty()){
            throw std::invalid_argument("The NavDeepLinkRequest cannot have an empty action.");
        }
        mAction = action; return *this;
    }
    // androidx (:108-114): the mime type must match "type/subtype".
    Builder& setMimeType(const std::string& mimeType){
        static const std::regex kMime("^[-\\w*.]+/[-\\w+*.]+$");
        if(!std::regex_match(mimeType, kMime)){
            throw std::invalid_argument("The given mimeType " + mimeType
                    + " does not match to required 'type/subtype' format");
        }
        mMimeType = mimeType; return *this;
    }
    NavDeepLinkRequest* build(){ return new NavDeepLinkRequest(mUri, mAction, mMimeType); }
private:
    std::string mUri;
    std::string mAction;
    std::string mMimeType;
};

}//namespace cdroid
#endif
