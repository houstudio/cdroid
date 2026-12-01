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
#include <text/charsequence.h>  // Bundle IO: CharSequence slots (toUTF8 on write)
#include <text/String.h>       // Bundle IO: reader-owned reconstruction of CharSequence slots
#include <porting/cdlog.h>     // LOGW (the dropped-entry / desync warnings)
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
    // The mirror of writeBundle above. A zero count is the old presence
    // marker (absent/empty extras): null keeps the caller's "no extras"
    // state, exactly the pre-IO behavior.
    const int count = readInt();
    if (count <= 0) return nullptr;
    Bundle* out = new Bundle();
    for (int i = 0; i < count; i++) {
        const int tag = readInt();
        const std::string key = readString();
        switch (tag) {
        case VAL_BOOLEAN: out->putBoolean(key, readInt() != 0); break;
        case VAL_INTEGER: out->putInt(key, readInt()); break;
        case VAL_LONG: out->putLong(key, readLong()); break;
        case VAL_FLOAT: out->putFloat(key, readFloat()); break;
        case VAL_DOUBLE: out->putDouble(key, readDouble()); break;
        case VAL_STRING: out->putString(key, readString()); break;
        case VAL_BUNDLE_ENTRY_BYTE: out->putByte(key, readByte()); break;
        case VAL_SHORT: out->putShort(key, (int16_t)readInt()); break;
        case VAL_BUNDLE_ENTRY_CHAR: out->putChar(key, (char)readByte()); break;
        case VAL_CHARSEQUENCE:
            // Reader-owned fresh String (the CharSequence slot borrows).
            out->putCharSequence(key, new String(readCharSequence()));
            break;
        case VAL_PARCELABLE:
            out->putParcelable(key, readParcelable());
            break;
        case VAL_LIST: {
            std::vector<Parcelable*> list;
            const int n = readInt();
            for (int j = 0; j < n; j++) list.push_back(readParcelable());
            out->putParcelableArray(key, list);
            break;
        }
        case VAL_BUNDLE: {
            Bundle* nested = readBundle();
            if (nested != nullptr) out->putBundle(key, nested);
            break;
        }
        case VAL_STRINGARRAY: out->putStringArray(key, createStringArrayList()); break;
        case VAL_BYTEARRAY: {
            std::vector<int8_t> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back((int8_t)readByte());
            out->putByteArray(key, v);
            break;
        }
        case VAL_INTARRAY: {
            std::vector<int> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(readInt());
            out->putIntArray(key, v);
            break;
        }
        case VAL_LONGARRAY: {
            std::vector<int64_t> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(readLong());
            out->putLongArray(key, v);
            break;
        }
        case VAL_BOOLEANARRAY: {
            std::vector<bool> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(readInt() != 0);
            out->putBooleanArray(key, v);
            break;
        }
        case VAL_BUNDLE_ENTRY_FLOATARRAY: {
            std::vector<float> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(readFloat());
            out->putFloatArray(key, v);
            break;
        }
        case VAL_BUNDLE_ENTRY_DOUBLEARRAY: {
            std::vector<double> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(readDouble());
            out->putDoubleArray(key, v);
            break;
        }
        case VAL_BUNDLE_ENTRY_SHORTARRAY: {
            std::vector<int16_t> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back((int16_t)readInt());
            out->putShortArray(key, v);
            break;
        }
        case VAL_BUNDLE_ENTRY_CHARARRAY: {
            std::vector<char> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back((char)readByte());
            out->putCharArray(key, v);
            break;
        }
        case VAL_BUNDLE_ENTRY_CHARSEQ_LIST: {
            std::vector<CharSequence*> v;
            const int n = readInt();
            v.reserve(n);
            for (int j = 0; j < n; j++) v.push_back(new String(readCharSequence()));
            out->putCharSequenceArrayList(key, v);
            break;
        }
        case VAL_SPARSEARRAY: {
            SparseArray<Parcelable*> sa;
            const int n = readInt();
            for (int j = 0; j < n; j++) {
                const int k = readInt();
                sa.put(k, readParcelable());
            }
            out->putSparseParcelableArray(key, sa);
            break;
        }
        default:
            LOGW("readBundle: unknown entry tag %d at key %s — stream desynced",
                 tag, key.c_str());
            delete out;
            return nullptr;
        }
    }
    return out;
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

