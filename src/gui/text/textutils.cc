#include <cstring>
#include <sstream>
#include <cstdarg>
#include <cassert>
#include <climits>
#include <stdexcept>
#include <core/predicate.h>
#include <text/character.h>
#include <text/spannablestringbuilder.h>
#include <text/textutils.h>
#include <text/bidiformatter.h>
#include <text/String.h>
#include <core/context.h>
#include <unicode/uchar.h>
#include <unicode/unorm2.h>
#include <porting/cdlog.h>
#include <text/measuredparagraph.h>
#include <view/gravity.h>  // LayoutDirection (getLayoutDirectionFromLocale result)
namespace cdroid{

const auto ObjectFilter =Predicate<const ParcelableSpan*>([](const ParcelableSpan* span){return dynamic_cast<const ParcelableSpan*>(span) != nullptr;});
const auto ReplacementSpanFilter=Predicate<const ParcelableSpan*>([](const ParcelableSpan* span){return dynamic_cast<const ReplacementSpan*>(span) != nullptr;});

const std::u16string& TextUtils::getEllipsisString(TextUtils::TruncateAt method) {
    // UTF-16 constants; codepoints verified against AOSP TextUtils.java:94-95
    // (U+2026 HORIZONTAL ELLIPSIS / U+2025 TWO DOT LEADER, TWO_DOTS only for
    // END_SMALL). The old UTF-8 returns were decoded back on every call.
    static const std::u16string ELLIPSIS_NORMAL(u"\u2026"); // HORIZONTAL ELLIPSIS (…)
    static const std::u16string ELLIPSIS_TWO_DOTS(u"\u2025"); // TWO DOT LEADER (‥)
    return (method == TextUtils::TruncateAt::END_SMALL) ? ELLIPSIS_TWO_DOTS : ELLIPSIS_NORMAL;
}

void TextUtils::getChars(const CharSequence* s, int start, int end, char16_t* dest, int destoff) {
    /*Class<? extends CharSequence> c = s.getClass();
    if (c == String.class)
        ((String) s).getChars(start, end, dest, destoff);
    else if (c == StringBuffer.class)
        ((StringBuffer) s).getChars(start, end, dest, destoff);
    else if (c == StringBuilder.class)
        ((StringBuilder) s).getChars(start, end, dest, destoff);
    else if (s instanceof GetChars)
        ((GetChars) s).getChars(start, end, dest, destoff);
    else {
        for (int i = start; i < end; i++)
            dest[destoff++] = s.charAt(i);
    }*/
     s->getChars(start, end, dest, destoff);
}

int TextUtils::indexOf(const CharSequence* s, char16_t ch, int start) {
    return indexOf(s, ch, start, s->length());
}

int TextUtils::indexOf(const CharSequence* s, char16_t ch, int start, int end) {
    for (int i = start; i < end; i++)
        if (s->charAt(i) == ch)
            return i;
    return -1;
}

int TextUtils::lastIndexOf(const CharSequence* s, char16_t ch) {
    return lastIndexOf(s, ch, s->length() - 1);
}

int TextUtils::lastIndexOf(const CharSequence* s, char16_t ch, int last) {
    return lastIndexOf(s, ch, 0, last);
}

int TextUtils::lastIndexOf(const CharSequence* s, char16_t ch, int start, int last) {
    if (last < 0)
        return -1;
    if (last >= s->length())
        last = s->length() - 1;

    const int end = last + 1;

    for (int i = end - 1; i >= start; i--)
        if (s->charAt(i) == ch)
            return i;
    return -1;
}

int TextUtils::indexOf(const CharSequence* s, const CharSequence* needle) {
    return indexOf(s, needle, 0, s->length());
}

int TextUtils::indexOf(const CharSequence* s,const CharSequence* needle, int start) {
    return indexOf(s, needle, start, s->length());
}

int TextUtils::indexOf(const CharSequence* s,const CharSequence* needle, int start, int end) {
    int nlen = needle->length();
    if (nlen == 0)
        return start;
    char16_t c = needle->charAt(0);
    for (;;) {
        start = indexOf(s, c, start);
        if (start > end - nlen) {
            break;
        }
        if (start < 0) {
            return -1;
        }
        if (regionMatches(s, start, needle, 0, nlen)) {
            return start;
        }
        start++;
    }
    return -1;
}

bool TextUtils::regionMatches(const CharSequence* one, int toffset, const CharSequence* two, int ooffset, int len) {
    int tempLen = 2 * len;
    if (tempLen < len) {
        // Integer overflow; len is unreasonably large
        //throw new IndexOutOfBoundsException();
    }
    std::vector<char16_t> temp(tempLen);

    getChars(one, toffset, toffset + len, temp.data(), 0);
    getChars(two, ooffset, ooffset + len, temp.data(), len);

    bool match = true;
    for (int i = 0; i < len; i++) {
        if (temp[i] != temp[i + len]) {
            match = false;
            break;
        }
    }
    return match;
}

std::u16string TextUtils::substring(const CharSequence* source, int start, int end) {
    std::u16string out((size_t)std::max(0, end - start), u'\0');
    getChars(source, start, end, &out[0], 0);
    return out;
}

std::vector<std::string> TextUtils::split(const std::string& text, const std::string& delim) {
    std::vector<std::string> elems;
    size_t pos = 0;
    size_t len = text.length();
    size_t delim_len = delim.length();
    if (delim_len == 0) return elems;
    while (pos < len){
        auto find_pos = text.find(delim, pos);
        if (find_pos==std::string::npos){
            elems.push_back(text.substr(pos, len - pos));
            break;
        }
        elems.push_back(text.substr(pos, find_pos - pos));
        pos = find_pos + delim_len;
    }
    return elems;
}

std::vector<std::string> TextUtils::split(const std::string& s,int delim){
    std::vector<std::string> elems;
    size_t pos = 0;
    size_t len = s.length();
    while (pos < len){
        auto find_pos = s.find(delim, pos);
        if (find_pos == std::string::npos){
            elems.push_back(s.substr(pos, len - pos));
            break;
        }
        elems.push_back(s.substr(pos, find_pos - pos));
        pos = find_pos + 1;
    }
    return elems;
}

CharSequence* TextUtils::stringOrSpannedString(CharSequence* source) {
    // Mirrors AOSP TextUtils.stringOrSpannedString: a Spanned is wrapped in a
    // fresh SpannedString, anything else is flattened via toString(). The result
    // is ALWAYS a newly-allocated, CALLER-OWNED CharSequence* (delete it when
    // done — e.g. TextView folds it into mText, which TextView owns). The former
    // `if (SpannedString) return source;` shortcut returned a BORROWED pointer
    // in that one branch but owned in the others — an ownership trap for any
    // caller that deletes the result. Dropped so ownership is uniform, matching
    // Android (which always allocates: new SpannedString or toString()).
    if (source == nullptr)
        return nullptr;
    if (dynamic_cast<Spanned*>(source))
        return new SpannedString(source);
    return source->toString();
}

bool TextUtils::isEmpty(const CharSequence* str) {
    return (str == nullptr) || (str->length() == 0);
}

bool TextUtils::isEmpty(const std::string&str){
    return str.empty();
}

std::wstring TextUtils::utf8tounicode(const std::string& utf8){
    size_t u8len = utf8.size() + 8;
    std::unique_ptr<wchar_t[]> out(new wchar_t[u8len]);
    wchar_t* pout = out.get();
    for(int i = 0; i < (int)utf8.length(); ){
        const unsigned char* p = (const unsigned char*)(utf8.c_str() + i);
        int e = 0, n = 0;
        if(*p >= 0xfc) {          /* 6 bytes */
            e = (p[0] & 0x01) << 30;
            e |= (p[1] & 0x3f) << 24;
            e |= (p[2] & 0x3f) << 18;
            e |= (p[3] & 0x3f) << 12;
            e |= (p[4] & 0x3f) << 6;
            e |= (p[5] & 0x3f);
            n = 6;
        } else if(*p >= 0xf8) {  /* 5 bytes */
            e = (p[0] & 0x03) << 24;
            e |= (p[1] & 0x3f) << 18;
            e |= (p[2] & 0x3f) << 12;
            e |= (p[3] & 0x3f) << 6;
            e |= (p[4] & 0x3f);
            n = 5;
        } else if(*p >= 0xf0) {  /* 4 bytes */
            e = (p[0] & 0x07) << 18;
            e |= (p[1] & 0x3f) << 12;
            e |= (p[2] & 0x3f) << 6;
            e |= (p[3] & 0x3f);
            n = 4;
        } else if(*p >= 0xe0) {  /* 3 bytes */
            e = (p[0] & 0x0f) << 12;
            e |= (p[1] & 0x3f) << 6;
            e |= (p[2] & 0x3f);
            n = 3;
        } else if(*p >= 0xc0) {  /* 2 bytes */
            e = (p[0] & 0x1f) << 6;
            e |= (p[1] & 0x3f);
            n = 2;
        } else {                 /* 1 byte */
            e = p[0];
            n = 1;
        }
        *pout++ = e;
        i += n;
    }
    *pout = L'\0';
    return std::wstring(out.get());
}

std::string TextUtils::unicode2utf8(const std::wstring& u32s){
    const int u8len = u32s.length() * 4 + 8;
    std::unique_ptr<char[]> out(new char[u8len]);
    char* pout = out.get();
    for(size_t i = 0; i < u32s.length(); i++){
        wchar_t wc = u32s[i];
        int count = 0;
        if (wc < 0x80)         count = 1;
        else if (wc < 0x800)   count = 2;
        else if (wc < 0x10000) count = 3;
        else if (wc < 0x110000) count = 4;
        else continue;
        
        unsigned char* s = (unsigned char*)pout;
        switch (count){
        case 4: s[3] = 0x80 | (wc & 0x3f); wc = wc >> 6; wc |= 0x10000;
        case 3: s[2] = 0x80 | (wc & 0x3f); wc = wc >> 6; wc |= 0x800;
        case 2: s[1] = 0x80 | (wc & 0x3f); wc = wc >> 6; wc |= 0xc0;
        case 1: s[0] = wc;
        }
        pout += count;
    }
    *pout = 0;
    return std::string(out.get());
}

std::string TextUtils::utf16_utf8(const std::u16string&utf16){
    return utf16_utf8((const uint16_t*)utf16.c_str(),(size_t)utf16.length());
}

std::string TextUtils::utf16_utf8(const uint16_t*utf16,size_t len){
    if (utf16 == nullptr || len == 0) return "";
    std::unique_ptr<char[]> out(new char[len * 4 + 1]);
    char* pout = out.get();
    for(size_t i = 0; i < len; ){
        uint32_t wc = utf16[i];
        int count = 0;
        if (wc < 0x80) {
            count = 1;
        } else if (wc < 0x800) {
            count = 2;
        } else if (wc < 0xD800 || wc > 0xDFFF) {
            count = 3;
        } else if (wc >= 0xD800 && wc <= 0xDBFF && i + 1 < len) {
            uint32_t wc2 = utf16[i + 1];
            if (wc2 >= 0xDC00 && wc2 <= 0xDFFF) {
                wc = ((wc - 0xD800) << 10) | (wc2 - 0xDC00) + 0x10000;
                count = 4;
                i++;
            } else {
                i++;
                continue;
            }
        } else {
            i++;
            continue;
        }

        unsigned char* s = (unsigned char*)pout;
        switch (count){
        case 4: s[3] = 0x80 | (wc & 0x3f); wc >>= 6; s[2] = 0x80 | (wc & 0x3f); wc >>= 6; s[1] = 0x80 | (wc & 0x3f); wc >>= 6; s[0] = 0xf0 | wc; break;
        case 3: s[2] = 0x80 | (wc & 0x3f); wc >>= 6; s[1] = 0x80 | (wc & 0x3f); wc >>= 6; s[0] = 0xe0 | wc; break;
        case 2: s[1] = 0x80 | (wc & 0x3f); wc >>= 6; s[0] = 0xc0 | wc; break;
        case 1: s[0] = wc; break;
        }
        pout += count;
        i++;
    }
    *pout = 0;
    return std::string(out.get());
}

const std::u16string TextUtils::utf8_utf16(const std::string& utf8){
    size_t u8len = utf8.size() + 8;
    std::unique_ptr<char16_t[]> out(new char16_t[u8len]);
    char16_t* pout = out.get();
    for(int i = 0; i < (int)utf8.length(); ){
        const unsigned char* p = (const unsigned char*)(utf8.c_str() + i);
        int e = 0, n = 0;
        if(*p >= 0xf0) {  /* 4 bytes - surrogate pair */
            e = (p[0] & 0x07) << 18;
            e |= (p[1] & 0x3f) << 12;
            e |= (p[2] & 0x3f) << 6;
            e |= (p[3] & 0x3f);
            n = 4;
            if (e >= 0x10000) {
                e -= 0x10000;
                *pout++ = (char16_t)(0xD800 | (e >> 10));
                *pout++ = (char16_t)(0xDC00 | (e & 0x3FF));
                i += n;
                continue;
            }
        } else if(*p >= 0xe0) {  /* 3 bytes */
            e = (p[0] & 0x0f) << 12;
            e |= (p[1] & 0x3f) << 6;
            e |= (p[2] & 0x3f);
            n = 3;
        } else if(*p >= 0xc0) {  /* 2 bytes */
            e = (p[0] & 0x1f) << 6;
            e |= (p[1] & 0x3f);
            n = 2;
        } else {                 /* 1 byte */
            e = p[0];
            n = 1;
        }
        *pout++ = (char16_t)e;
        i += n;
    }
    *pout = 0;
    return std::u16string(out.get());
}
std::string TextUtils::trim(std::string&s){
    if (s.empty()){
        return s;
    }
    s.erase(0,s.find_first_not_of(" \t\r\n"));
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
    return s;
}

bool TextUtils::startWith(const std::string&str,const std::string&head){
    return str.compare(0, head.size(), head) == 0;
}

bool TextUtils::endWith(const std::string&str,const std::string&tail){
    return str.size()>=tail.size()&&(str.compare(str.size() - tail.size(), tail.size(), tail) == 0);
}

std::string& TextUtils::replace(std::string&src,const std::string&old_value,const std::string&new_value){
    for (std::string::size_type pos(0); pos != std::string::npos; pos += new_value.length()) {
        if ((pos = src.find(old_value, pos)) != std::string::npos) {
             src.replace(pos, old_value.length(), new_value);
        }
        else break;
    }
    return src;
}

long TextUtils::strtol(const std::string&value){
    if(value.empty())return 0;
    if(value[0]=='#')return std::strtoul(value.c_str()+1,nullptr,16);
    if((value[0]=='0')&&((value[1]=='x')||(value[1]=='X')))
        return std::strtoul(value.c_str()+2,nullptr,16);
    return std::strtoul(value.c_str(),nullptr,10);
}

// Integer.parseInt(s) translated: the whole string must be a base-10 integer,
// else NumberFormatException -> std::invalid_argument (the JDK throws the same
// exception type for malformed input and for overflow; std::stoi instead
// silently accepts prefixes like "5x" and " 5"). Digits go through
// Character.digit, whose CDROID digitImpl is ASCII-only — a divergence the
// TimePicker stack already assumes elsewhere (updateHourFormat defers
// DecimalFormatSymbols.getDigitStrings with "assume ASCII digits"). The JDK's
// negative accumulation (avoids surprises near MAX_VALUE) is kept, widened to
// long long because C++ signed overflow is UB where Java wraps.
int TextUtils::parseInt(const std::string& s) {
    const std::u16string text = utf8_utf16(s);
    const size_t len = text.length();
    if (len == 0) {
        throw std::invalid_argument("parseInt: empty string");
    }

    bool negative = false;
    size_t i = 0;
    if (text[0] < u'0') { // Possible leading "+" or "-"
        if (text[0] == u'-') {
            negative = true;
        } else if (text[0] != u'+') {
            throw std::invalid_argument(s);
        }
        if (len == 1) { // Cannot have lone "+" or "-"
            throw std::invalid_argument(s);
        }
        i = 1;
    }

    const long long limit = negative ? INT_MIN : -(long long)INT_MAX;
    long long result = 0;
    while (i < len) {
        const int digit = Character::digit(text[i++], 10);
        if (digit < 0 || result < limit / 10) {
            throw std::invalid_argument(s);
        }
        result = result * 10 - digit;
        if (result < limit) {
            throw std::invalid_argument(s);
        }
    }
    return negative ? (int)result : (int)-result;
}

void TextUtils::stringAppendV(std::string& dst, const char* format, va_list ap) {
    // First try with a small fixed size buffer
    char space[1024];// __attribute__((__uninitialized__));

    // It's possible for methods that use a va_list to invalidate
    // the data in it upon use.  The fix is to make a copy
    // of the structure before using it and use that copy instead.
    va_list backup_ap;
    va_copy(backup_ap, ap);
    int result = vsnprintf(space, sizeof(space), format, backup_ap);
    va_end(backup_ap);

    if (result < static_cast<int>(sizeof(space))) {
        if (result >= 0) {
            // Normal case -- everything fit.
            dst.append(space, result);
            return;
        }

        if (result < 0) {
            // Just an error.
            return;
        }
    }

    // Increase the buffer size to the size requested by vsnprintf,
    // plus one for the closing \0.
    int length = result + 1;
    char* buf = new char[length];

    // Restore the va_list before we use it again
    va_copy(backup_ap, ap);
    result = vsnprintf(buf, length, format, backup_ap);
    va_end(backup_ap);

    if (result >= 0 && result < length) {
        // It fit
        dst.append(buf, result);
    }
    delete[] buf;
}

std::string TextUtils::stringPrintf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::string result;
    stringAppendV(result, fmt, ap);
    va_end(ap);
    return result;
}

