#ifndef __CDROID_BASEBUNDLE_H__
#define __CDROID_BASEBUNDLE_H__
#include <core/cdroidefs.h>
#include <porting/cdlog.h>   // LOGW (typeWarning; view.h precedent for public headers)

#include <string>
#include <cstdint>
#include <stdexcept>
#include <typeinfo>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <core/any.h>
#include <core/sparsearray.h>

namespace cdroid {
using namespace nonstd;
class Parcelable;
class CDROID_PUBLIC_API BaseBundle {
protected:
    std::unordered_map<std::string, any> data_; // protected: mirrors Android's package-private (Bundle subclass needs direct access for putBundle/getBundle)
    // AOSP BaseBundle stores into an ArrayMap — insertion-ordered. keySet()
    // must preserve put order for consumers like Intent::toUriInner that
    // serialize extras in insertion order (CTS IntentTest#testUris asserts
    // the exact URI string).
    std::vector<std::string> keyOrder_;

    // Single funnel for every put: keeps keyOrder_ consistent with data_.
    template<typename T>
    void put_(const std::string& key, T&& value) {
        if (data_.find(key) == data_.end()) keyOrder_.push_back(key);
        data_[key] = std::forward<T>(value);
    }

    /* AOSP typeWarning (BaseBundle.java:1147): a wrong-typed get logs and
     * returns the default — the getters never throw. */
    static void typeWarning(const std::string& key) {
        LOGW("Key %s expected a different type; returning the default value.",
             key.c_str());
    }
public:
    // Put methods for single values

    void putByte(const std::string& key, uint8_t value){
        put_(key, value);
    }

    void putShort(const std::string& key, int16_t value){
        put_(key, value);
    }

    // android.os.BaseBundle.putChar — char extras (Intent 'c.' URI entries,
    // getIntentOld "c." legs).
    void putChar(const std::string& key, char value){
        put_(key, value);
    }

    void putInt(const std::string& key, int value) {
        put_(key, value);
    }

    void putLong(const std::string& key,int64_t value){
        put_(key, value);
    }

    void putFloat(const std::string& key, float value) {
        put_(key, value);
    }

    void putDouble(const std::string& key, double value) {
        put_(key, value);
    }

    void putString(const std::string& key, const std::string& value) {
        put_(key, value);
    }

    void putBoolean(const std::string& key, bool value) {
        put_(key, value);
    }

    // Put methods for arrays
    void putByteArray(const std::string& key, const std::vector<int8_t>& value){
        put_(key, value);
    }

    void putShortArray(const std::string& key, const std::vector<int16_t>& value){
        put_(key, value);
    }

    void putCharArray(const std::string& key, const std::vector<char>& value){
        put_(key, value);
    }

    void putIntArray(const std::string& key, const std::vector<int>& value) {
        put_(key, value);
    }

    void putLongArray(const std::string& key, const std::vector<int64_t>& value) {
        put_(key, value);
    }

    void putFloatArray(const std::string& key, const std::vector<float>& value) {
        put_(key, value);
    }

    void putDoubleArray(const std::string& key, const std::vector<double>& value) {
        put_(key, value);
    }

    void putStringArray(const std::string& key, const std::vector<std::string>& value) {
        put_(key, value);
    }

    void putBooleanArray(const std::string& key, const std::vector<bool>& value) {
        put_(key, value);
    }

    // AOSP Bundle.putSparseParcelableArray — keyed presenter/view state. The
    // stored pointers are borrowed (the producer keeps them alive), matching
    // the existing pointer-semantic getters.
    void putSparseParcelableArray(const std::string& key, const SparseArray<Parcelable*>& value) {
        put_(key, value);
    }
    SparseArray<Parcelable*> getSparseParcelableArray(const std::string& key) const{
        return containsKey(key) ? getValue<SparseArray<Parcelable*>>(key)
                                : SparseArray<Parcelable*>();
    }

    // Get methods for single values
    int8_t getByte(const std::string& key) const{
        return getValue<int8_t>(key);
    }

    int16_t getShort(const std::string&key) const{
        return getValue<int16_t>(key);
    }
    int getInt(const std::string& key) const {
        return getValue<int>(key);
    }

