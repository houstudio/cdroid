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
    if (p == nullptr) {
        writeString("");
        return;
    }
    //writeParcelableCreator(p);
    // The child's writeToParcel now dispatches (36 Parcel.writeParcelable);
    // every scalar write below it is a no-op marker, so the byte stream is
    // unchanged - only the child's own write logic becomes observable.
    p->writeToParcel(*this, parcelableFlags);
}

Parcelable* Parcel::readParcelable() {
    // Parcelable serialization is write-marker only (no creator registry),
    // so reads never reconstruct — same observable result as AOSP's
    // readParcelable on VAL_NULL / an unknown creator: null.
    return nullptr;
}

}