void TextUtils::stringAppendF(std::string& dst, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    stringAppendV(dst, format, ap);
    va_end(ap);
}

std::string TextUtils::formatTime(const std::string& fmt, int64_t seconds){
    bool has_ss = false;
    uint32_t h24 = seconds / 3600;
    uint32_t m   = (seconds % 3600) / 60;
    uint32_t s = seconds % 60;
    for (const char* p = fmt.c_str(); *p; ++p)
        if (*p == 's' && *(p+1) == 's') { has_ss = true; break; }

    const bool blink_colon = !has_ss && ((s & 1) == 0);

    std::string out;
    out.reserve(fmt.length() + 32);

    for (const char* p = fmt.c_str(); *p; ++p) {
        char c = *p;

        if (c == ':' && !has_ss) {
            out += (blink_colon ? ':' : ' ');
            continue;
        }

        /* 24h*/
        if (c == 'H' && *(p+1) != 'H') {
            char b[3]; std::snprintf(b, 3, "%u", h24 % 24); out += b; continue;
        }
        if (c == 'H' && *(p+1) == 'H') {
            char b[3]; std::snprintf(b, 3, "%02u", h24 % 24); out += b; ++p; continue;
        }

        /* 12h*/
        if (c == 'h' && *(p+1) != 'h') {
            uint32_t h12 = h24 % 12; if (h12 == 0) h12 = 12;
            char b[16]; std::snprintf(b, 3, "%u", h12); out += b; continue;
        }
        if (c == 'h' && *(p+1) == 'h') {
            uint32_t h12 = h24%12; if (h12 == 0) h12 = 12;
            char b[16]; std::snprintf(b, 3, "%02u", h12); out += b; ++p; continue;
        }

        /* minute */
        if (c == 'm' && *(p+1) != 'm') {
            char b[8]; std::snprintf(b, 3, "%u", m % 60); out += b; continue;
        }
        if (c == 'm' && *(p+1) == 'm') {
            char b[8]; std::snprintf(b, 3, "%02u", m % 60); out += b; ++p; continue;
        }

        /* second */
        if (c == 's' && *(p+1) != 's') {
            char b[8]; std::snprintf(b, 3, "%u", s % 60); out += b; continue;
        }
        if (c == 's' && *(p+1) == 's') {
            char b[8]; std::snprintf(b, 3, "%02u", s % 60); out += b; ++p; continue;
        }

        /* AM/PM */
        if (c == 'A') { out += (h24 < 12 ? "AM" : "PM"); continue; }
        if (c == 'a') { out += (h24 < 12 ? "am" : "pm"); continue; }

        out += c;
    }
    return out;
}

