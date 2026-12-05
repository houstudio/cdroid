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
#ifndef __CALLBACK_BASE_H__
#define __CALLBACK_BASE_H__
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API
#include <core/cdroidefs.h>
#include <functional>
#include <type_traits>
#include <atomic>
#include <memory>
#include <core/object.h>

namespace cdroid{

template<typename R,typename... Args>
class CallbackBase{
protected:
    using Functor=std::function<R(Args...)>;
    std::shared_ptr<Functor>mFunctor;
public:
    // Lazy: an un-set CallbackBase holds a null functor — the old default
    // construction make_shared'd an EMPTY std::function on every member
    // (View's construction chain paid 5 alloc/free pairs before any listener
    // existed). operator bool() already treats empty and null alike.
    CallbackBase() = default;
    CallbackBase(const Functor&a):mFunctor(std::make_shared<Functor>(a)){
    }
    CallbackBase(const CallbackBase&b):mFunctor(b.mFunctor){
    }
    CallbackBase(CallbackBase&& b):mFunctor(std::move(b.mFunctor)) {}

    template<typename F>
    CallbackBase(F&& f, typename std::enable_if<
        !std::is_same<typename std::decay<F>::type, CallbackBase>::value,void >::type* = nullptr)
       : mFunctor(std::make_shared<Functor>(std::forward<F>(f))) {}

    virtual ~CallbackBase() = default;

    CallbackBase& operator=(const CallbackBase&b){
        if(this!=&b){
            mFunctor = b.mFunctor;
        }
        return *this;
    }

    CallbackBase& operator=(CallbackBase&& b) {
        if(this != &b) {
            mFunctor = std::move(b.mFunctor);
        }
        return *this;
    }

    CallbackBase& operator=(std::nullptr_t) {
        // nullptr resets rather than wraps: the template operator= would
        // make_shared a null functor — exactly the initView churn removed.
        mFunctor.reset();
        return *this;
    }

    template<typename F>
    typename std::enable_if<!std::is_same<typename std::decay<F>::type, CallbackBase>::value, CallbackBase&>::type
    operator=(F&& f){
        mFunctor = std::make_shared<Functor>(std::forward<F>(f));
        return *this;
    }

    bool operator == (const CallbackBase&b) const {
        return mFunctor.get() == b.mFunctor.get();
    }

    operator bool() const {
        return mFunctor && static_cast<bool>(*mFunctor);
    }

    bool operator==(std::nullptr_t) const {
        return !mFunctor || !static_cast<bool>(*mFunctor);
    }

    bool operator!=(std::nullptr_t) const {
        return mFunctor && static_cast<bool>(*mFunctor);
    }

    virtual R operator()(Args...args) {
        if(*this){
            return (*mFunctor)(std::forward<Args>(args)...);
        }
        return R();
    }
};

class CDROID_PUBLIC_API EventSet{
/*The Event(Listener)'s container to hold multi Evnet(Listener)*/
protected:
    std::shared_ptr<void*>mID;
public:
    EventSet(){
        mID = std::make_shared<void*>(this);
    }
    EventSet(const EventSet&other){
        mID = other.mID;
    }
    // Polymorphic identity: gives every listener aggregate a vtable so heap
    // censuses can count and attribute them by class (EventSet heirs were the
    // invisible hosts of census case 8). Layout change — rebuild all apps.
    virtual ~EventSet() = default;
    EventSet& operator=(const EventSet&other){
        mID = other.mID;
        return *this;
    }
    bool operator == (const EventSet&other)const{
        return mID == other.mID;
    }
    bool operator != (const EventSet&other)const{
        return mID != other.mID;
    }
};

using Runnable = CallbackBase<void>;

}//endof namespace
#endif/*__CALLBACK_BASE_H__*/