    // android.os.Bundle getXxx(key, defaultValue) overloads: return the
    // default when the key is absent (AOSP semantics; the single-arg form
    // above cannot express "missing").
    int getInt(const std::string& key, int def) const {
        return getValue<int>(key, def);
    }
    int64_t getLong(const std::string& key, int64_t def) const {
        return getValue<int64_t>(key, def);
    }
    float getFloat(const std::string& key, float def) const {
        return getValue<float>(key, def);
    }
    bool getBoolean(const std::string& key, bool def) const {
        return getValue<bool>(key, def);
    }

    int64_t getLong(const std::string& key) const {
        return getValue<int64_t>(key);
    }

    float getFloat(const std::string& key) const {
        return getValue<float>(key);
    }

    double getDouble(const std::string& key) const {
        return getValue<double>(key);
    }

    std::string getString(const std::string& key) const {
        return getValue<std::string>(key);
    }

    bool getBoolean(const std::string& key) const {
        return getValue<bool>(key);
    }

    // Get methods for arrays
     std::vector<int8_t> getByteArray(const std::string& key) const {
        return getValue<std::vector<int8_t>>(key);
    }

    std::vector<int16_t> getShortArray(const std::string& key) const {
        return getValue<std::vector<int16_t>>(key);
    }

    // AOSP null -> empty vector (see getBooleanArray).
    std::vector<char> getCharArray(const std::string& key) const {
        return containsKey(key) ? getValue<std::vector<char>>(key) : std::vector<char>();
    }

    std::vector<int> getIntArray(const std::string& key) const {
        return getValue<std::vector<int>>(key);
    }

    std::vector<int64_t> getLongArray(const std::string& key) const {
        return getValue<std::vector<int64_t>>(key);
    }

    std::vector<float> getFloatArray(const std::string& key) const {
        return getValue<std::vector<float>>(key);
    }

    std::vector<double> getDoubleArray(const std::string& key) const {
        return getValue<std::vector<double>>(key);
    }

    std::vector<std::string> getStringArray(const std::string& key) const {
        return getValue<std::vector<std::string>>(key);
    }

    std::vector<bool> getBooleanArray(const std::string& key) const {
        return getValue<std::vector<bool>>(key);
    }

    // Check if a key exists
    bool containsKey(const std::string& key) const {
        return data_.find(key) != data_.end();
    }

    // Remove a key-value pair
    void remove(const std::string& key) {
        data_.erase(key);
        keyOrder_.erase(std::remove(keyOrder_.begin(), keyOrder_.end(), key), keyOrder_.end());
    }

    // Clear all key-value pairs
    void clear() {
        data_.clear();
        keyOrder_.clear();
    }

    // Get the size of the bundle
    size_t size() const {
        return data_.size();
    }

    // Check if the bundle is empty
    bool isEmpty() const {
        return data_.empty();
    }
    // Copy all key-values from `other` into this bundle (androidx Bundle.putAll).
    // Iterates `other` in insertion order so this bundle's keySet order stays
    // AOSP ArrayMap-shaped.
    void putAll(const BaseBundle& other) {
        for (const auto& k : other.keyOrder_) {
            put_(k, other.data_.at(k));
        }
    }
    // Return all keys (androidx Bundle.keySet) — insertion order (ArrayMap).
    std::vector<std::string> keySet() const {
        return keyOrder_;
    }

    // Raw cell access for type-probing consumers — Intent::toUriInner's
    // instanceof chain over extras reads the any itself; nullptr when absent.
    const any* find(const std::string& key) const {
        auto it = data_.find(key);
        return it == data_.end() ? nullptr : &it->second;
    }

    template<typename T>
    T getValue(const std::string& key) const {
        auto it = data_.find(key);
        if (it == data_.end()) {
            return T();
        }
        try {
            return any_cast<T>(it->second);
        } catch (const bad_any_cast& e) {
            typeWarning(key);
            return T();
        }
    }

    template<typename T>
    T getValue(const std::string& key,const T&defaultValue) const {
        auto it = data_.find(key);
        if (it == data_.end()) {
            return defaultValue;
        }
        try {
            return any_cast<T>(it->second);
        } catch (const bad_any_cast& e) {
            typeWarning(key);
            return defaultValue;
        }
    }

};

} // namespace cdroid

#endif // __CDROID_BASEBUNDLE_H__