// ---- Bundle IO (AOSP Bundle.writeToParcel / readFromParcel) ----------------
// The port's Bundle is an in-memory type-keyed map (basebundle.h): the stream
// serializes every entry as {tag, key, payload} over the parcel's own scalar
// primitives, in insertion order (the ArrayMap order AOSP wires — Bundle
// round-trips must keep keySet order for toUriInner consumers). Parcelable
// payloads ride the CREATOR registry (writeParcelable/readParcelable), so a
// round-tripped entry comes back as a FRESH object the READER owns (the
// Bundle slots borrow; the reader deletes what it reads out). Entries whose
// type has no serializable face — java.io.Serializable (no ObjectOutputStream
// in the port; the registry covers Parcelable only) — are dropped with a
// warning: writing them would poison the stream for the reader.
// One entry's tag, or -1 when the held type has no parcel face.
int Parcel::bundleEntryTag(const any& value) {
    const std::type_info& t = value.type();
    if (t == typeid(bool)) return VAL_BOOLEAN;
    if (t == typeid(int)) return VAL_INTEGER;
    if (t == typeid(int64_t)) return VAL_LONG;
    if (t == typeid(float)) return VAL_FLOAT;
    if (t == typeid(double)) return VAL_DOUBLE;
    if (t == typeid(std::string)) return VAL_STRING;
    if (t == typeid(uint8_t)) return VAL_BUNDLE_ENTRY_BYTE;
    if (t == typeid(int16_t)) return VAL_SHORT;
    if (t == typeid(char)) return VAL_BUNDLE_ENTRY_CHAR;
    if (t == typeid(cdroid::CharSequence*)) return VAL_CHARSEQUENCE;
    if (t == typeid(cdroid::Parcelable*)) return VAL_PARCELABLE;
    if (t == typeid(std::vector<cdroid::Parcelable*>)) return VAL_LIST;
    if (t == typeid(cdroid::Bundle*)) return VAL_BUNDLE;
    if (t == typeid(std::vector<std::string>)) return VAL_STRINGARRAY;
    if (t == typeid(std::vector<int8_t>)) return VAL_BYTEARRAY;
    if (t == typeid(std::vector<int>)) return VAL_INTARRAY;
    if (t == typeid(std::vector<int64_t>)) return VAL_LONGARRAY;
    if (t == typeid(std::vector<bool>)) return VAL_BOOLEANARRAY;
    if (t == typeid(std::vector<float>)) return VAL_BUNDLE_ENTRY_FLOATARRAY;
    if (t == typeid(std::vector<double>)) return VAL_BUNDLE_ENTRY_DOUBLEARRAY;
    if (t == typeid(std::vector<int16_t>)) return VAL_BUNDLE_ENTRY_SHORTARRAY;
    if (t == typeid(std::vector<char>)) return VAL_BUNDLE_ENTRY_CHARARRAY;
    if (t == typeid(std::vector<cdroid::CharSequence*>)) return VAL_BUNDLE_ENTRY_CHARSEQ_LIST;
    if (t == typeid(SparseArray<cdroid::Parcelable*>)) return VAL_SPARSEARRAY;
    return -1;   // Serializable* and anything else: no face
}