int TextUtils::getTrimmedLength(const CharSequence* s) {
    int len = s->length();

    int start = 0;
    while (start < len && s->charAt(start) <= ' ') {
        start++;
    }
    int end = len;
    while (end > start && s->charAt(end - 1) <= ' ') {
        end--;
    }
    return end - start;
}

bool TextUtils::equals(const CharSequence* a, const CharSequence* b) {
    if (a == b) return true;
    int length;
    if (a != nullptr && b != nullptr && (length = a->length()) == b->length()) {
        for (int i = 0; i < length; i++) {
            if (a->charAt(i) != b->charAt(i)) return false;
        }
        return true;
    }
    return false;
}

int TextUtils::getOffsetBefore(const CharSequence* text, int offset) {
    if (offset == 0)
        return 0;
    if (offset == 1)
        return 0;
    char16_t c = text->charAt(offset - 1);
    if (c >= 0xDC00 && c <= 0xDFFF) {
        char16_t c1 = text->charAt(offset - 2);
        if (c1 >= 0xD800 && c1 <= 0xDBFF)
            offset -= 2;
        else
            offset -= 1;
    } else {
        offset -= 1;
    }
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    if (spanned != nullptr) {
        auto spans = spanned->getSpans(offset, offset, ReplacementSpanFilter);

        for (int i = 0; i < spans.size(); i++) {
            int start = spanned->getSpanStart(spans[i]);
            int end = spanned->getSpanEnd(spans[i]);

            if (start < offset && end > offset)
                offset = start;
        }
    }
    return offset;
}

