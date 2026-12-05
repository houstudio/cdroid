#ifndef __BUNDLE_H__
#define __BUNDLE_H__
#include <core/cdroidefs.h>
#include <core/basebundle.h>

namespace cdroid{
class CharSequence;
class Serializable;   // core/parcelable.h (java.io.Serializable marker)
}
namespace cdroid{
class CDROID_PUBLIC_API Bundle:public BaseBundle{
public:
    // androidx Bundle.putBundle / getBundle — store/retrieve a nested Bundle (data_ is protected).
    void putBundle(const std::string& key, Bundle* value){
        put_(key, value);
    }
    Bundle* getBundle(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return nullptr;
        try{ return any_cast<Bundle*>(it->second); }
        catch(const bad_any_cast&){ return nullptr; }
    }
    // android.os.Bundle.putParcelable / getParcelable — stores a borrowed
    // Parcelable* (the Bundle does not take ownership; AOSP stores a strong
    // reference, the single-threaded CDROID runtime borrows instead).
    // CharSequenceArrayList slot (borrowed pointers).
    void putCharSequenceArrayList(const std::string& key, const std::vector<CharSequence*>& value){
        put_(key, value);
    }
    std::vector<CharSequence*> getCharSequenceArrayList(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return {};
        try{ return any_cast<std::vector<CharSequence*>>(it->second); }
        catch(const bad_any_cast&){ return {}; }
    }
    // CharSequence slot (borrowed, like the parcelable slot).
    void putCharSequence(const std::string& key, CharSequence* value){
        put_(key, value);
    }
    CharSequence* getCharSequence(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return nullptr;
        try{ return any_cast<CharSequence*>(it->second); }
        catch(const bad_any_cast&){ return nullptr; }
    }
    // java.io.Serializable slot (borrowed marker cast).
    void putSerializable(const std::string& key, Serializable* value){
        put_(key, value);
    }
    Serializable* getSerializable(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return nullptr;
        try{ return any_cast<Serializable*>(it->second); }
        catch(const bad_any_cast&){ return nullptr; }
    }
    void putParcelable(const std::string& key, Parcelable* value){
        put_(key, value);
    }
    Parcelable* getParcelable(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return nullptr;
        try{ return any_cast<Parcelable*>(it->second); }
        catch(const bad_any_cast&){ return nullptr; }
    }
    // android.os.Bundle.putParcelableArray / getParcelableArray — borrowed
    // Parcelable* elements, same ownership note as putParcelable.
    void putParcelableArray(const std::string& key, const std::vector<Parcelable*>& value){
        put_(key, value);
    }
    std::vector<Parcelable*> getParcelableArray(const std::string& key) const{
        auto it = data_.find(key);
        if(it == data_.end()) return {};
        try{ return any_cast<std::vector<Parcelable*>>(it->second); }
        catch(const bad_any_cast&){ return {}; }
    }
};
}
#endif
