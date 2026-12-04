#ifndef __EASY_EDIT_SPAN_H__
#define __EASY_EDIT_SPAN_H__
#include <core/cdroidefs.h>
#include <text/parcelablespan.h>
#include <core/parcel.h>
#include <text/textutils.h>
namespace cdroid {

/*android-36 android.text.style.EasyEditSpan — used by Editor for the
  easy-delete/easy-edit UX. The PendingIntent ctor is deferred (no
  PendingIntent in the port); the delete-enable flag is the ported state.
  Referenced as deferred by widget/editor.cc. The parcel face ports the
  AOSP PendingIntent slot (android-36:85/101) as an explicit null-marker
  int: writeInt(0) is exactly what the port's writeParcelable(nullptr)
  emits (core/parcel.cc), and the ctor consumes it with readInt —
  readParcelable itself reads nothing, so an explicit int keeps the byte
  stream balanced across the round-trip.*/
class CDROID_PUBLIC_API EasyEditSpan : public ParcelableSpan {
public:
    EasyEditSpan() : mDeleteEnabled(true) {}

    /*android-36:84-87 — pending-intent null marker first, then the flag
      (the same order writeToParcel writes).*/
    EasyEditSpan(Parcel& source) {
        source.readInt();   // null marker for the un-ported PendingIntent
        mDeleteEnabled = (source.readByte() == 1);
    }

    bool isDeleteEnabled() const { return mDeleteEnabled; }
    void setDeleteEnabled(bool value) { mDeleteEnabled = value; }

    /*android-36:89-113 — getSpanTypeId/describeContents/writeToParcel
      (per-class methods; spans do not inherit the core Parcelable).*/
    int getSpanTypeId() const { return TextUtils::EASY_EDIT_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {
        dest.writeInt(0);   // null marker for the un-ported PendingIntent
        dest.writeByte(mDeleteEnabled ? 1 : 0);
    }

    EasyEditSpan* clone() const override { return new EasyEditSpan(*this); }
private:
    bool mDeleteEnabled;
};

} /* end namespace */
#endif /* __EASY_EDIT_SPAN_H__ */
