#ifndef __EASY_EDIT_SPAN_H__
#define __EASY_EDIT_SPAN_H__
#include <core/cdroidefs.h>
#include <text/parcelablespan.h>
namespace cdroid {

/*android-36 android.text.style.EasyEditSpan — used by Editor for the
  easy-delete/easy-edit UX. The PendingIntent ctor and the parcel surface
  are deferred (no PendingIntent in the port); the delete-enable flag is
  the ported state. Referenced as deferred by widget/editor.cc.*/
class CDROID_PUBLIC_API EasyEditSpan : public ParcelableSpan {
public:
    EasyEditSpan() : mDeleteEnabled(true) {}

    bool isDeleteEnabled() const { return mDeleteEnabled; }
    void setDeleteEnabled(bool value) { mDeleteEnabled = value; }

    EasyEditSpan* clone() const override { return new EasyEditSpan(*this); }
private:
    bool mDeleteEnabled;
};

} /* end namespace */
#endif /* __EASY_EDIT_SPAN_H__ */
