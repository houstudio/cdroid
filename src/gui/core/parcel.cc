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
#include <vector>
#include <cstring>
#include <algorithm>
#include <string>
#include <core/parcel.h>
#include <core/classloader.h>   // creatorRegistry (ClassLoader<Parcelable, Parcel&>)
#include <core/parcelable.h>   // Parcelable::writeToParcel dispatch (writeParcelable)
namespace cdroid{

/* ---- In-memory buffer primitives -------------------------------------- */

void Parcel::ensureAppend(size_t n) {
    if (mDataPos + n > mData.size()) {
        // AOSP Pad'dParcel grows on append; reads past the end are clamped
        // (AOSP logs "read out of bounds" and returns 0-equivalents).
        if (mDataPos < mData.size()) {
            mData.resize(mDataPos + n);
        } else {
            mData.resize(mDataPos + n);
        }
    }
}

void Parcel::readRaw(void* out, size_t n) {
    const size_t avail = (mDataPos < mData.size()) ? mData.size() - mDataPos : 0;
    if (n > avail) {
        // Over-read: zero-fill the tail (AOSP returns the remainder of the
        // buffer zeroed; here the buffer simply ends).
        memset(out, 0, n);
        memcpy(out, mData.data() + mDataPos, avail);
        mDataPos = mData.size();
    } else {
        memcpy(out, mData.data() + mDataPos, n);
        mDataPos += n;
    }
}

void Parcel::setDataPosition(size_t pos) {
    mDataPos = pos;   // AOSP clamps at the next op; reads past end zero-fill
}

Parcel* Parcel::obtain() {
    // No pool (no binder): heap-allocate; recycle() releases.
    return new Parcel();
}

void Parcel::recycle() {
    delete this;
}

/* ---- Reads ------------------------------------------------------------- */

int32_t Parcel::readInt(){
    int32_t v = 0;
    readRaw(&v, sizeof(v));
    return v;
}

int64_t Parcel::readLong(){
    int64_t v = 0;
    readRaw(&v, sizeof(v));
    return v;
}

bool Parcel::readBoolean(){
    return readByte() != 0;
}

std::string Parcel::readString(){
    const int32_t len = readInt();
    std::string s;
    if (len > 0) {
        const size_t avail = (mDataPos < mData.size()) ? mData.size() - mDataPos : 0;
        const size_t take = std::min((size_t)len, avail);
        s.assign((const char*)mData.data() + mDataPos, take);
        mDataPos += take;
    }
    return s;
}

Bundle* Parcel::readBundle(){
    // Bundles are in-memory maps in the port (bundle.h); the parcel stream
    // carries only their presence marker. Reconstructing needs the map face
    // out of bytes — deferred with the binder domain.
    return nullptr;
}

std::string Parcel::readCharSequence(){
    return readString();
}

std::vector<std::string>Parcel::createStringArrayList(){
    std::vector<std::string> out;
    const int32_t n = readInt();
    for (int32_t i = 0; i < n; i++) out.push_back(readString());
    return out;
}

/* ---- Writes ------------------------------------------------------------ */

void Parcel::writeInt(int32_t val){
    ensureAppend(sizeof(val));
    memcpy(mData.data() + mDataPos, &val, sizeof(val));
    mDataPos += sizeof(val);
}

void Parcel::writeLong(int64_t val){
    ensureAppend(sizeof(val));
    memcpy(mData.data() + mDataPos, &val, sizeof(val));
    mDataPos += sizeof(val);
}

void Parcel::writeBoolean(bool val){
    writeByte(val ? 1 : 0);
}

void Parcel::writeByte(uint8_t val){
    ensureAppend(1);
    mData[mDataPos] = val;
    mDataPos += 1;
}

uint8_t Parcel::readByte(){
    uint8_t v = 0;
    readRaw(&v, 1);
    return v;
}

void Parcel::writeFloat(float val){
    ensureAppend(sizeof(val));
    memcpy(mData.data() + mDataPos, &val, sizeof(val));
    mDataPos += sizeof(val);
}

float Parcel::readFloat(){
    float v = 0;
    readRaw(&v, sizeof(v));
    return v;
}

void Parcel::writeDouble(double val){
    ensureAppend(sizeof(val));
    memcpy(mData.data() + mDataPos, &val, sizeof(val));
    mDataPos += sizeof(val);
}

double Parcel::readDouble(){
    double v = 0;
    readRaw(&v, sizeof(v));
    return v;
}

void Parcel::writeString(const std::string& val){
    writeInt((int32_t)val.size());
    ensureAppend(val.size());
    memcpy(mData.data() + mDataPos, val.data(), val.size());
    mDataPos += val.size();
}

void Parcel::writeCharSequence(const std::string& val){
    writeString(val);
}

void Parcel::writeBundle(const Bundle&){
    // Presence marker only — see readBundle.
    writeInt(0);
}

void Parcel::writeStringArrayList(const std::vector<std::string>& val){
    writeInt((int32_t)val.size());
    for (const auto& s : val) writeString(s);
}

void Parcel::writeParcelable(Parcelable* p, int parcelableFlags) {
    // AOSP Parcel.java:2842 — null writes an empty name, a live parcelable
    // writes its class name then its own payload.
    if (p == nullptr) {
        writeString("");
        return;
    }
    writeParcelableCreator(p);
    p->writeToParcel(*this, parcelableFlags);
}

/* AOSP Parcel.java:2857 — the class name is the dispatch token the read
 * side resolves through the creator registry. C++ has no getClass(), so the
 * registered name comes from the class's own registration (see
 * registerCreator) — writeToParcel callers reach here through the base
 * pointer, and Parcelable carries the name (set at registration time). */
void Parcel::writeParcelableCreator(Parcelable* p) {
    writeString(p->getParcelName());
}


void Parcel::writeSparseBooleanArray(const SparseBooleanArray* val) {
    // AOSP Parcel.java:1652 — null writes -1, the read side's n < 0 -> null
    // pairs with it.
    if (val == nullptr) {
        writeInt(-1);
        return;
    }
    writeInt((int)val->size());
    for (size_t i = 0; i < val->size(); i++) {
        writeInt(val->keyAt(i));
        writeBoolean(val->valueAt(i));
    }
}

SparseBooleanArray* Parcel::readSparseBooleanArray() {
    // AOSP returns null on a negative count; an owned array on success.
    const int n = readInt();
    if (n < 0) return nullptr;
    SparseBooleanArray* array = new SparseBooleanArray();
    for (int i = 0; i < n; i++) {
        const int key = readInt();
        array->put(key, readBoolean());
    }
    return array;
}

/* The CREATOR registry rides the shared ClassLoader machinery — one
 * implementation for every name -> factory registry in the tree (the
 * LayoutInflater widget table is the same template). Java resolves the
 * class by reflection at read time; the port resolves the name the class
 * registered at static init. Unknown name = AOSP's unknown-creator path:
 * null, no throw (BadParcelableException's reflection failures have no C++
 * analogue). */
static ClassLoader<Parcelable, Parcel&>& creatorRegistry() {
    static ClassLoader<Parcelable, Parcel&> registry;
    return registry;
}

void Parcel::registerCreator(const std::string& name,
        std::function<Parcelable*(Parcel&)> factory) {
    creatorRegistry().registerClass(name, std::move(factory));
}

Parcelable* Parcel::readParcelable() {
    // AOSP Parcel.readParcelable: read the class name, resolve the CREATOR,
    // delegate. Empty name = VAL_NULL's observable result; an unregistered
    // name behaves like an un-findable class (null, no throw).
    const std::string name = readString();
    if (name.empty()) return nullptr;
    return creatorRegistry().create(name, *this).release();
}

}