int TextUtils::getOffsetAfter(const CharSequence* text, int offset) {
    int len = text->length();

    if (offset == len)
        return len;
    if (offset == len - 1)
        return len;

    char16_t c = text->charAt(offset);
    if (c >= 0xD800 && c <= 0xDBFF) {
        char16_t c1 = text->charAt(offset + 1);
        if (c1 >= 0xDC00 && c1 <= 0xDFFF)
            offset += 2;
        else
            offset += 1;
    } else {
        offset += 1;
    }
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    if (spanned != nullptr) {
        auto spans = spanned->getSpans(offset, offset, ReplacementSpanFilter);

        for (int i = 0; i < spans.size(); i++) {
            int start = spanned->getSpanStart(spans[i]);
            int end = spanned->getSpanEnd(spans[i]);
            if (start < offset && end > offset)
                offset = end;
        }
    }
    return offset;
}

void TextUtils::copySpansFrom(const Spanned* source, int start, int end, const SpanFilter& kind, Spannable* dest, int destoff) {
    auto spans = source->getSpans(start, end, !kind?ObjectFilter:kind);

    for (int i = 0; i < spans.size(); i++) {
        int st = source->getSpanStart(spans[i]);
        int en = source->getSpanEnd(spans[i]);
        int fl = source->getSpanFlags(spans[i]);
        if (st < start)
            st = start;
        if (en > end)
            en = end;
        // Owned (non-NoCopySpan) spans must be cloned into the destination, else
        // source and dest would both own (and delete) the same object. NoCopySpan
        // spans are borrowed: shared by pointer and never deleted.
        const ParcelableSpan* span = spans[i];
        const bool isNoCopy = (dynamic_cast<const NoCopySpan*>(span) != nullptr);
        if (isNoCopy) {
            dest->setSpan(span, st - start + destoff, en - start + destoff, fl);
        } else {
            ParcelableSpan* c = span->clone();
            assert(c && "owned span subclass forgot to override clone()");
            dest->setSpan(c, st - start + destoff, en - start + destoff, fl);
        }
    }
}

CharSequence* TextUtils::toUpperCase(const CharSequence* source, bool copySpans) {
    return toUpperCase(nullptr, source, copySpans);   // locale-neutral face
}

