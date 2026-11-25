#ifndef __SPAN_WATCHER_H__
#define __SPAN_WATCHER_H__
#include <core/cdroidefs.h>

#include <text/parcelablespan.h>
#include <text/spannablestring.h>

namespace cdroid {

// NoCopySpan is inherited VIRTUALLY so that a class multiply inheriting
// SpanWatcher and TextWatcher (e.g. TextView::ChangeWatcher) has a SINGLE
// NoCopySpan subobject — otherwise dynamic_cast<NoCopySpan*> would be
// ambiguous and the span would be misclassified as owned (→ double-free).
class CDROID_PUBLIC_API SpanWatcher : virtual public NoCopySpan {
protected:
    std::shared_ptr<void*>mID;
public:
    SpanWatcher(){
        mID = std::make_shared<void*>(this);
    }
    SpanWatcher(const SpanWatcher&other){
        mID = other.mID;
    }
    SpanWatcher& operator=(const SpanWatcher&other){
        mID = other.mID;
        return *this;
    }
    bool operator == (const SpanWatcher&other)const{
        return mID == other.mID;
    }
    bool operator != (const SpanWatcher&other)const{
        return mID != other.mID;
    }

    virtual ~SpanWatcher() = default;
    virtual void onSpanAdded(Spannable& text, const ParcelableSpan* what, int start, int end) = 0;
    virtual void onSpanRemoved(Spannable& text, const ParcelableSpan* what, int start, int end) = 0;
    virtual void onSpanChanged(Spannable& text, const ParcelableSpan* what, int ostart, int oend, int nstart, int nend) = 0;
    //std::function<void(Spanned&,const ParcelableSpan*,int,int)>onSpanAdded;
    //std::function<void(Spanned&,const ParcelableSpan*,int,int)>onSpanRemoved;
    //std::function<void(Spanned&,const ParcelableSpan*,int,int,int,int)>onSpanChanged;
};

}/* namespace cdroid */
#endif/*__SPAN_WATCHER_H__*/
