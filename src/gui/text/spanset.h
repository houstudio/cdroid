#ifndef __SPAN_SET_H__
#define __SPAN_SET_H__
#include <core/cdroidefs.h>
#include <core/predicate.h>
namespace cdroid{
class CDROID_PUBLIC_API SpanSet{
public:
    int numberOfSpans;
    const SpanFilter classType;
    std::vector<const ParcelableSpan*> spans;
    std::vector<int> spanStarts;
    std::vector<int> spanEnds;
    std::vector<int> spanFlags;
private:
    // Reused getSpans scratch (by-value API cost a temp vector per init).
    std::vector<const ParcelableSpan*> mAllSpans;
public:
    SpanSet(const SpanFilter&type):classType(type){
        numberOfSpans = 0;
    }

    void init(Spanned* spanned, int start, int limit) {
        spanned->getSpansInto(start, limit, classType, mAllSpans);
        const auto& allSpans = mAllSpans;
        const auto length = allSpans.size();

        if (length > 0 && (spans.empty() || spans.size() < length)) {
            // These arrays may end up being too large because of the discarded empty spans
            spans.resize(length);// = (E[]) Array.newInstance(classType, length);
            spanStarts.resize(length);// = new int[length];
            spanEnds.resize(length) ;// = new int[length];
            spanFlags.resize(length);// = new int[length];
        }

        const int prevNumberOfSpans = numberOfSpans;
        numberOfSpans = 0;
        for (size_t i = 0; i < length; i++) {
            auto span = allSpans[i];

            const int spanStart = spanned->getSpanStart(span);
            const int spanEnd = spanned->getSpanEnd(span);
            if (spanStart == spanEnd) continue;

            const int spanFlag = spanned->getSpanFlags(span);

            spans[numberOfSpans] = span;
            spanStarts[numberOfSpans] = spanStart;
            spanEnds[numberOfSpans] = spanEnd;
            spanFlags[numberOfSpans] = spanFlag;

            numberOfSpans++;
        }

        // cleanup extra spans left over from previous init() call
        if (numberOfSpans < prevNumberOfSpans) {
            // prevNumberofSpans was > 0, therefore spans != null
            //Arrays.fill(spans, numberOfSpans, prevNumberOfSpans, null);
            std::fill(spans.begin() + numberOfSpans, spans.begin() + prevNumberOfSpans, nullptr);
        }
    }

    bool hasSpansIntersecting(int start, int end) {
        for (int i = 0; i < numberOfSpans; i++) {
            // equal test is valid since both intervals are not empty by construction
            if (spanStarts[i] >= end || spanEnds[i] <= start) continue;
            return true;
        }
        return false;
    }

    int getNextTransition(int start, int limit) {
        for (int i = 0; i < numberOfSpans; i++) {
            const int spanStart = spanStarts[i];
            const int spanEnd = spanEnds[i];
            if (spanStart > start && spanStart < limit) limit = spanStart;
            if (spanEnd > start && spanEnd < limit) limit = spanEnd;
        }
        return limit;
    }

    void recycle() {
        if (!spans.empty()) {
            std::fill(spans.begin(),spans.end(),nullptr);
        }
        mAllSpans.clear();   // drop stale span pointers (capacity kept)
    }
};
}/**/
#endif/*__SPAN_SET_H__*/
