#include <text/linkify.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>
#include <text/style/clickablespan.h>
#include <text/method/linkmovementmethod.h>
#include <text/method/movementmethod.h>
#include <widget/textview.h>
#include <algorithm>
#include <cctype>

namespace cdroid {

namespace {
constexpr int PHONE_NUMBER_MINIMUM_DIGITS = 5;

// AOSP Patterns.AUTOLINK_WEB_URL — simplified to plain ECMAScript (std::regex
// can't compile AOSP's lookbehind/inline-flag/class-intersection form). Matches
// either a scheme-prefixed URL or a bare "host.tld[/path]" domain.
const std::regex& webUrlRe() {
    static const std::regex re(
        /* AOSP Patterns.WEB_URL_WITH_PROTOCOL tail (:438 = PATH_AND_QUERY,
         * :369-371): anything after the host must START with '/' or '?' -
         * a bare trailing '.' after the TLD is NOT part of the URL (the
         * old '[^\s]*' tail swallowed it; CTS AccessAutoLinkMask). */
        /* host = dot-separated labels (RELAXED_DOMAIN_NAME approximation,
         * dots INSIDE the host, none trailing); tail must open with / or ?
         * (AOSP PATH_AND_QUERY :369) - a bare trailing '.' stays out. */
        R"((?:https?|ftp)://(?:[^\s/$.?#]+\.)+[^\s/$.?#]+(?:[/\?][^\s]*)?)"
        R"(|)"
        R"([a-zA-Z0-9](?:[a-zA-Z0-9\-]*[a-zA-Z0-9])?(?:\.[a-zA-Z0-9](?:[a-zA-Z0-9\-]*[a-zA-Z0-9])?)*\.[a-zA-Z]{2,}(?:/[^\s]*)?)",
        std::regex::icase);
    return re;
}
// AOSP Patterns.AUTOLINK_EMAIL_ADDRESS — simplified.
const std::regex& emailRe() {
    static const std::regex re(
        R"([a-zA-Z0-9.+\-]+@[a-zA-Z0-9](?:[a-zA-Z0-9\-]*[a-zA-Z0-9])?(?:\.[a-zA-Z0-9](?:[a-zA-Z0-9\-]*[a-zA-Z0-9])?)*\.[a-zA-Z]{2,})",
        std::regex::icase);
    return re;
}
// AOSP Patterns.PHONE — verbatim, already ECMAScript-compatible.
const std::regex& phoneRe() {
    static const std::regex re(R"((\+[0-9]+[\- \.]*)?(\([0-9]+\)[\- \.]*)?([0-9][0-9\- \.]+[0-9]))");
    return re;
}

// AOSP Linkify.sUrlMatchFilter: reject when the char just before the match is
// '@' (so the domain in foo@bar.com isn't separately web-linked).
bool sUrlMatchFilter(const std::string& s, int start, int /*end*/) {
    return !(start > 0 && s[start - 1] == '@');
}
// AOSP Linkify.sPhoneNumberMatchFilter: accept only if the match contains at
// least PHONE_NUMBER_MINIMUM_DIGITS digits.
bool sPhoneNumberMatchFilter(const std::string& s, int start, int end) {
    int digits = 0;
    for (int i = start; i < end; ++i)
        if (std::isdigit((unsigned char)s[i])) ++digits;
    return digits >= PHONE_NUMBER_MINIMUM_DIGITS;
}

// AOSP String.toLowerCase(Locale.ROOT) for the scheme entries (URL schemes are
// ASCII; std::locale facet dance would buy nothing here).
std::string asciiLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

// Map UTF-8 byte offsets to UTF-16 code-unit offsets. std::regex only runs on
// the byte domain, but span offsets are UTF-16 code-unit indices (Spanned
// contract): every match boundary must be lifted before it reaches applyLink,// or a 3-byte-per-char CJK prefix shifts each link by twice its code-unit
// distance (links landed on the wrong characters for any non-ASCII prefix).
// map[b] = number of UTF-16 code units in utf8[0, b); size = byteLen + 1.
// Assign AT byte boundaries (map[i] = units after consuming the codepoint
// ending at byte i) — a push_back loop would index by codepoint ordinal,
// which only coincides with byte offsets for pure-ASCII text.
static std::vector<int> byteToU16Offsets(const std::string& utf8) {
    std::vector<int> map(utf8.size() + 1, 0);   // map[0] = 0
    int units = 0;
    size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = (unsigned char)utf8[i];
        const size_t len = (c < 0x80) ? 1 : (c < 0xE0) ? 2 : (c < 0xF0) ? 3 : 4;
        units += (len >= 4) ? 2 : 1;   // astral plane = surrogate pair = 2 code units
        i += len;
        map[i] = units;                // codepoint boundary at byte i
    }
    return map;
}
} // namespace

