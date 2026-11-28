#ifndef __ALIGNMENT_SPAN_H__
#define __ALIGNMENT_SPAN_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
#include <text/layout.h>
#include <text/parcelablespan.h>
#include <text/textutils.h>
namespace cdroid {

class CDROID_PUBLIC_API AlignmentSpan : public ParagraphStyle {
public:
    explicit AlignmentSpan(Layout::Alignment alignment = Layout::ALIGN_NORMAL)
            : mAlignment(alignment) {}
    int getAlignment() const { return mAlignment; }

    AlignmentSpan* clone() const override { return new AlignmentSpan(*this); }

    class Standard;

private:
    int mAlignment;
};

class CDROID_PUBLIC_API AlignmentSpan::Standard : public AlignmentSpan {
public:
    explicit Standard(Layout::Alignment alignment) : AlignmentSpan(alignment) {}
    // android-36 AlignmentSpan.java:70-99 — only Standard carries the
    // parcel face (the AlignmentSpan interface stays a bare ParagraphStyle).
    // INTENTIONAL DIVERGENCE: AOSP writes the enum NAME string
    // (mAlignment.name(), read back via Layout.Alignment.valueOf); the
    // port stores the alignment as int, so the wire form is the int.
    explicit Standard(Parcel& src)
            : AlignmentSpan(static_cast<Layout::Alignment>(src.readInt())) {}
    int getSpanTypeId() const { return TextUtils::ALIGNMENT_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {
        dest.writeInt(getAlignment());
    }
    Standard* clone() const override { return new Standard(*this); }
};

} /* end namespace */
#endif /* __ALIGNMENT_SPAN_H__ */
