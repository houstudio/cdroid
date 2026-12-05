#ifndef __SPANNABLE_STRING_BUILDER_H__
#define __SPANNABLE_STRING_BUILDER_H__
#include <core/cdroidefs.h>

#include <core/predicate.h>
#include <text/textutils.h>
#include <text/textpaint.h>
#include <text/spannablestring.h>
#include <text/editable.h>
#include <vector>

namespace cdroid {

class InputFilter;

class CDROID_PUBLIC_API SpannableStringBuilder : public SpannableString, virtual public Spannable, virtual public Editable {
public:
    SpannableStringBuilder() = default;
    explicit SpannableStringBuilder(const std::u16string& text);
    SpannableStringBuilder(const CharSequence*);
    // Copy of the [start, end) slice, including its spans (AOSP SSB ctor).
    SpannableStringBuilder(const CharSequence* source, int start, int end);

    void setSpan(const ParcelableSpan* what, int start, int end, int flags) override;
    void removeSpan(const ParcelableSpan* what) override;
    /* AOSP @hide SpannableStringBuilder.removeSpan(what, flags): same removal
       path; SPAN_INTERMEDIATE suppresses the sendSpanRemoved notification
       (SSB.java:799 -> private removeSpan(i, flags)). */
    void removeSpan(const ParcelableSpan* what, int flags) override;
    void shiftSpans(int index, int delta);
    void adjustSpansForReplace(int start, int end, int delta);

    // Keep the inherited 3-arg getSpans visible next to the 4-arg overload.
    using SpannableStringInternal::getSpans;
    /* AOSP @hide SpannableStringBuilder.getSpans(start, end, kind, boolean
       sortByInsertionOrder). true  -> same output as the public 3-arg path
       (priority DESC, insertion ASC). false -> AOSP skips its heap sort and
       returns the interval-tree walk order: its span array is kept sorted by
       span start (restoreInvariants invariant 1, stable for equal starts),
       walked ascending with the same priority hoist — i.e. priority DESC,
       stable over (start ASC, insertion ASC). Layout::getParagraphSpans is
       the framework consumer of the false flavor. */
    std::vector<const ParcelableSpan*> getSpans(int queryStart, int queryEnd,
                                                const SpanFilter& kind,
                                                bool sortByInsertionOrder) const;

    Editable& append(const CharSequence& text);
    SpannableStringBuilder& append(const std::u16string&text,int flags);
    SpannableStringBuilder& append(const std::u16string&text, const ParcelableSpan* what, int flags);
    SpannableStringBuilder& append(const std::u16string& text, const std::vector<const ParcelableSpan*>& whats, int flags);
    SpannableStringBuilder& append(const CharSequence& text, const ParcelableSpan* what, int flags);
    SpannableStringBuilder& append(const CharSequence& text, const std::vector<const ParcelableSpan*>& whats, int flags);

    Editable& append(const CharSequence& text, int start, int end);
    Editable& insert(int where, const CharSequence& text);
    SpannableStringBuilder& deleteText(int start, int end);
    void getChars(int start, int end, char16_t* dest, int destPos) const override;
    
    // Editable interface methods
    Editable& replace(int st, int en, const CharSequence& source, int start, int end) override;
    Editable& replace(int st, int en, const CharSequence& text) override;
    Editable& insert(int where, const CharSequence& text, int start, int end) override;
    Editable& Delete(int st, int en) override;
    Editable& append(char16_t text) override;
    void clear() override;
    void clearSpans() override;
    void setFilters(InputFilter** filters, int count) override;
    InputFilter** getFilters(int* outCount) const override;

    // Appendable interface methods
    Appendable& append(const char16_t* s, int start, int len) override;

private:
    // Borrowed (caller-/TextView-owned) InputFilter pointers; never deleted here.
    // Applied to the replacement text at the top of replace() — the single edit
    // chokepoint — matching Android SpannableStringBuilder.replace.
    std::vector<InputFilter*> m_filters;
};

}/* namespace cdroid */
#endif/*__SPANNABLE_STRING_BUILDER_H__*/
