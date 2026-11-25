#ifndef __ANNOTATION_H__
#define __ANNOTATION_H__
#include <core/cdroidefs.h>
#include <string>
#include <text/parcelablespan.h>
namespace cdroid {

/*android-36 android.text.Annotation — a plain owned key/value ParcelableSpan
  (parcel surface itself is not ported; see parcelablespan.h).*/
class CDROID_PUBLIC_API Annotation : public ParcelableSpan {
public:
    Annotation(const std::string& key, const std::string& value)
        : mKey(key), mValue(value) {}

    const std::string& getKey() const { return mKey; }
    const std::string& getValue() const { return mValue; }

    Annotation* clone() const override { return new Annotation(*this); }
private:
    std::string mKey;
    std::string mValue;
};

} /* end namespace */
#endif /* __ANNOTATION_H__ */