void Parcel::writeBundle(const Bundle& bundle) {
    // First pass counts only the encodable entries (drops are logged); the
    // reader allocates by count up front, so a lying count would poison it.
    int count = 0;
    for (const std::string& key : bundle.keySet()) {
        const any* value = bundle.find(key);
        const int tag = value != nullptr ? bundleEntryTag(*value) : -1;
        if (tag < 0) {
            LOGW("writeBundle: dropping key %s (type has no parcel face)",
                 key.c_str());
        } else {
            count++;
        }
    }
    writeInt(count);
    for (const std::string& key : bundle.keySet()) {
        const any* value = bundle.find(key);
        if (value == nullptr) continue;
        const int tag = bundleEntryTag(*value);
        if (tag < 0) continue;
        writeInt(tag);
        writeString(key);
        switch (tag) {
        case VAL_BOOLEAN: writeInt(any_cast<bool>(*value) ? 1 : 0); break;
        case VAL_INTEGER: writeInt(any_cast<int>(*value)); break;
        case VAL_LONG: writeLong(any_cast<int64_t>(*value)); break;
        case VAL_FLOAT: writeFloat(any_cast<float>(*value)); break;
        case VAL_DOUBLE: writeDouble(any_cast<double>(*value)); break;
        case VAL_STRING: writeString(any_cast<std::string>(*value)); break;
        case VAL_BUNDLE_ENTRY_BYTE: writeByte(any_cast<uint8_t>(*value)); break;
        case VAL_SHORT: writeInt(any_cast<int16_t>(*value)); break;
        case VAL_BUNDLE_ENTRY_CHAR: writeByte((uint8_t)any_cast<char>(*value)); break;
        case VAL_CHARSEQUENCE:
            writeCharSequence(any_cast<CharSequence*>(*value)->toUTF8());
            break;
        case VAL_PARCELABLE:
            writeParcelable(any_cast<Parcelable*>(*value), 0);
            break;
        case VAL_LIST: {
            const auto& list = any_cast<std::vector<Parcelable*>>(*value);
            writeInt((int)list.size());
            for (Parcelable* p : list) writeParcelable(p, 0);
            break;
        }
        case VAL_BUNDLE:
            writeBundle(*any_cast<Bundle*>(*value));
            break;
        case VAL_STRINGARRAY: writeStringArrayList(any_cast<std::vector<std::string>>(*value)); break;
        case VAL_BYTEARRAY: {
            const auto& v = any_cast<std::vector<int8_t>>(*value);
            writeInt((int)v.size());
            for (int8_t b : v) writeByte((uint8_t)b);
            break;
        }
        case VAL_INTARRAY: {
            const auto& v = any_cast<std::vector<int>>(*value);
            writeInt((int)v.size());
            for (int i : v) writeInt(i);
            break;
        }
        case VAL_LONGARRAY: {
            const auto& v = any_cast<std::vector<int64_t>>(*value);
            writeInt((int)v.size());
            for (int64_t l : v) writeLong(l);
            break;
        }
        case VAL_BOOLEANARRAY: {
            const auto& v = any_cast<std::vector<bool>>(*value);
            writeInt((int)v.size());
            for (bool b : v) writeInt(b ? 1 : 0);
            break;
        }
        case VAL_BUNDLE_ENTRY_FLOATARRAY: {
            const auto& v = any_cast<std::vector<float>>(*value);
            writeInt((int)v.size());
            for (float f : v) writeFloat(f);
            break;
        }
        case VAL_BUNDLE_ENTRY_DOUBLEARRAY: {
            const auto& v = any_cast<std::vector<double>>(*value);
            writeInt((int)v.size());
            for (double d : v) writeDouble(d);
            break;
        }
        case VAL_BUNDLE_ENTRY_SHORTARRAY: {
            const auto& v = any_cast<std::vector<int16_t>>(*value);
            writeInt((int)v.size());
            for (int16_t s : v) writeInt(s);
            break;
        }
        case VAL_BUNDLE_ENTRY_CHARARRAY: {
            const auto& v = any_cast<std::vector<char>>(*value);
            writeInt((int)v.size());
            for (char c : v) writeByte((uint8_t)c);
            break;
        }
        case VAL_BUNDLE_ENTRY_CHARSEQ_LIST: {
            const auto& v = any_cast<std::vector<CharSequence*>>(*value);
            writeInt((int)v.size());
            for (CharSequence* c : v) writeCharSequence(c->toUTF8());
            break;
        }
        case VAL_SPARSEARRAY: {
            const auto& sa = any_cast<SparseArray<Parcelable*>>(*value);
            writeInt((int)sa.size());
            for (size_t i = 0; i < sa.size(); i++) {
                writeInt(sa.keyAt(i));
                writeParcelable(sa.valueAt(i), 0);
            }
            break;
        }
        }
    }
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
