#ifndef __SPANNABLE_STRING_H__
#define __SPANNABLE_STRING_H__
#include <core/cdroidefs.h>
#include <core/predicate.h>
#include <text/textutils.h>
#include <text/textpaint.h>
#include <text/charsequence.h>
#include <algorithm>
#include <string>
#include <vector>
#include <tuple>
#include <memory>
#include <cassert>
#include <functional>
#include <stdexcept>

namespace cdroid {

class CDROID_PUBLIC_API Spanned : virtual public CharSequence {
public:
    enum {
        SPAN_POINT_MARK_MASK = 0x33,
        SPAN_MARK_MARK = 0x11,
        SPAN_MARK_POINT = 0x12,
        SPAN_POINT_MARK = 0x21,
        SPAN_POINT_POINT = 0x22,
        SPAN_PARAGRAPH = 0x33,
        SPAN_INCLUSIVE_EXCLUSIVE = SPAN_MARK_MARK,
        SPAN_INCLUSIVE_INCLUSIVE = SPAN_MARK_POINT,
        SPAN_EXCLUSIVE_EXCLUSIVE = SPAN_POINT_MARK,
        SPAN_EXCLUSIVE_INCLUSIVE = SPAN_POINT_POINT,
        SPAN_COMPOSING = 0x100,
        SPAN_INTERMEDIATE = 0x200,
        SPAN_USER_SHIFT = 24,
        SPAN_USER = 0xFFFFFFFF << SPAN_USER_SHIFT,
        SPAN_PRIORITY_SHIFT = 16,
        SPAN_PRIORITY = 0xFF << SPAN_PRIORITY_SHIFT
    };
public:
    virtual ~Spanned() = default;
    virtual std::vector<const ParcelableSpan*> getSpans(int start, int end, const SpanFilter&) const = 0;
    // Fill form (clears `out`): lets SpanSet::init reuse a scratch, no temp vector per call.
    virtual void getSpansInto(int start, int end, const SpanFilter& filter,
                              std::vector<const ParcelableSpan*>& out) const {
        auto spans = getSpans(start, end, filter);
        out.assign(spans.begin(), spans.end());
    }
    virtual int getSpanStart(const ParcelableSpan* what) const = 0;
    virtual int getSpanEnd(const ParcelableSpan* what) const = 0;
    virtual int getSpanFlags(const ParcelableSpan* what) const = 0;
    virtual int nextSpanTransition(int start, int limit, const SpanFilter& kind) const = 0;
};

class CDROID_PUBLIC_API Spannable : virtual public Spanned {
public:
    using Factory =std::function<Spannable*(CharSequence*)>;
    virtual ~Spannable() = default;
    virtual void setSpan(const ParcelableSpan* what, int start, int end, int flags) = 0;
    virtual void removeSpan(const ParcelableSpan* what) = 0;
    /* AOSP Spannable.removeSpan(Object what, int flags) (@hide): the default
       just delegates to the 1-arg overload. Implementations override it to
       honor SPAN_INTERMEDIATE — the span is removed but the onSpanRemoved
       notification is suppressed (framework-internal batch removals). */
    virtual void removeSpan(const ParcelableSpan* what, int flags) { removeSpan(what); }
};

class CDROID_PUBLIC_API SpannableStringInternal : virtual public Spanned {
protected:
    // One stored span plus its [start, end) bounds, flags, and ownership mode.
    // `owned == true`  => this container manages the span's lifetime (it is a
    //                     non-NoCopySpan passed to setSpan): the container deletes
    //                     it on removal/destruction and clones it on copy.
    // `owned == false` => BORROWED (a NoCopySpan: watcher or selection marker):
    //                     never deleted, never cloned; only its pointer is
    //                     (optionally) shared. Mirrors Android's NoCopySpan.
    struct CDROID_PUBLIC_API SpanRecord {
        ParcelableSpan* span;   // non-const; const is cast away once in addSpan()
        int start;
        int end;
        int flags;
        bool owned;
    };
    std::u16string mText;
    std::vector<SpanRecord> mSpans;
    /*Bumped by every structural mSpans mutation (insert/erase/clear — the
      centralized mutators and the SSB loops). Notification loops snapshot
      the recipients together with this counter: while it is unchanged the
      snapshot is known-valid and the per-recipient getSpanStart() liveness
      rescan (O(spans) per notified watcher) can be skipped; once a callback
      mutates the span set the loops fall back to the per-pointer check. AOSP
      needs none of this — GC keeps detached Java watchers alive.*/
    uint64_t mMutationEpoch = 0;

