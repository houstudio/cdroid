#ifndef __TAB_STOP_SPAN_H__
#define __TAB_STOP_SPAN_H__
#include <text/parcelablespan.h>
namespace cdroid {

class TabStopSpan : public ParagraphStyle {
public:
    class Standard;
    virtual int getTabStop() const { return 0; }
};

// android-36 TabStopSpan.Standard
class TabStopSpan::Standard : public TabStopSpan {
public:
    explicit Standard(int offset) : mTabOffset(offset) {}
    int getTabStop() const override { return mTabOffset; }
    Standard* clone() const override { return new Standard(*this); }
private:
    int mTabOffset;
};

} /* end namespace */
#endif /* __TAB_STOP_SPAN_H__ */
