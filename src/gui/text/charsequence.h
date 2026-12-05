#ifndef __CHAR_SEQUENCE_H__
#define __CHAR_SEQUENCE_H__
#include <core/cdroidefs.h>

#include <string>
#include <text/parcelablespan.h>   // ParcelableSpan — CharSequence's base

namespace cdroid {

class String; // forward declaration (text/String.h); toString() returns it.
              // Not #included here to avoid a circular include — String derives
              // from CharSequence, so String.h must include this header.

// A CharSequence is a readable sequence of char16_t code units — the base of
// CDROID's text model (String, Spanned/Spannable, Editable, ...). Mirrors
// java.lang.CharSequence.
//
// ACCESSOR CONVENTION (widget/state classes):
//   - setters overload:  setXXX(const std::u16string&) beside the utf8 face;
//   - getters pair:       getXXX() stays std::string (utf8 face, existing
//                         callers untouched) + getXXXU16() returns the UTF-16
//                         form (often by reference into u16 storage);
//   - NO silent return-type switches on existing getters;
//   - resource faces keep the AOSP-named doors: Context/TypedArray
//     getText (UTF-16) vs getString (UTF-8).
//
// ENCODING CONTRACT: the text stack is char16_t (UTF-16) end-to-end, matching
// AOSP. std::string (UTF-8) exists only at I/O boundaries — widget utf8
// overloads (setText(const std::string&)), resource loading, logging — and
// crosses via toUTF8()/utf8_utf16(). New APIs below the widget layer take
// CharSequence*/std::u16string/char16_t views, never UTF-8.
class CDROID_PUBLIC_API CharSequence : virtual public ParcelableSpan {
public:
    virtual ~CharSequence() = default;
    virtual size_t length() const = 0;
    virtual int charAt(int) const = 0;
    virtual CharSequence* subSequence(int, int) const { return nullptr; }
    virtual void getChars(int start, int end, char16_t* dest, int destPos) const = 0;

    // Zero-copy contiguous UTF-16 view for the measure/draw fast paths.
    // Non-null means the sequence's UTF-16 code units sit back-to-back with
    // data()[0] == charAt(0) for length() units, so callers can hand the
    // pointer straight to minikin instead of flattening through a scratch
    // buffer (char16scratch.h). BORROWED and expression-scoped: never store
    // it past the call that asked for it; mutation invalidates it. Computed
    // sequences (Layout::Ellipsizer, PasswordCharSequence, user classes)
    // return nullptr and keep the getChars/scratch fallback.
    virtual const char16_t* u16data() const { return nullptr; }

    // Android rule: CharSequence.toString() returns a String. The returned
    // pointer is OWNED BY THE CALLER (same contract as subSequence). String is
    // only forward-declared above; it is complete wherever toString() is
    // actually defined or called.
    virtual String* toString() const = 0;

    // Encoding-explicit accessors (by value — no ownership burden). The old
    // toU16String() was removed because it overlapped toUTF16(); call toUTF16()
    // for UTF-16 code units and toUTF8() for UTF-8 bytes.
    virtual std::string toUTF8() const = 0;
    virtual std::u16string toUTF16() const = 0;

    // Implicit conversion so `std::string s = charSeq;` / `std::u16string u = charSeq;`
    // are legal, and so CharSequence composes with std::string concatenation.
    // (Conversion operators must be non-static members per C++ — there is no
    // free-function form.) These coexist with the operator+ free functions below:
    // for `str + charSeq` the explicit operator+(std::string, CharSequence) is a
    // strictly better match (no user-defined conversion) than converting charSeq
    // to std::string and using std::string + std::string, so no ambiguity.
    operator std::string() const { return toUTF8(); }
    operator std::u16string() const { return toUTF16(); }
};

// Free-function concatenation between std::string / literals and any
// CharSequence. Result is UTF-8 (std::string), the common I/O form.
inline std::string operator+(const std::string& lhs, const CharSequence& rhs) {
    return lhs + rhs.toUTF8();
}
inline std::string operator+(const CharSequence& lhs, const std::string& rhs) {
    return lhs.toUTF8() + rhs;
}
inline std::string operator+(const char* lhs, const CharSequence& rhs) {
    return std::string(lhs) + rhs.toUTF8();
}
inline std::string operator+(const CharSequence& lhs, const char* rhs) {
    return lhs.toUTF8() + std::string(rhs);
}

} // namespace cdroid

#endif // __CHAR_SEQUENCE_H__
