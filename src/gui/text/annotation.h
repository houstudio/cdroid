#ifndef __ANNOTATION_H__
#define __ANNOTATION_H__
#include <core/cdroidefs.h>
#include <string>
#include <text/parcelablespan.h>
#include <core/parcel.h>
#include <text/textutils.h>
namespace cdroid {

/*android-36 android.text.Annotation — a plain owned key/value ParcelableSpan
  with the full parcel face (per-class methods; spans do not inherit the
  core Parcelable, see parcelablespan.h).*/
class CDROID_PUBLIC_API Annotation : public ParcelableSpan {
public:
    Annotation(const std::string& key, const std::string& value)
        : mKey(key), mValue(value) {}

    /*android-36:36-39 — key then value, in the writeToParcel order.*/
    Annotation(Parcel& src) : mKey(src.readString()), mValue(src.readString()) {}

    const std::string& getKey() const { return mKey; }
    const std::string& getValue() const { return mValue; }

    /*android-36:41-62 — getSpanTypeId/describeContents/writeToParcel.*/
    int getSpanTypeId() const { return TextUtils::ANNOTATION; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {
        dest.writeString(mKey);
        dest.writeString(mValue);
    }

    Annotation* clone() const override { return new Annotation(*this); }
private:
    std::string mKey;
    std::string mValue;
};

} /* end namespace */
#endif /* __ANNOTATION_H__ */
