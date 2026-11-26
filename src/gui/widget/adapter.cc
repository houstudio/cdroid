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

void DataSetObservable::registerObserver(const DataSetObserver& observer) {
    /* AOSP Observable.registerObserver throws on a duplicate; the port's
     * convention is LOGE + reject (a duplicate identity would double-fire
     * every notify). EventSet identity makes the check exact. */
    for(const auto& obs : mObservers){
        if(*obs == observer){
            LOGE("registerDataSetObserver: observer already registered (rejected)");
            return;
        }
    }
    mObservers.push_back(std::make_unique<DataSetObserver>(observer));
}

void DataSetObservable::unregisterObserver(const DataSetObserver& observer) {
    for(auto it = mObservers.begin(); it != mObservers.end(); ++it){
        if(**it == observer){   // EventSet identity: matches the copy we stored
            // Retire, don't delete (a mid-notify unregister must not free the
            // slot a snapshot holds); swept at the outermost notify's exit.
            mRetiredObservers.push_back(std::move(*it));
            mObservers.erase(it);
            return;
        }
    }
}

// Stack-SBO snapshot dispatch (8 frame slots, heap spill beyond); reverse march per AOSP.
template<typename F>
static void dispatchReverse(const std::vector<std::unique_ptr<DataSetObserver>>& regs, F&& fire) {
    const DataSetObserver* buf[8];
    std::vector<const DataSetObserver*> spill;
    const size_t count = regs.size();
    const DataSetObserver* const* snap;
    if (count <= 8) {
        snap = buf;
        size_t i = 0;
        for (const auto& obs : regs) buf[i++] = obs.get();
    } else {
        spill.reserve(count);
        for (const auto& obs : regs) spill.push_back(obs.get());
        snap = spill.data();
    }
    for (size_t i = count; i-- > 0; ) fire(*snap[i]);
}

/* Thin snapshot (raw pointers over the heap slots; mid-notify unregisters
 * retire instead of freeing) + reverse order (Observable.notifyCallbacks). */
void DataSetObservable::notifyChanged(){
    NotifyScope notifyScope(*this);   // graves sweep at the OUTERMOST exit
    dispatchReverse(mObservers, [](const DataSetObserver& obs){
        if (obs.onChanged) obs.onChanged();
    });
}

void DataSetObservable::notifyInvalidated(){
    NotifyScope notifyScope(*this);   // graves sweep at the OUTERMOST exit
    dispatchReverse(mObservers, [](const DataSetObserver& obs){
        if (obs.onInvalidated) obs.onInvalidated();
    });
}

/* Adapter/PagerAdapter/BaseExpandableListAdapter delegate to the observable
 * (AOSP BaseAdapter shape). */

void Adapter::registerDataSetObserver(const DataSetObserver& observer) {
    mObservers.registerObserver(observer);
}

void Adapter::unregisterDataSetObserver(const DataSetObserver& observer) {
    mObservers.unregisterObserver(observer);
}

void Adapter::notifyDataSetChanged(){
    mObservers.notifyChanged();
}

void Adapter::notifyDataSetInvalidated(){
    mObservers.notifyInvalidated();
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
    mObservers.notifyChanged();
}

void PagerAdapter::registerDataSetObserver(const DataSetObserver& observer){
    mObservers.registerObserver(observer);
};

void PagerAdapter::unregisterDataSetObserver(const DataSetObserver& observer){
    mObservers.unregisterObserver(observer);
}

void PagerAdapter::setViewPagerObserver(const DataSetObserver& observer){
    mViewPagerObserver = observer;
}
}//namespace