std::string Linkify::digitsAndPlusOnly(const std::smatch& m) {
    // AOSP Patterns.digitsAndPlusOnly: keep only '+' and digits from the match.
    std::string out;
    const std::string g = m.str();
    for (char c : g)
        if (c == '+' || std::isdigit((unsigned char)c)) out.push_back(c);
    return out;
}

bool Linkify::containsUnsupportedCharacters(const std::string& s) {
    // CVE-116321860: reject U+202C/202D/202E (bidi override/embedding) before
    // linking. Compared as UTF-8 byte sequences since `s` is UTF-8.
    return s.find("\xe2\x80\xac") != std::string::npos  // U+202C POP DIRECTIONAL FORMATTING
        || s.find("\xe2\x80\xad") != std::string::npos  // U+202D LEFT-TO-RIGHT OVERRIDE
        || s.find("\xe2\x80\xae") != std::string::npos; // U+202E RIGHT-TO-LEFT OVERRIDE
}

std::string Linkify::makeUrl(const std::string& url, const std::vector<std::string>& prefixes,
        const std::smatch& m, TransformFilter filter) {
    std::string u = filter ? filter(m, url) : url;
    bool hasPrefix = false;
    auto ieq = [](const std::string& a, int off, const std::string& b) {
        if ((int)b.size() > (int)a.size() - off) return false;
        for (size_t i = 0; i < b.size(); ++i) {
            char ac = a[off + i], bc = b[i];
            if (std::tolower((unsigned char)ac) != std::tolower((unsigned char)bc)) return false;
        }
        return true;
    };
    for (const std::string& p : prefixes) {
        if (ieq(u, 0, p)) {
            hasPrefix = true;
            // Fix capitalization: if it matches case-insensitively but not exactly,
            // replace the prefix with the canonical one.
            if (u.compare(0, p.size(), p) != 0) u = p + u.substr(p.size());
            break;
        }
    }
    if (!hasPrefix && !prefixes.empty()) u = prefixes[0] + u;
    return u;
}

void Linkify::applyLink(const std::string& url, int start, int end, Spannable* text) {
    // AOSP applyLink: one new URLSpan per link (URLSpan is an owned span: the
    // Spannable owns/deletes it since it is not a NoCopySpan).
    text->setSpan(new URLSpan(url), start, end, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
}

void Linkify::gatherLinks(std::vector<LinkSpec>& links, Spannable* s,
        const std::regex& pattern, const std::vector<std::string>& schemes,
        MatchFilter matchFilter, TransformFilter transformFilter) {
    const std::string text = s->toUTF8();
    const std::vector<int> byteMap = byteToU16Offsets(text);
    auto begin = std::sregex_iterator(text.begin(), text.end(), pattern);
    const auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        const int start = (int)it->position();
        const int eend = start + (int)it->length();
        if (!matchFilter || matchFilter(text, start, eend)) {
            LinkSpec spec;
            spec.url = makeUrl(it->str(), schemes, *it, transformFilter);
            spec.start = byteMap[start];   // byte -> UTF-16 code-unit domain
            spec.end = byteMap[eend];
            links.push_back(spec);
        }
    }
}