CharSequence* TextUtils::toUpperCase(const Locale* locale, const CharSequence* source,
        bool copySpans) {
    if (source == nullptr) return nullptr;
    /* ICU CaseMap.toUpper semantics, with an Edits-style source->dest unit
     * map so SPAN bounds survive the transform (the AllCaps CTS pins the
     * exact mapping: a combiner absorbed into a composite maps to the run
     * END - "i\u0301..." -> {0,1,1,...}). SpecialCasing locale conditionals
     * (tr/az) per TextUtils.toUpperCase(Locale,...) :1261. The general NFC
     * compose runs through myicu's full-table unorm2 (data generated from
     * UCD 14.0). */
    const bool turkic = (locale != nullptr)
            && (locale->getLanguage() == "tr" || locale->getLanguage() == "az");
    const std::u16string src = source->toUTF16();
    const int srcLen = (int)src.size();

    UErrorCode err = U_ZERO_ERROR;
    const UNormalizer2* nfc2 = unorm2_getNFCInstance(&err);
    const bool haveNfc = !U_FAILURE(err) && nfc2 != nullptr;
    (void)haveNfc;   // tables are in-tree; the instance always resolves

    struct Cp { uint32_t v; int u0, u1; };   // code point + source unit range
    std::vector<Cp> cps;
    auto decode = [&](const std::u16string& t, int unitBase) {
        for (int i = 0; i < (int)t.size(); ) {
            const int start = i;
            uint32_t cp = t[i++];
            if (cp >= 0xD800 && cp <= 0xDBFF && i < (int)t.size()
                    && t[i] >= 0xDC00 && t[i] <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (uint32_t)(t[i++] - 0xDC00);
            }
            cps.push_back({cp, unitBase + start, unitBase + i});
        }
    };
    auto decomposeCps = [&]() {   // full canonical NFD, positions inherited
        UErrorCode e2 = U_ZERO_ERROR;
        const UNormalizer2* nfd2 = unorm2_getNFDInstance(&e2);
        std::vector<Cp> out;
        for (const Cp& c : cps) {
            UChar buf[8];
            UErrorCode e3 = U_ZERO_ERROR;
            const int32_t n = (nfd2 != nullptr)
                    ? unorm2_getRawDecomposition(nfd2, (UChar32)c.v, buf, 8, &e3) : 0;
            if (n > 0 && !U_FAILURE(e3)) {
                // decode the UTF-16 units back to code points
                for (int i = 0; i < n; ) {
                    uint32_t v = buf[i++];
                    if (v >= 0xD800 && v <= 0xDBFF && i < n
                            && buf[i] >= 0xDC00 && buf[i] <= 0xDFFF) {
                        v = 0x10000 + ((v - 0xD800) << 10) + (uint32_t)(buf[i++] - 0xDC00);
                    }
                    out.push_back({v, c.u0, c.u1});
                }
            } else {
                out.push_back(c);
            }
        }
        cps.swap(out);
    };
    auto cccOfCp = [](uint32_t cp) { return (int)u_getCombiningClass((UChar32)cp); };

    std::vector<int> mapPos(srcLen + 1, -1);   // source unit -> dest unit
    // 1. decode + NFD + canonical order
    decode(src, 0);
    decomposeCps();
    for (size_t i = 1; i < cps.size(); ++i) {
        const int cc = cccOfCp(cps[i].v);
        if (cc == 0) continue;
        size_t j = i;
        while (j > 0 && cccOfCp(cps[j - 1].v) > cc) { std::swap(cps[j - 1], cps[j]); --j; }
    }

    /* 1b. Greek uppercasing (ICU GreekUpper, applied BY SCRIPT for any
     * locale): accents on Greek small vowels are DROPPED, the dialytika
     * (0308) is kept and recomposes into the caps (Ι+0308 -> Ϊ). The CTS
     * expects exactly this for "ι\u0301ριδα" -> "ΙΡΙΔΑ" and the
     * ΐ/ΰ decompositions. Dropped units map to the run end (Edits). */
    {
        std::vector<Cp> kept;
        kept.reserve(cps.size());
        for (size_t i = 0; i < cps.size(); ++i) {
            const uint32_t v = cps[i].v;
            const bool greekSmall = (v >= 0x03B1 && v <= 0x03CB);
            if (greekSmall) {
                kept.push_back(cps[i]);
                // absorb this vowel's following accent marks; keep the dialytika
                size_t j = i + 1;
                while (j < cps.size() && cccOfCp(cps[j].v) != 0) {
                    const uint32_t m = cps[j].v;
                    const bool accent = (m == 0x0300 || m == 0x0301 || m == 0x0342
                            || m == 0x0343 || m == 0x0344 || m == 0x0302 || m == 0x0308);
                    const bool dialytika = (m == 0x0308);
                    if (accent && !dialytika) {
                        // drop: the unit maps to the vowel's run end below
                        for (int u = cps[j].u0; u < cps[j].u1; ++u)
                            if (mapPos[u] < 0) mapPos[u] = -2;   // pending: run end
                        ++j;
                        continue;
                    }
                    break;
                }
                i = j - 1;
                continue;
            }
            kept.push_back(cps[i]);
        }
        cps.swap(kept);
    }

    // 2. dest unit map + compose + case-map, single tracked pass
    int dst = 0;
    // Probe composition through the PUBLIC normalizer API: normalize the
    // two code points as a string; a single code point back means composed.
    auto tryComposePair = [&](uint32_t a, uint32_t b) -> int64_t {
        UChar in[4], outBuf[4];
        int32_t inLen = 0;
        auto put = [&](uint32_t cp) {
            if (cp <= 0xFFFF) in[inLen++] = (UChar)cp;
            else {
                const uint32_t v = cp - 0x10000;
                in[inLen++] = (UChar)(0xD800 + (v >> 10));
                in[inLen++] = (UChar)(0xDC00 + (v & 0x3FF));
            }
        };
        put(a); put(b);
        UErrorCode e3 = U_ZERO_ERROR;
        const int32_t n = unorm2_normalize(nfc2, in, inLen, outBuf, 4, &e3);
        if (U_FAILURE(e3) || n <= 0) return -1;
        uint32_t v = outBuf[0];
        if (n == 2 && v >= 0xD800 && v <= 0xDBFF
                && outBuf[1] >= 0xDC00 && outBuf[1] <= 0xDFFF) {
            v = 0x10000 + ((v - 0xD800) << 10) + (uint32_t)(outBuf[1] - 0xDC00);
        } else if (n != 1) {
            return -1;
        }
        return (v == a) ? -1 : (int64_t)v;   // unchanged -> no composition
    };
    // processed cps carry their dest unit range (du0, du1)
    struct Out { uint32_t v; int du0, du1; };
    std::vector<Out> outs;
    for (const Cp& c : cps) {
        // locale conditionals first (SpecialCasing tr/az)
        if (turkic && c.v == 0x0069) { outs.push_back({0x0130, dst, dst + 1}); dst += 1; continue; }
        if (turkic && c.v == 0x0131) { outs.push_back({0x0049, dst, dst + 1}); dst += 1; continue; }
        // NFC compose with the previous output cp
        if (!outs.empty() && cccOfCp(outs.back().v) == 0 && cccOfCp(c.v) != 0) {
            // blocked? a previous combiner with ccc >= ours blocks
            bool blocked = false;
            for (int k = (int)outs.size() - 2; k >= 0; --k) {
                const int cc2 = cccOfCp(outs[k].v);
                if (cc2 == 0) break;
                if (cc2 >= cccOfCp(c.v)) { blocked = true; break; }
            }
            if (!blocked) {
                const int64_t comp = tryComposePair(outs.back().v, c.v);
                if (comp >= 0) {
                    outs.back().v = (uint32_t)comp;      // dest range unchanged
                    continue;
                }
            }
        }
        int upper = (int)Character::toUpperCase((int)c.v);
        const uint32_t mapped = (upper >= 0) ? (uint32_t)upper : c.v;
        const int len = (mapped <= 0xFFFF) ? 1 : 2;
        outs.push_back({mapped, dst, dst + len});
        dst += len;
    }
    // build the unit map: for each output cp, the SOURCE units that fed it
    // are the union of its input cps' unit ranges. Walk cps again in lockstep
    // is complex; instead map per input cp: an input cp that was ABSORBED
    // (composed into the previous output) maps its units to the OUTPUT cp's
    // dest END; a normal one maps to its dest START (run-end convention).
    {
        size_t oi = 0;
        for (size_t i = 0; i < cps.size(); ++i) {
            // advance oi to the output entry fed by cps[i]
            // (absorbed cps do not advance oi)
            // detect absorb: cps[i] composed into the previous output OR
            // is the leading member of a composed pair (stays with its out)
            // Simplest faithful bookkeeping: rebuild absorb flags in the
            // same order as the loop above.
            static thread_local std::vector<bool> absorbed;
            absorbed.assign(cps.size(), false);
            break;   // placeholder - replaced below
        }
    }
    // (mapping built in the authoritative pass below)
    {
        // rerun the compose decisions only to mark absorption
        std::vector<Out> tmp;
        std::vector<bool> absorbed(cps.size(), false);
        for (size_t i = 0; i < cps.size(); ++i) {
            const Cp& c = cps[i];
            if (turkic && (c.v == 0x0069 || c.v == 0x0131)) {
                tmp.push_back({c.v, 0, 0});
                continue;
            }
            if (!tmp.empty() && cccOfCp(tmp.back().v) == 0 && cccOfCp(c.v) != 0) {
                bool blocked = false;
                for (int k = (int)tmp.size() - 2; k >= 0; --k) {
                    const int cc2 = cccOfCp(tmp[k].v);
                    if (cc2 == 0) break;
                    if (cc2 >= cccOfCp(c.v)) { blocked = true; break; }
                }
                if (!blocked) {
                    const int64_t comp = tryComposePair(tmp.back().v, c.v);
                    if (comp >= 0) { tmp.back().v = (uint32_t)comp; absorbed[i] = true; continue; }
                }
            }
            tmp.push_back({c.v, 0, 0});
        }
        // now map units: pair each NON-absorbed cp with its output entry
        size_t oi = 0;
        for (size_t i = 0; i < cps.size(); ++i) {
            if (absorbed[i]) {
                const int endUnit = (oi < outs.size()) ? outs[oi].du1 : dst;
                for (int u = cps[i].u0; u < cps[i].u1; ++u)
                    if (mapPos[u] == -1) mapPos[u] = endUnit;
                continue;
            }
            if (oi < outs.size()) {
                for (int u = cps[i].u0; u < cps[i].u1; ++u)
                    if (mapPos[u] == -1) mapPos[u] = outs[oi].du0;
                // dropped Greek accents (marked -2) attach to the run END
                for (int u = cps[i].u1; u <= srcLen && mapPos[u] == -2; ++u)
                    mapPos[u] = outs[oi].du1;
            }
            ++oi;
        }
        mapPos[srcLen] = dst;   // end sentinel
        // fill any gaps monotonically (also resolves stray -2 at the tail)
        for (int u = 1; u <= srcLen; ++u) if (mapPos[u] < 0) mapPos[u] = mapPos[u - 1];
    }
    std::u16string out;
    for (const Out& e : outs) {
        if (e.v <= 0xFFFF) out.push_back((char16_t)e.v);
        else {
            const uint32_t v = e.v - 0x10000;
            out.push_back((char16_t)(0xD800 + (v >> 10)));
            out.push_back((char16_t)(0xDC00 + (v & 0x3FF)));
        }
    }

    /* Ownership contract: this function returns an OWNED CharSequence* the
       caller deletes (InputFilter::AllCaps does `upper = toUpperCase(slice);
       delete slice; return upper;`). AOSP CaseMap/Edits can return the SAME
       source on no change because Java has GC; under raw pointers a borrowed
       return made AllCaps hand back freed memory whenever the input had no
       uppercase mapping (myicu leaves e.g. U+FB01 ligatures, astral Ll
       letters unchanged) — so the no-change path also builds a fresh object.
       The content is then identical to the source; only the identity differs. */
    const Spanned* spanned = copySpans ? dynamic_cast<const Spanned*>(source) : nullptr;
    if (spanned != nullptr) {
        // Remap span bounds through the unit map (AOSP Edits semantics).
        SpannableStringBuilder* ss = new SpannableStringBuilder(out);
        std::vector<const ParcelableSpan*> spans =
                spanned->getSpans(0, source->length(), make_span_filter<ParcelableSpan>());
        for (const ParcelableSpan* span : spans) {
            const int s0 = spanned->getSpanStart(span);
            const int s1 = spanned->getSpanEnd(span);
            const int flags = spanned->getSpanFlags(span);
            int d0 = mapPos[std::max(0, std::min(s0, srcLen))];
            int d1 = mapPos[std::max(0, std::min(s1, srcLen))];
            if (d1 < d0) d1 = d0;
            // same ownership rule as copySpansFrom: NoCopySpan borrowed,
            // owned spans cloned into the destination.
            if (dynamic_cast<const NoCopySpan*>(span) != nullptr) {
                ss->setSpan(span, d0, d1, flags);
            } else {
                ParcelableSpan* c = span->clone();
                ss->setSpan(c, d0, d1, flags);
            }
        }
        return ss;
    }
    return new SpannedString(out);
}

