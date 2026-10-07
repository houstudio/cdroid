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
#include <navigation/navargument.h>
#include <typeinfo>
#include <stdexcept>

namespace cdroid{
namespace {
NavTypeKind inferFromAny(const nonstd::any& v){
    if(!v.has_value()) return NavTypeKind::STRING;
    const std::type_info& t = v.type();
    if(t == typeid(int))         return NavTypeKind::INT;
    if(t == typeid(long))        return NavTypeKind::LONG;
    if(t == typeid(float))       return NavTypeKind::FLOAT;
    if(t == typeid(bool))        return NavTypeKind::BOOL;
    if(t == typeid(std::string)) return NavTypeKind::STRING;
    return NavTypeKind::UNKNOWN;
}
}//anonymous

namespace {
// androidx NavType.isNullableAllowed: only StringType allows nulls (NavType.kt:769).
bool typeAllowsNullable(NavTypeKind kind){
    return kind == NavTypeKind::STRING;
}
const char* navTypeName(NavTypeKind kind){
    switch(kind){
        case NavTypeKind::INT: return "integer";
        case NavTypeKind::LONG: return "long";
        case NavTypeKind::FLOAT: return "float";
        case NavTypeKind::BOOL: return "boolean";
        case NavTypeKind::STRING: return "string";
        case NavTypeKind::REFERENCE: return "reference";
        case NavTypeKind::INT_ARRAY: return "integer[]";
        case NavTypeKind::LONG_ARRAY: return "long[]";
        case NavTypeKind::FLOAT_ARRAY: return "float[]";
        case NavTypeKind::BOOL_ARRAY: return "boolean[]";
        case NavTypeKind::STRING_ARRAY: return "string[]";
        default: return "unknown";
    }
}
}//anonymous

NavArgument::NavArgument(NavTypeKind type, bool isNullable, bool hasDefault, const nonstd::any& defaultValue)
    : mType(type), mIsNullable(isNullable), mHasDefault(hasDefault), mDefaultValue(defaultValue){
}

void NavArgument::putDefaultValue(const std::string& name, Bundle& bundle) const{
    if(!mHasDefault) return;
    try{
        switch(mType){
            case NavTypeKind::INT:    bundle.putInt(name,    nonstd::any_cast<int>(mDefaultValue)); break;
            case NavTypeKind::REFERENCE: bundle.putInt(name, nonstd::any_cast<int>(mDefaultValue)); break;
            case NavTypeKind::LONG:   bundle.putLong(name,   nonstd::any_cast<long>(mDefaultValue)); break;
            case NavTypeKind::FLOAT:  bundle.putFloat(name,  nonstd::any_cast<float>(mDefaultValue)); break;
            case NavTypeKind::BOOL:   bundle.putBoolean(name,nonstd::any_cast<bool>(mDefaultValue)); break;
            case NavTypeKind::STRING: bundle.putString(name, nonstd::any_cast<std::string>(mDefaultValue)); break;
            default: break;
        }
    }catch(const nonstd::bad_any_cast&){}
}

bool NavArgument::verify(const std::string& name, const Bundle& bundle) const{
    // androidx NavArgument.verify (NavArgument.kt:84-95): false for a non-nullable argument
    // stored null (no null representation in a CDROID Bundle — that check is not portable),
    // false when the declared type cannot read the value back (the getter throws on a
    // wrongly-typed key), true otherwise. The old body answered a different question
    // ("is the argument missing") and never consulted the type.
    // androidx's first branch requires contains(name): a MISSING key never fails verify —
    // the Java getters return null/0 silently and required-ness is enforced on the navigate
    // path, not here. The CDROID Bundle getters throw on missing keys, so answer directly.
    if(!bundle.containsKey(name)) return true;
    try{
        switch(mType){
            case NavTypeKind::INT:
            case NavTypeKind::REFERENCE: bundle.getInt(name); break;
            case NavTypeKind::LONG:      bundle.getLong(name); break;
            case NavTypeKind::FLOAT:     bundle.getFloat(name); break;
            case NavTypeKind::BOOL:      bundle.getBoolean(name); break;
            case NavTypeKind::STRING:    bundle.getString(name); break;
            default: break; // array kinds: no Bundle accessors yet
        }
        return true;
    }catch(const std::exception&){
        return false;
    }
}

NavArgument* NavArgument::Builder::build(){
    // androidx Builder.build (NavArgument.kt:198-222): infer the type from the default value's
    // type when unset — inferFromValueType(null) is NullType; CDROID has no null NavType, so an
    // argument with neither type nor default lands on STRING (documented deviation — the old
    // code threw where androidx succeeds).
    NavTypeKind type = mType;
    if(type == NavTypeKind::UNKNOWN){
        type = inferFromAny(mDefaultValue);
    }
    // androidx init-block validations: nullable requested on a non-nullable-allowed type, and a
    // null default on a non-nullable argument. The latter has no C++ representation (an empty
    // nonstd::any is "no default"), so only the former is portable.
    if(mIsNullable && !typeAllowsNullable(type)){
        throw std::invalid_argument(std::string(navTypeName(type)) + " does not allow nullable values");
    }
    return new NavArgument(type, mIsNullable, mHasDefault, mDefaultValue);
}

}//namespace cdroid