void Linkify::gatherTelLinks(std::vector<LinkSpec>& links, Spannable* s) {
    // Degraded: AOSP uses libphonenumber (PhoneNumberUtil.findNumbers with
    // Leniency.POSSIBLE + region code). CDROID has no libphonenumber, so fall
    // back to the pre-libphonenumber behaviour: Patterns.PHONE + the
    // digit-count match filter + digitsAndPlusOnly transform. Region-agnostic.
    const std::string text = s->toUTF8();
    const std::vector<int> byteMap = byteToU16Offsets(text);
    auto begin = std::sregex_iterator(text.begin(), text.end(), phoneRe());
    const auto end = std::sregex_iterator();
    for (auto it = begin; it != end; ++it) {
        const int start = (int)it->position();
        const int eend = start + (int)it->length();
        if (!sPhoneNumberMatchFilter(text, start, eend)) continue;
        LinkSpec spec;
        spec.url = std::string("tel:") + digitsAndPlusOnly(*it);
        spec.start = byteMap[start];   // byte -> UTF-16 code-unit domain
        spec.end = byteMap[eend];
        links.push_back(spec);
    }
}

void Linkify::pruneOverlaps(std::vector<LinkSpec>& links) {
    // AOSP pruneOverlaps: sort by start ascending (longer span first on tie);
    // drop the inner/shorter of two overlapping spans.
    std::sort(links.begin(), links.end(), [](const LinkSpec& a, const LinkSpec& b) {
        if (a.start != b.start) return a.start < b.start;
        return a.end > b.end; // longer first when starts equal
    });
    size_t i = 0;
    while (i + 1 < links.size()) {
        LinkSpec& a = links[i];
        LinkSpec& b = links[i + 1];
        int remove = -1;
        if (a.start <= b.start && a.end > b.start) { // overlap (strict >, touching is ok)
            if (b.end <= a.end) remove = (int)(i + 1);              // b inside a
            else if (a.end - a.start > b.end - b.start) remove = (int)(i + 1);
            else if (a.end - a.start < b.end - b.start) remove = (int)i;
        }
        if (remove != -1) {
            links.erase(links.begin() + remove);
            continue; // re-evaluate the shifted pair without advancing
        }
        ++i;
    }
}

bool Linkify::addLinks(Spannable* text, int mask) {
    if (text == nullptr || mask == 0) return false;
    const std::string s = text->toUTF8();
    if (containsUnsupportedCharacters(s)) return false;

    // Wipe existing URLSpans so re-linking doesn't stack duplicates.
    auto urlFilter = SpanFilter([](const ParcelableSpan* p) {
        return dynamic_cast<const URLSpan*>(p) != nullptr;
    });
    auto old = text->getSpans(0, text->length(), urlFilter);
    for (int i = (int)old.size() - 1; i >= 0; --i) text->removeSpan(old[i]);

    std::vector<LinkSpec> links;
    if (mask & WEB_URLS) {
        gatherLinks(links, text, webUrlRe(),
                {"http://", "https://", "rtsp://", "ftp://"}, sUrlMatchFilter, nullptr);
    }
    if (mask & EMAIL_ADDRESSES) {
        gatherLinks(links, text, emailRe(), {"mailto:"}, nullptr, nullptr);
    }
    if (mask & PHONE_NUMBERS) {
        gatherTelLinks(links, text);
    }
    if (mask & MAP_ADDRESSES) {
        // DEFERRED: needs WebView.findAddress (deprecated upstream). No-op.
    }
    pruneOverlaps(links);
    if (links.empty()) return false;
    for (const LinkSpec& l : links) applyLink(l.url, l.start, l.end, text);
    return true;
}

bool Linkify::addLinks(TextView* text, int mask) {
    if (text == nullptr || mask == 0) return false;
    // AOSP addLinks(TextView,...): operate on a Spannable; wrap non-Spannable
    // text in a SpannableString first. TextView's buffer is Spannable in the
    // common (editable / autoLink) cases; the wrap branch is left as a TODO.
    Spannable* s = dynamic_cast<Spannable*>(&text->getText());
    if (s == nullptr) {
        // TODO: SpannableString.valueOf(text) for non-Spannable buffers.
        return false;
    }
    if (addLinks(s, mask)) {
        addLinkMovementMethod(text);
        return true;
    }
    return false;
}

bool Linkify::addLinks(Spannable* text, const std::regex& pattern, const std::string& scheme) {
    // android-36 Linkify.java:496: delegate to the full form with no schemes.
    return addLinks(text, pattern, scheme, std::vector<std::string>(), nullptr, nullptr);
}

