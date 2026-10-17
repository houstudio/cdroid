#include "unicode/unorm2.h"
#include "unicode/uchar.h"
#include "unicode_range_data.h"

#include <vector>
#include <utility>
#include <cstddef>

struct UNormalizer2 {
    int mode;   // 0 = NFD (decompose), 1 = NFC (decompose+recompose)
};

U_CAPI const UNormalizer2* U_EXPORT2 unorm2_getNFDInstance(UErrorCode* status) {
    if (status != nullptr && *status > U_ZERO_ERROR) {
        return nullptr;
    }
    static UNormalizer2 nfd = {0};
    return &nfd;
}

U_CAPI const UNormalizer2* U_EXPORT2 unorm2_getNFCInstance(UErrorCode* status) {
    if (status != nullptr && *status > U_ZERO_ERROR) {
        return nullptr;
    }
    static UNormalizer2 nfc = {1};
    return &nfc;
}

// ---- helpers over the generated tables -------------------------------------

static uint8_t cccOf(uint32_t cp) {
    int lo = 0, hi = g_cccMappingsCount - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (g_cccMappings[mid].cp == cp) return g_cccMappings[mid].ccc;
        if (g_cccMappings[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

// (starter, combining) -> composite, or -1 when the pair does not compose.
static int64_t nfcComposePair(uint32_t starter, uint32_t combining) {
    int lo = 0, hi = g_nfcComposePairsCount - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const NfcComposePair& p = g_nfcComposePairs[mid];
        if (p.starter == starter && p.combining == combining) return p.composite;
        if (p.starter < starter || (p.starter == starter && p.combining < combining)) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return -1;
}

// Hangul composition (algorithmic; UAX #15): LBase 0x1100, VBase 0x1161,
// TBase 0x11A7, LCount 19, VCount 21, TCount 28.
static const int32_t H_LBASE = 0x1100, H_VBASE = 0x1161, H_TBASE = 0x11A7;
static const int32_t H_LCOUNT = 19, H_VCOUNT = 21, H_TCOUNT = 28;
static const int32_t H_SBASE = 0xAC00, H_NCOUNT = H_VCOUNT * H_TCOUNT;

static bool isHangulL(uint32_t cp) { return cp >= H_LBASE && cp < H_LBASE + H_LCOUNT; }
static bool isHangulV(uint32_t cp) { return cp >= H_VBASE && cp < H_VBASE + H_VCOUNT; }
static bool isHangulT(uint32_t cp) { return cp > H_TBASE && cp < H_TBASE + H_TCOUNT; }
static bool isHangulLV(uint32_t cp) {
    return cp >= H_SBASE && cp < H_SBASE + H_NCOUNT && (cp - H_SBASE) % H_TCOUNT == 0;
}

U_CAPI int32_t U_EXPORT2 unorm2_getRawDecomposition(const UNormalizer2* n2, UChar32 c, UChar* dest, int32_t destCapacity, UErrorCode* status) {
    (void)n2;
    if (status != nullptr && *status > U_ZERO_ERROR) {
        return 0;
    }
    if (dest == nullptr || destCapacity <= 0) {
        if (status != nullptr) *status = U_ILLEGAL_ARGUMENT_ERROR;
        return 0;
    }

    // Look up canonical decomposition in the shared NFD table.
    const NfdMapping* entry = findNfdMapping(c);
    if (entry != nullptr && entry->decompLen > 0) {
        int32_t outLen = entry->decompLen;
        if (outLen > destCapacity) {
            if (status != nullptr) *status = U_STRING_NOT_TERMINATED_WARNING;
            return outLen;
        }
        /* decomp[] now holds code POINTS (astral members allowed); encode
         * UTF-16 into dest. */
        int32_t out = 0;
        for (int i = 0; i < outLen; ++i) {
            const uint32_t cp = entry->decomp[i];
            if (cp <= 0xFFFF) {
                if (out >= destCapacity) { if (status) *status = U_BUFFER_OVERFLOW_ERROR; return out; }
                dest[out++] = (UChar)cp;
            } else {
                if (out + 2 > destCapacity) { if (status) *status = U_BUFFER_OVERFLOW_ERROR; return out; }
                const uint32_t v = cp - 0x10000;
                dest[out++] = (UChar)(0xD800 + (v >> 10));
                dest[out++] = (UChar)(0xDC00 + (v & 0x3FF));
            }
        }
        return out;
    }

    // No canonical decomposition: return 0 (per ICU spec).
    // Characters without decomposition (like control characters, basic ASCII)
    // should return 0, not the character itself.
    return 0;
}


// ---- unorm2_normalize (NFD + NFC) ------------------------------------------
// ICU C API shape: unorm2_normalize(n2, src, length, dest, capacity, status).
// UnicodeData.txt canonical mappings are fully recursively decomposed, so
// the NFD pass is a flat table lookup per code point. NFC then canonically
// orders and composes (UAX #15): a combiner joins the last starter only if
// no combiner of equal-or-greater class intervened, Hangul arithmetically.

U_CAPI int32_t U_EXPORT2 unorm2_normalize(const UNormalizer2* n2,
        const UChar* src, int32_t length, UChar* dest, int32_t destCapacity,
        UErrorCode* status) {
    if (status != nullptr && *status > U_ZERO_ERROR) return 0;
    if (src == nullptr || (dest == nullptr && destCapacity > 0)
            || (dest != nullptr && destCapacity <= 0)) {
        if (status) *status = U_ILLEGAL_ARGUMENT_ERROR;
        return 0;
    }
    if (length < 0) { for (length = 0; src[length] != 0; ++length) {} }

    // 1. decode + full canonical decompose
    std::vector<uint32_t> cps;
    for (int32_t i = 0; i < length; ) {
        uint32_t cp = src[i++];
        if (cp >= 0xD800 && cp <= 0xDBFF && i < length
                && src[i] >= 0xDC00 && src[i] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (uint32_t)(src[i++] - 0xDC00);
        }
        if ((cp >= H_SBASE && cp < H_SBASE + 11172)) {   // Hangul: algorithmic NFD
            const int32_t sIndex = (int32_t)cp - H_SBASE;
            const int32_t l = H_LBASE + sIndex / H_NCOUNT;
            const int32_t v = H_VBASE + (sIndex % H_NCOUNT) / H_TCOUNT;
            const int32_t t = H_TBASE + sIndex % H_TCOUNT;
            cps.push_back(l); cps.push_back(v);
            if (sIndex % H_TCOUNT != 0) cps.push_back(t);
            continue;
        }
        if (const NfdMapping* m = findNfdMapping((UChar32)cp)) {
            for (int k = 0; k < m->decompLen; ++k) cps.push_back(m->decomp[k]);
        } else {
            cps.push_back(cp);
        }
    }

    // 2. canonical ordering: stable insertion sort by combining class
    for (size_t i = 1; i < cps.size(); ++i) {
        const uint8_t ccc = cccOf(cps[i]);
        if (ccc == 0) continue;
        size_t j = i;
        while (j > 0 && cccOf(cps[j - 1]) > ccc) {
            std::swap(cps[j - 1], cps[j]);
            --j;
        }
    }

    // 3. compose (NFC only)
    std::vector<uint32_t> out;
    if (n2 != nullptr && n2->mode == 1) {
        for (uint32_t cp : cps) {
            const bool composed = [&]() {
                if (out.empty()) return false;
                const uint32_t last = out.back();
                if (cccOf(last) != 0) return false;   // last is not a starter
                if (isHangulL(last) && isHangulV(cp)) {
                    out.back() = H_SBASE + ((last - H_LBASE) * H_VCOUNT + (cp - H_VBASE)) * H_TCOUNT;
                    return true;
                }
                if (isHangulLV(last) && isHangulT(cp)) {
                    out.back() = last + (cp - H_TBASE);
                    return true;
                }
                // blocked? only when the previous combiner had ccc >= ours
                size_t k = out.size() - 1;
                uint8_t maxCcc = 0;
                while (k > 0) {
                    --k;
                    const uint8_t c = cccOf(out[k]);
                    if (c == 0) break;
                    if (c > maxCcc) maxCcc = c;
                }
                const uint8_t myCcc = cccOf(cp);
                if (myCcc != 0 && maxCcc >= myCcc) return false;   // blocked
                const int64_t composite = nfcComposePair(last, cp);
                if (composite < 0) return false;
                out.back() = (uint32_t)composite;
                return true;
            }();
            if (!composed) out.push_back(cp);
        }
    } else {
        out = cps;
    }

    // 4. UTF-16 encode
    int32_t n = 0;
    for (uint32_t cp : out) {
        if (cp <= 0xFFFF) {
            if (n >= destCapacity) { if (status) *status = U_BUFFER_OVERFLOW_ERROR; return n; }
            dest[n++] = (UChar)cp;
        } else {
            if (n + 2 > destCapacity) { if (status) *status = U_BUFFER_OVERFLOW_ERROR; return n; }
            const uint32_t v = cp - 0x10000;
            dest[n++] = (UChar)(0xD800 + (v >> 10));
            dest[n++] = (UChar)(0xDC00 + (v & 0x3FF));
        }
    }
    return n;
}

