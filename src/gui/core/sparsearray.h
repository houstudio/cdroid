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
#ifndef __SPARSE_ARRAY_H__
#define __SPARSE_ARRAY_H__
#include <core/cdroidefs.h>
#include <vector>
#include <algorithm>

namespace cdroid{

template<typename K,typename T>
class CDROID_PUBLIC_API SparseArrayImpl{
private:
    std::vector<K>mKeys;
    std::vector<T>mValues;
public:
    SparseArrayImpl(){}
    size_t size()const{
        return mKeys.size();
    }
    void clear(){
        mKeys.clear();
        mValues.clear();
    }
    void put(K key, T value){
        auto itr = std::lower_bound(mKeys.begin(), mKeys.end(), key);
        if( (itr != mKeys.end()) && (*itr == key) ){
            mValues[itr - mKeys.begin()] = value;
	        return;
	    }else{
            const size_t pos = itr - mKeys.begin();
            mKeys.insert(mKeys.begin()+pos,key);
            mValues.insert(mValues.begin()+pos,value);
        }
    }
    T get(K key, T def)const{
        auto itr = std::lower_bound(mKeys.begin(), mKeys.end(), key);
        if( (itr != mKeys.end()) && (*itr == key) )
            return mValues[itr-mKeys.begin()];
        return def;
    }
    T get(K key)const{
        return get(key,static_cast<T>(0));
    }
    int indexOfKey(K key)const{
        auto itr = std::lower_bound(mKeys.begin(), mKeys.end(), key);
        return (itr!=mKeys.end())&&(*itr == key)?int(itr-mKeys.begin()):-1;
    }
    int indexOfValue(T value)const{
        auto itr = std::find(mValues.begin(), mValues.end(), value);
        return (itr!=mValues.end())?int(itr-mValues.begin()):-1;
    }
    K keyAt(size_t index)const{
        return mKeys[index];
    }

    T valueAt(size_t index)const{
        return mValues[index];
    }
    void remove(K key){
        int idx=indexOfKey(key);
        if(idx>=0){
            mKeys.erase(mKeys.begin()+idx);
	        mValues.erase(mValues.begin()+idx);
        }	
    }
    void removeAt(size_t idx){
        if(idx<size()){
            mKeys.erase(mKeys.begin()+idx);
            mValues.erase(mValues.begin()+idx);
        }
    }
    void append(K key, T value) {
        if (size() && (key <= mKeys.back())) {
            put(key, value);
            return;
        }
        mKeys.emplace_back(key);
        mValues.emplace_back(value);
    }
};
template<typename T>
using SparseArray = SparseArrayImpl<int,T>;

using SparseBooleanArray = SparseArrayImpl<int, bool>;
using SparseIntArray = SparseArrayImpl<int,int>;
using SparseLongArray= SparseArrayImpl<int,int64_t>;

template<typename T>
using LongSparseArray= SparseArrayImpl<int64_t,T>;

/* AOSP LongSparseLongArray maps Java long (ALWAYS 64-bit). The value packs
 * (width<<32|height); using C `long` truncates it to 32 bits on ILP32
 * targets (armhf), so every cache read returns width 0 — the root cause of
 * the weighted-column collapse (spinner rows sliding left on rk3506 while
 * x64 stayed correct). Pin the value type to int64_t. */
using LongSparseLongArray=LongSparseArray<int64_t>;
}
#endif