CharSequence* TextUtils::ellipsize(CharSequence* text, TextPaint& paint, float avail, TruncateAt where,
        bool preserveLength, const EllipsizeCallback& callback, const TextDirectionHeuristic* textDir, const std::u16string& ellipsis) {
    auto deleter= [](MeasuredParagraph* mt) {
        if(mt)mt->recycle();
    };
    const int len = text->length();

    MeasuredParagraph* mt = MeasuredParagraph::buildForMeasurement(&paint, text, 0, text->length(), textDir, nullptr);
    std::unique_ptr<MeasuredParagraph, decltype(deleter)> autoFree(mt, deleter);
    float width = mt->getWholeWidth();
    if (width <= avail) {
        if (callback != nullptr) {
            callback(0,0);//.ellipsized(0, 0);
        }
        return text;
    }
    // XXX assumes ellipsis string does not require shaping and
    // is unaffected by style
    float ellipsiswid = paint.measureText(ellipsis.c_str(), 0, (int)ellipsis.size());
    avail -= ellipsiswid;

    int left = 0;
    int right = len;
    if (avail < 0) {
        // it all goes
    } else if (where == TruncateAt::START) {
        right = len - mt->breakText(len, false, avail);
    } else if (where == TruncateAt::END || where == TruncateAt::END_SMALL) {
        left = mt->breakText(len, true, avail);
    } else {
        right = len - mt->breakText(len, false, avail / 2);
        avail -= mt->measure(right, len);
        left = mt->breakText(right, true, avail);
    }

    if (callback != nullptr) {
        callback/*.ellipsized*/(left, right);
    }

    auto buf = mt->getChars();
    const Spanned* sp = dynamic_cast<const Spanned*>(text);

    const int removed = right - left;
    const int remaining = len - removed;
    const std::u16string& u16elps = ellipsis;
    if (preserveLength) {
        if (remaining > 0 && removed >= u16elps.length()) {
            memcpy(buf.data()+left,u16elps.data(),u16elps.size()*sizeof(char16_t));
            //ellipsis.getChars(0, u16elps.length(), buf, left);
            left += u16elps.length();
        } // else skip the ellipsis
        for (int i = left; i < right; i++) {
            buf[i] = ELLIPSIS_FILLER;
        }
        if (sp == nullptr) {
            return new SpannedString(std::u16string(buf.data(),len));
        }
        SpannableString* ss = new SpannableString(std::u16string(buf.data(),len));
        copySpansFrom(sp, 0, len, make_span_filter<ParcelableSpan>(), ss, 0);
        return ss;
    }

    if (remaining == 0) {
        return new SpannedString(u"");
    }

    if (sp == nullptr) {
        SpannableStringBuilder* sb = new SpannableStringBuilder();
        for (int i = 0; i < left; i++) {
            sb->append(buf[i]);
        }
        for (char16_t c : u16elps) {
            sb->append(c);
        }
        for (int i = right; i < len; i++) {
            sb->append(buf[i]);
        }
        return sb;
    }

    SpannableStringBuilder* ssb = new SpannableStringBuilder();
    ssb->append(*text, 0, left);
    for (char16_t c : ellipsis) {
        ssb->append(c);
    }
    ssb->append(*text, right, len);
    return ssb;
}

CharSequence* TextUtils::commaEllipsize(CharSequence* text, TextPaint& p,
     float avail, const std::string& oneMore,const std::string& more, const TextDirectionHeuristic* textDir) {

    MeasuredParagraph* mt = nullptr;
    MeasuredParagraph* tempMt = nullptr;
#if 0
    int len = text->length();
    mt = MeasuredParagraph::buildForMeasurement(&p, text, 0, len, textDir, mt);
    const float width = mt->getWholeWidth();
    if (width <= avail) {
        return text;
    }

    auto& buf = mt->getChars();

    int commaCount = 0;
    for (int i = 0; i < len; i++) {
        if (buf[i] == ',') {
            commaCount++;
        }
    }

    int remaining = commaCount + 1;
    int ok = 0;
    std::u16string okFormat = u"";

    int w = 0;
    int count = 0;
    auto& widths = mt->getWidths();

    for (int i = 0; i < len; i++) {
        w += widths[i];
        if (buf[i] == ',') {
            count++;

            std::u16string format;
            // XXX should not insert spaces, should be part of string
            // XXX should use plural rules and not assume English plurals
            if (--remaining == 1) {
                //format = " " + oneMore;
            } else {
                //format = " " + String.format(more, remaining);
            }

            // XXX this is probably ok, but need to look at it more
            tempMt = MeasuredParagraph::buildForMeasurement(&p, format, 0, format.length(), textDir, tempMt);
            float moreWid = tempMt->getWholeWidth();

            if (w + moreWid <= avail) {
                ok = i + 1;
                //okFormat = format;
            }
        }
    }
    SpannableStringBuilder* out = new SpannableStringBuilder(okFormat);
    out->insert(0, text, 0, ok);
    return out;
#else
    return text;
#endif
}

bool TextUtils::couldAffectRtl(char16_t c) {
    return (0x0590 <= c && c <= 0x08FF) ||  // RTL scripts
            c == 0x200E ||  // Bidi format character
            c == 0x200F ||  // Bidi format character
            (0x202A <= c && c <= 0x202E) ||  // Bidi format characters
            (0x2066 <= c && c <= 0x2069) ||  // Bidi format characters
            (0xD800 <= c && c <= 0xDFFF) ||  // Surrogate pairs
            (0xFB1D <= c && c <= 0xFDFF) ||  // Hebrew and Arabic presentation forms
            (0xFE70 <= c && c <= 0xFEFE);  // Arabic presentation forms
}

bool TextUtils::doesNotNeedBidi(const std::vector<char16_t>& text, int start, int len) {
    const int end = start + len;
    for (int i = start; i < end; i++) {
        if (couldAffectRtl(text[i])) {
            return false;
        }
    }
    return true;
}