bool Linkify::addLinks(Spannable* text, const std::regex& pattern, const std::string& scheme,
        MatchFilter matchFilter, TransformFilter transformFilter) {
    // android-36 Linkify.java:517.
    return addLinks(text, pattern, scheme, std::vector<std::string>(), matchFilter,
            transformFilter);
}

bool Linkify::addLinks(Spannable* spannable, const std::regex& pattern,
        const std::string& defaultScheme, const std::vector<std::string>& schemes,
        MatchFilter matchFilter, TransformFilter transformFilter) {
    // android-36 Linkify.java:567 (minus the urlSpanFactory param — no C++
    // consumer yet). schemesCopy[0] is the default scheme; every entry is
    // lowercased (Locale.ROOT). The regex pass runs on the UTF-8 byte domain
    // and each match boundary is lifted to UTF-16 code units through
    // byteMap before applyLink — same contract as the mask forms.
    if (spannable == nullptr) return false;
    const std::string s = spannable->toUTF8();
    if (containsUnsupportedCharacters(s)) return false;

    std::vector<std::string> schemesCopy;
    schemesCopy.reserve(schemes.size() + 1);
    schemesCopy.push_back(asciiLower(defaultScheme)); // AOSP: null scheme -> ""
    for (const std::string& scheme : schemes)
        schemesCopy.push_back(asciiLower(scheme));    // AOSP: null entry -> ""

    const std::vector<int> byteMap = byteToU16Offsets(s);
    bool hasMatches = false;
    for (auto it = std::sregex_iterator(s.begin(), s.end(), pattern),
              end = std::sregex_iterator(); it != end; ++it) {
        const int start = (int)it->position();
        const int eend = start + (int)it->length();
        if (matchFilter && !matchFilter(s, start, eend)) continue;
        const std::string url = makeUrl(it->str(), schemesCopy, *it, transformFilter);
        applyLink(url, byteMap[start], byteMap[eend], spannable);
        hasMatches = true;
    }
    return hasMatches;
}

void Linkify::addLinks(TextView* text, const std::regex& pattern, const std::string& scheme) {
    // android-36 Linkify.java:431.
    addLinks(text, pattern, scheme, std::vector<std::string>(), nullptr, nullptr);
}

void Linkify::addLinks(TextView* text, const std::regex& pattern, const std::string& scheme,
        MatchFilter matchFilter, TransformFilter transformFilter) {
    // android-36 Linkify.java:450.
    addLinks(text, pattern, scheme, std::vector<std::string>(), matchFilter, transformFilter);
}

void Linkify::addLinks(TextView* text, const std::regex& pattern, const std::string& defaultScheme,
        const std::vector<std::string>& schemes, MatchFilter matchFilter,
        TransformFilter transformFilter) {
    // android-36 Linkify.java:473-492: SpannableString.valueOf(mText), linkify
    // it, setText back when links were added. Ownership: a non-spanned buffer
    // is valueOf-wrapped into a fresh SpannableString handed to setText
    // (transfer); an already-Spannable buffer is linkified in place — AOSP
    // setText(same reference) is harmless, but the C++ transfer-ownership
    // setText would self-delete.
    if (text == nullptr) return;
    if (Spannable* s = dynamic_cast<Spannable*>(&text->getText())) {
        if (addLinks(s, pattern, defaultScheme, schemes, matchFilter, transformFilter))
            addLinkMovementMethod(text);
        return;
    }
    SpannableString* spannable = new SpannableString(&text->getText(), false);
    if (addLinks(spannable, pattern, defaultScheme, schemes, matchFilter, transformFilter)) {
        text->setText(spannable);   // ownership transfer
        addLinkMovementMethod(text);
    } else {
        delete spannable;
    }
}

void Linkify::addLinkMovementMethod(TextView* t) {
    MovementMethod* m = t->getMovementMethod();
    if ((m == nullptr) || dynamic_cast<LinkMovementMethod*>(m) == nullptr) {
        if (t->getLinksClickable()) t->setMovementMethod(LinkMovementMethod::getInstance());
    }
}

} // namespace cdroid