    // --- centralized span mutation: the owned/borrowed logic lives ONLY here ---
    // Insert. The SINGLE point where const is cast away and `owned` is decided.
    void addSpan(const ParcelableSpan* span, int start, int end, int flags);
    // Remove the first record whose span == `span` (pointer identity) and
    // dispose it. Returns true if a record was removed.
    bool removeSpanRecord(const ParcelableSpan* span);
    // Dispose every owned span, then clear the vector. Used by dtor/clearSpans.
    void deleteAllOwnedSpans();
    // Append a copy of `srcSpan` into `dest` at [newStart, newEnd): clone it if
    // the span is owned, share the raw pointer if borrowed, and honor
    // ignoreNoCopySpan (skip NoCopySpan entirely when true). The single clone
    // decision point, used by the copy-ctor and subSequence.
    static void appendSpanCopy(std::vector<SpanRecord>& dest, const ParcelableSpan* srcSpan,
                               int newStart, int newEnd, int flags, bool ignoreNoCopySpan);
    // Delete the span object iff this record owns it.
    static void disposeSpan(SpanRecord& r);

    // Deep-copy copy/assign: the implicit ops would bitwise-copy the owned raw
    // span pointers and double-free on destruction. These clone owned spans and
    // share borrowed (NoCopySpan) ones. Protected to prevent slicing copies of
    // the base (subclasses still get their own implicit public copy ops that
    // delegate here).
    SpannableStringInternal(const SpannableStringInternal& o);
    SpannableStringInternal& operator=(const SpannableStringInternal& o);

    SpannableStringInternal() = default;
    explicit SpannableStringInternal(const std::u16string& text) : mText(text) {}
public:
    SpannableStringInternal(const CharSequence* source, int start, int end, bool ignoreNoCopySpan);
    SpannableStringInternal(const CharSequence* source, int start, int end);
    SpannableStringInternal(const CharSequence* source);
    // Frees every owned span. Defined (not `= default`) so destruction releases
    // the spans this container owns; borrowed (NoCopySpan) spans are left alone.
    virtual ~SpannableStringInternal();

    String* toString() const override;
    std::string toUTF8() const override;
    std::u16string toUTF16() const override;   // fast path: return mText directly
    size_t length() const override;
    int charAt(int idx) const override;
    std::vector<const ParcelableSpan*> getSpans(int start, int end, const SpanFilter& filter) const override;
    void getSpansInto(int start, int end, const SpanFilter& filter,
                      std::vector<const ParcelableSpan*>& out) const override;
    int getSpanStart(const ParcelableSpan* what) const override;
    int getSpanEnd(const ParcelableSpan* what) const override;
    int getSpanFlags(const ParcelableSpan* what) const override;
    int nextSpanTransition(int start, int limit, const SpanFilter& kind) const override;
    void getChars(int start, int end, char16_t* dest, int destPos) const override;
    const char16_t* u16data() const override { return mText.data(); }
    // Each class returns its own type — SSI returns SSI*, SpannedString returns
    // SpannedString* (covariant). No forward declaration needed.
    SpannableStringInternal* subSequence(int start, int end) const override;
};

class CDROID_PUBLIC_API SpannedString : public SpannableStringInternal {
public:
    SpannedString() = default;
    SpannedString(const CharSequence*);
    explicit SpannedString(const std::u16string& text) : SpannableStringInternal(text) {}

    static SpannedString valueOf(const std::u16string& text) {
        return SpannedString(text);
    }

    SpannedString* subSequence(int start, int end) const override;
};

class CDROID_PUBLIC_API SpannableString : virtual public SpannableStringInternal, virtual public Spannable {
protected:
    void sendSpanAdded(const ParcelableSpan* what, int start, int end);
    void sendSpanRemoved(const ParcelableSpan* what, int start, int end);
    void sendSpanChanged(const ParcelableSpan* what, int ostart, int oend, int nstart, int nend);
public:
    SpannableString() = default;
    SpannableString(const CharSequence*, bool ignoreNoCopySpan);
    explicit SpannableString(const std::u16string& text) : SpannableStringInternal(text) {}

    void setSpan(const ParcelableSpan* what, int start, int end, int flags) override;
    void removeSpan(const ParcelableSpan* what) override;
    /* AOSP SpannableStringInternal.removeSpan(what, flags) (@hide): same
       removal as the 1-arg overload, but SPAN_INTERMEDIATE gates
       sendSpanRemoved (SpannableStringInternal.java:270). */
    void removeSpan(const ParcelableSpan* what, int flags) override;
};

}/*endof namespace*/
#endif/*__SPANNABLE_STRING_H__*/
