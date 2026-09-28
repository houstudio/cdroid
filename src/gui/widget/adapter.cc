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
#include <widget/adapter.h>
#include <cdlog.h>

namespace cdroid{

void Adapter::registerDataSetObserver(const DataSetObserver& observer) {
    /* DataSetObservable.registerObserver (AOSP) throws on a duplicate;
     * the port's library convention is LOGE + REJECT (the duplicate is NOT
     * inserted — a re-registration of the same identity would double-fire
     * every notify). EventSet identity makes the check exact (a copy
     * matches its stored original). */
    for(auto&obs:mObservers){
        if(obs==observer){
            LOGE("registerDataSetObserver: observer already registered (rejected)");
            return;
        }
    }
    mObservers.push_back(observer);
}

void Adapter::unregisterDataSetObserver(const DataSetObserver& observer) {
    for(auto it=mObservers.begin();it!=mObservers.end();++it){
        if(*it==observer){   // EventSet identity: matches the copy we stored
            mObservers.erase(it);
            return;
        }
    }
}

/* Iterate a SNAPSHOT (a host may unregister itself from inside onChanged —
 * the live vector can shrink mid-notify, an OOB read for the index loop)
 * and in REVERSE registration order, as AOSP's Observable.notifyCallbacks
 * does: the most recently registered observer fires first. The snapshot
 * copies share the functors, so invocation is identical to the original. */
void Adapter::notifyDataSetChanged(){
    const std::vector<DataSetObserver> observers = mObservers;
    for(auto it=observers.rbegin();it!=observers.rend();++it){
        if(it->onChanged) it->onChanged();
    }
}

void Adapter::notifyDataSetInvalidated(){
    const std::vector<DataSetObserver> observers = mObservers;
    for(auto it=observers.rbegin();it!=observers.rend();++it){
        if(it->onInvalidated) it->onInvalidated();
    }
}

long Adapter::getItemId(int position)const{
    return position;
}

bool Adapter::hasStableIds()const{
    return false;
}

View*Adapter::getDropDownView(int position, View* convertView, ViewGroup* parent){
    return nullptr;
}

bool Adapter::areAllItemsEnabled()const{
    return true;
}

bool Adapter::isEnabled(int position)const{
    return true;
}

int Adapter::getItemViewType(int position)const{
    return 0;
}

int Adapter::getViewTypeCount()const{
    return 1;
}

bool Adapter::isEmpty()const{
    return getCount() == 0;
}

///////////////////////////////////////////////////////////////////////////////////////////////
PagerAdapter::PagerAdapter(){
    mViewPagerObserver = DataSetObserver();   // empty callbacks = none
}

PagerAdapter::~PagerAdapter(){
}

int PagerAdapter::getCount(){
    return 0;
}

void PagerAdapter::startUpdate(ViewGroup* container){
}

void*PagerAdapter::instantiateItem(ViewGroup* container, int position){
    throw std::runtime_error("Required method instantiateItem was not overridden");
    return nullptr;
}


void PagerAdapter::destroyItem(ViewGroup* container, int position, void* object){
    throw std::runtime_error("Required method destroyItem was not overridden");
}

void PagerAdapter::finishUpdate(ViewGroup* container){
}

bool PagerAdapter::isViewFromObject(View*view,void*obj){
    return view==obj;
}

int PagerAdapter::getItemPosition(void* object){
    return POSITION_UNCHANGED;
}

Parcelable* PagerAdapter::saveState(){
    return nullptr;
}

void PagerAdapter::restoreState(Parcelable* state){
}

void PagerAdapter::setPrimaryItem(ViewGroup* container, int position,void*object) {
}

void PagerAdapter::notifyDataSetChanged(){
    if(mViewPagerObserver.onChanged)
        mViewPagerObserver.onChanged();
    const std::vector<DataSetObserver> observers = mObservers;   // snapshot+reverse (see Adapter)
    for(auto it=observers.rbegin();it!=observers.rend();++it){
        if(it->onChanged) it->onChanged();
    }
}

void PagerAdapter::registerDataSetObserver(const DataSetObserver& observer){
    for(auto&obs:mObservers){
        if(obs==observer){
            LOGE("registerDataSetObserver: observer already registered (rejected)");
            return;
        }
    }
    mObservers.push_back(observer);
};

void PagerAdapter::unregisterDataSetObserver(const DataSetObserver& observer){
    for(auto it=mObservers.begin();it!=mObservers.end();++it){
        if(*it==observer){
            mObservers.erase(it);
            return;
        }
    }
}

void PagerAdapter::setViewPagerObserver(const DataSetObserver& observer){
    mViewPagerObserver = observer;
}
}//namespace
