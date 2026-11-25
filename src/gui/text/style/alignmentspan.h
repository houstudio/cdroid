#ifndef __ALIGNMENT_SPAN_H__
#define __ALIGNMENT_SPAN_H__
#include <core/cdroidefs.h>
#include <text/layout.h>
#include <text/parcelablespan.h>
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
    Standard* clone() const override { return new Standard(*this); }
};

} /* end namespace */
#endif /* __ALIGNMENT_SPAN_H__ */