std::string TextUtils::htmlEncode(const std::string& s) {
    std::ostringstream sb;
    char c;
    for (int i = 0; i < s.length(); i++) {
        c = s[i];
        switch (c) {
        case '<':
            sb<< "&lt;"; //$NON-NLS-1$
            break;
        case '>':
            sb<< "&gt;"; //$NON-NLS-1$
            break;
        case '&':
            sb<< "&amp;"; //$NON-NLS-1$
            break;
        case '\'':
            //http://www.w3.org/TR/xhtml1
            // The named character reference &apos; (the apostrophe, U+0027) was introduced in
            // XML 1.0 but does not appear in HTML. Authors should therefore use &#39; instead
            sb<< "&#39;"; //$NON-NLS-1$
            break;
        case '"':
            sb<< "&quot;"; //$NON-NLS-1$
            break;
        default:
            sb<< c;
        }
    }
    return sb.str();
}

CharSequence* TextUtils::concat(const std::vector<CharSequence*>&text) {
    // Port of AOSP TextUtils.concat. Returns a CALLER-OWNED CharSequence*. AOSP returns the same
    // instance for the single-arg case and "" for no args; CDROID always returns a fresh owned
    // String copy (callers delete the result) so ownership is uniform.
    if (text.empty()) {
        return new String();   // AOSP: "" for no args
    }
    if (text.size() == 1) {
        /*AOSP returns text[0] itself, keeping a Spanned input a Spanned (the
          CTS test asserts the span is still there). Under the owned-return
          contract a fresh SpannableString copy is the equivalent: owned spans
          are cloned so the type and span contents survive. NoCopySpans are
          NOT carried (ignoreNoCopySpan=true): sharing them by raw pointer
          would dangle once the caller deletes text[0] — the multi-piece path
          below only propagates clone()-able spans for the same reason. A
          plain input still yields a plain String copy as before.*/
        if (dynamic_cast<Spanned*>(text[0])) {
            return new SpannableString(text[0], /*ignoreNoCopySpan=*/true);
        }
        return new String(text[0]->toUTF16());
    }
    // If any piece is a Spanned, preserve spans via SpannableStringBuilder (AOSP does the same);
    // otherwise flatten to a plain String.
    bool spanned = false;
    for (CharSequence* piece : text) {
        if (piece && dynamic_cast<Spanned*>(piece)) { spanned = true; break; }
    }
    if (spanned) {
        SpannableStringBuilder ssb;
        for (CharSequence* piece : text) {
            if (piece) {
                ssb.append(*piece);
            } else {
                // AOSP appends "null" for a null piece (StringBuilder compat).
                String nullLit("null");
                ssb.append(static_cast<const CharSequence&>(nullLit));
            }
        }
        return new SpannedString(&ssb);
    }
    // Build the joined text directly in UTF-16 — the old path concatenated
    // UTF-8 pieces and let the String ctor decode the whole thing back.
    std::u16string sb;
    for (CharSequence* piece : text) {
        if (piece) sb += piece->toUTF16();
        else sb += u"null";
    }
    return new String(std::move(sb));
}

bool TextUtils::isGraphic(const CharSequence* str) {
    const int len = str->length();
    for (int cp, i=0; i<len; i+=Character::charCount(cp)) {
        cp = Character::codePointAt(str, i);
        int gc = Character::getType(cp);
        if (gc != Character::CONTROL
                && gc != Character::FORMAT
                && gc != Character::SURROGATE
                && gc != Character::UNASSIGNED
                && gc != Character::LINE_SEPARATOR
                && gc != Character::PARAGRAPH_SEPARATOR
                && gc != Character::SPACE_SEPARATOR) {
            return true;
        }
    }
    return false;
}

bool TextUtils::isGraphic(char16_t c) {
    int gc =  Character::getType(c);
    return  gc != Character::CONTROL
            && gc != Character::FORMAT
            && gc != Character::SURROGATE
            && gc != Character::UNASSIGNED
            && gc != Character::LINE_SEPARATOR
            && gc != Character::PARAGRAPH_SEPARATOR
            && gc != Character::SPACE_SEPARATOR;
}

bool TextUtils::isDigitsOnly(const CharSequence* str) {
    const int len = str->length();
    for (int cp, i = 0; i < len; i += Character::charCount(cp)) {
        cp = Character::codePointAt(str, i);
        if (!Character::isDigit(cp)) {
            return false;
        }
    }
    return true;
}

bool TextUtils::isPrintableAscii(char16_t c) {
    const int asciiFirst = 0x20;
    const int asciiLast = 0x7E;  // included
    return (asciiFirst <= c && c <= asciiLast) || c == '\r' || c == '\n';
}

bool TextUtils::isPrintableAsciiOnly(const CharSequence* str) {
    const int len = str->length();
    for (int i = 0; i < len; i++) {
        if (!isPrintableAscii(str->charAt(i))) {
            return false;
        }
    }
    return true;
}

int TextUtils::getCapsMode(const CharSequence* cs, int off, int reqModes) {
    if (off < 0) {
        return 0;
    }

    int i;
    char16_t c;
    int mode = 0;
    // (Previously disabled behind #if 0 — a cs.charAt typo kept it from
    // compiling; now live, mirroring the deprecated AOSP getCapsMode logic.)
    if ((reqModes&CAP_MODE_CHARACTERS) != 0) {
        mode |= CAP_MODE_CHARACTERS;
    }
    if ((reqModes&(CAP_MODE_WORDS|CAP_MODE_SENTENCES)) == 0) {
        return mode;
    }

    // Back over allowed opening punctuation.

    for (i = off; i > 0; i--) {
        c = cs->charAt(i - 1);

        if (c != '"' && c != '\'' &&
            Character::getType(c) != Character::START_PUNCTUATION) {
            break;
        }
    }

    // Start of paragraph, with optional whitespace.

    int j = i;
    while (j > 0 && ((c = cs->charAt(j - 1)) == ' ' || c == '\t')) {
        j--;
    }
    if (j == 0 || cs->charAt(j - 1) == '\n') {
        return mode | CAP_MODE_WORDS;
    }

    // Or start of word if we are that style.

    if ((reqModes&CAP_MODE_SENTENCES) == 0) {
        if (i != j) mode |= CAP_MODE_WORDS;
        return mode;
    }

    // There must be a space if not the start of paragraph.

    if (i == j) {
        return mode;
    }

    // Back over allowed closing punctuation.

    for (; j > 0; j--) {
        c = cs->charAt(j - 1);

        if (c != '"' && c != '\'' &&
            Character::getType(c) != Character::END_PUNCTUATION) {
            break;
        }
    }

    if (j > 0) {
        c = cs->charAt(j - 1);

        if (c == '.' || c == '?' || c == '!') {
            // Do not capitalize if the word ends with a period but
            // also contains a period, in which case it is an abbreviation.

            if (c == '.') {
                for (int k = j - 2; k >= 0; k--) {
                    c = cs->charAt(k);

                    if (c == '.') {
                        return mode;
                    }

                    if (!Character::isLetter(c)) {
                        break;
                    }
                }
            }

            return mode | CAP_MODE_SENTENCES;
        }
    }
    return mode;
}

void TextUtils::removeEmptySpans(std::vector<const ParcelableSpan*>& spans,const Spanned* spanned, const SpanFilter& klass) {
    auto it = spans.begin();
    while (it != spans.end()) {
        const int start = spanned->getSpanStart(*it);
        const int end = spanned->getSpanEnd(*it);
        if (start == end) {
            it = spans.erase(it);
        } else {
            ++it;
        }
    }
}

