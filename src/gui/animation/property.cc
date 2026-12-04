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
/* Property base-class implementation (android.util.Property). The concrete
 * registry entries live in their owner TUs: the View family in view.cc,
 * textSize in textview.cc, drawableAlpha in drawable.cc, childrenAlpha in
 * viewgroup.cc. */
#include <animation/property.h>
namespace cdroid{

Property::PropertyResolverFn Property::defaultResolver = nullptr;

Property::Property(const std::string&name){
    mName = name;
    mType = UNDEFINED;
}

Property::Property(const std::string&name,int type){
    mName = name;
    mType = type;
}

AnimateValue Property::get(void* t) const{
    AnimateValue v=0.f;
    return v;
}

void Property::set(void* object,const AnimateValue& value) const{
}

int Property::getType()const{
    return mType;
}

const std::string Property::getName()const{
    return mName;
}

}/*endof namespace*/