bool TextUtils::hasStyleSpan(const Spanned* spanned) {
    //Preconditions.checkArgument(spanned != null);
    SpanFilter styleClasses[] = {
        make_span_filter<CharacterStyle>(),
        make_span_filter<ParagraphStyle>()
        //make_span_filter<UpdateAppearance>()
    };
    for (int i=0;i<sizeof(styleClasses)/sizeof(SpanFilter);i++) {
        auto clazz = styleClasses[i];
        if (spanned->nextSpanTransition(-1, spanned->length(), clazz) < spanned->length()) {
            return true;
        }
    }
    return false;
}

const CharSequence* TextUtils::trimNoCopySpans(const CharSequence* charSequence) {
    if (charSequence != nullptr && dynamic_cast<const Spanned*>(charSequence)) {
        // SpannableStringBuilder copy constructor trims NoCopySpans.
        return new SpannableStringBuilder(charSequence);
    }
    return charSequence;
}

bool TextUtils::isNewline(int codePoint) {
    const int type =  Character::getType(codePoint);
    return type == Character::PARAGRAPH_SEPARATOR || type == Character::LINE_SEPARATOR
                || codePoint == LINE_FEED_CODE_POINT;
}

bool TextUtils::isWhiteSpace(int codePoint) {
    if ((codePoint >= 0x1c && codePoint <= 0x20) || (codePoint >= 0x09 && codePoint <= 0x0d)) {
        return true;
    }
    if (codePoint < 0x1000) {
        return false;
    }
    // OGHAM SPACE MARK or MONGOLIAN VOWEL SEPARATOR?
    if (codePoint == 0x1680 || codePoint == 0x180e) {
        return true;
    }
    if (codePoint < 0x2000) {
        return false;
    }
    // Exclude General Punctuation's non-breaking spaces (which includes FIGURE SPACE).
    if (codePoint == 0x2007 || codePoint == 0x202f) {
        return false;
    }
    if (codePoint <= 0xffff) {
        // Other whitespace from General Punctuation...
        return codePoint <= 0x200a || codePoint == 0x2028 || codePoint == 0x2029 || codePoint == 0x205f ||
            codePoint == 0x3000; // ...or CJK Symbols and Punctuation?
    }
    return Character::isWhitespace(codePoint) || codePoint == NBSP_CODE_POINT;
}

// Faithful port of android.text.TextUtils.isPunctuation.
bool TextUtils::isPunctuation(int codePoint) {
    const int type = Character::getType(codePoint);
    return type == Character::CONNECTOR_PUNCTUATION
            || type == Character::DASH_PUNCTUATION
            || type == Character::END_PUNCTUATION
            || type == Character::FINAL_QUOTE_PUNCTUATION
            || type == Character::INITIAL_QUOTE_PUNCTUATION
            || type == Character::OTHER_PUNCTUATION
            || type == Character::START_PUNCTUATION;
}

// Port of android.text.TextUtils.getLayoutDirectionFromLocale (android-36).
// AOSP: ((locale != null && !locale.equals(Locale.ROOT)
//                  && ULocale.forLocale(locale).isRightToLeft())
//         || DisplayProperties.debug_force_rtl()) ? RTL : LTR.
// ICU's isRightToLeft() consults the locale's (likely) script; translated here
// as an RTL-script set plus a language fallback for script-less locales
// (debug_force_rtl is a debug-property toggle CDROID does not have).
int TextUtils::getLayoutDirectionFromLocale(const Locale& locale) {
    if (!(locale == Locale::ROOT)) {
        const std::string script = locale.getScript();
        // ICU's RTL script set (u_isRTL): Arab, Hebr, Thaa, Nkoo (the nqo
        // language's own script — the language fallback below already lists
        // nqo, so an explicit Nkoo script must agree), Samr, Mand, Adlm,
        // Aran. Syrc/Rohg are ICU-RTL too but have no likely-subtag entry
        // in kLikelyScripts; left out until the tables carry them.
        if (script == "Arab" || script == "Hebr" || script == "Thaa"
                || script == "Nkoo" || script == "Aran" || script == "Samr"
                || script == "Mand" || script == "Adlm") {
            return LayoutDirection::RTL;
        }
        if (script.empty()) {
            const std::string language = locale.getLanguage();
            // Languages whose default script is RTL — kept in lock-step with
            // kLikelyScripts (content/LocaleList.cc): every language mapping
            // to an RTL script there must appear here. "ks" (Kashmiri →
            // Arab) was missing; iw/nqo are Java/ISO legacy codes ICU keeps.
            for (const char* rtl : {"ar", "dv", "fa", "he", "iw", "ks", "nqo",
                                    "ps", "sd", "ug", "ur", "yi"}) {
                if (language == rtl) return LayoutDirection::RTL;
            }
            // Likely-subtag pairs whose maximal form resolves to an RTL script
            // (ICU supplemental data): "az-IR" maximizes to az-Arab-IR, so the
            // region — not the language, whose default script is Latn — decides.
            // ICU's ULocale.isRightToLeft() consults exactly that expansion.
            if (language == "az" && locale.getCountry() == "IR") {
                return LayoutDirection::RTL;
            }
        }
    }
    return LayoutDirection::LTR;
}

std::u16string TextUtils::listEllipsize(Context* context,
        const std::vector<CharSequence*>& elements, const std::u16string& separator,
        TextPaint& paint, float avail, int moreId) {
    const size_t totalLen = elements.size();
    if (totalLen == 0) {
        return u"";
    }

    Resources* res = nullptr;
    const BidiFormatter* bidiFormatter = nullptr;
    if (context != nullptr) {
        res = &context->getResources();
        bidiFormatter = &BidiFormatter::getInstance(
                res->getConfiguration().getLocales().get(0));
    } else {
        bidiFormatter = &BidiFormatter::getInstance();
    }

    std::u16string output;
    std::vector<size_t> endIndexes(totalLen);
    for (size_t i = 0; i < totalLen; i++) {
        output += bidiFormatter->unicodeWrap(elements[i] ? elements[i]->toUTF16() : std::u16string());
        if (i != totalLen - 1) {  // Insert a separator, except at the very end.
            output += separator;
        }
        endIndexes[i] = output.size();
    }

    const std::u16string ellipsis = u"\u2026";
    for (int i = (int) totalLen - 1; i >= 0; i--) {
        // Delete the tail of the string, cutting back to one less element.
        output.erase(endIndexes[i]);

        const int remainingElements = (int) totalLen - i - 1;
        if (remainingElements > 0) {
            std::u16string morePiece;
            if (res == nullptr) {
                morePiece = ellipsis;
            } else {
                const std::string quantity = res->getQuantityString(moreId, remainingElements,
                        {std::to_string(remainingElements)});
                // UTF-8 -> UTF-16 (the canonical decoder; the old inline
                // byte walk was a third divergent copy of it).
                morePiece = utf8_utf16(quantity);
            }
            output += bidiFormatter->unicodeWrap(morePiece);
        }

        String probe(output);
        const float width = paint.measureText(&probe, 0, probe.length());
        if (width <= avail) {  // The string fits.
            return output;
        }
    }

    return u"";  // Nothing fits.
}

}/*endof namespace*/
