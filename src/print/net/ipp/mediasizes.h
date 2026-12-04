/*
 * Port of com.android.bips.jni.MediaSizes (pwg name <-> backend code map)
 * merged with the native SupportedMediaSizes table from
 * jni/ipphelper/ipphelper.c. The Java map and the native table describe the
 * same pwg names; only the native table carries the dimensions the IPP
 * media-col / media-ready paths need, so one table serves both APIs.
 *
 * Headless: plain C++14, no cdroid types (cdprintnet invariant).
 */
#ifndef CDROID_NET_IPP_MEDIASIZES_H
#define CDROID_NET_IPP_MEDIASIZES_H

#include <cstddef>
#include <string>
#include <vector>

namespace cdroid {
namespace net {
namespace ipp {

/* Media size codes (subset of bips jni/include/media_sizes.h that the
 * SupportedMediaSizes table actually references; numbering is the PCL media
 * id numbering the backend vocabulary is built on). */
enum MediaSize {
    US_LETTER = 2,
    US_LEGAL = 3,
    US_GOVERNMENT_LETTER = 7,
    LEDGER = 11,
    C_SIZE = 12,
    D_SIZE = 13,
    E_SIZE = 14,
    SUPER_B = 16,
    ISO_AND_JIS_A2 = 28,
    ISO_AND_JIS_A1 = 29,
    ISO_AND_JIS_A0 = 30,
    ISO_A5 = 25,
    ISO_A4 = 26,
    ISO_A3 = 27,
    JIS_B5 = 45,
    JIS_B4 = 46,
    JPN_HAGAKI_PC = 71,
    INDEX_CARD_4X6 = 74,
    NO_10_ENVELOPE = 81,
    INTERNATIONAL_DL = 90,
    INDEX_CARD_5X7 = 122,
    ARCH_A = 176,
    ARCH_B = 177,
    ARCH_C = 178,
    ARCH_D = 179,
    ARCH_E = 180,
    ARCH_E1 = 181,
    F_SIZE = 182,
    PHOTO_89X119 = 302,
    CARD_54X86 = 303,
    OE_PHOTO_L = 304,
};

/* Millimeter dimensions not applicable for a size (bips plugins/media.h) */
const int kUnknownValue = -1;

/* One row of the bips SupportedMediaSizes table (ipphelper.c) */
struct MediaSizeTableElement {
    int mediaSize;              // MediaSize code
    const char* pcl6Name;       // legacy PCL6 label, e.g. "LETTER"
    int widthInInches;          // mils (1/1000 inch)
    int heightInInches;         // mils
    int widthInMm;              // kUnknownValue when only inch dims exist
    int heightInMm;
    const char* pwgName;        // e.g. "na_letter_8.5x11in"
    int widthInMicrometers;
    int heightInMicrometers;
};

/* The full known-media table (33 upstream entries in table order, plus the
 * two envelope rows below that the stock ippeveprinter test printer
 * advertises and the bips table lacks). */
const MediaSizeTableElement* supportedMediaSizes();
size_t supportedMediaSizeCount();

/* Java MediaSizes.toMediaName: backend string for a backend code, nullptr if
 * the code is unknown. */
const char* toMediaName(int code);

/* Java MediaSizes.toMediaCode: backend code for a backend string, 0 if the
 * name is unknown. */
int toMediaCode(const std::string& name);

/* Java MediaSizes.DEFAULT_MEDIA_NAME ("iso_a4_210x297mm"). */
const char* defaultMediaName();

/* Java MediaSizes.DEFAULT_MEDIA_NAMES (a4, letter, 4x6, 5x7). */
const std::vector<std::string>& defaultMediaNames();

/* ipphelper.c ipp_find_media_size: index of the table row whose pwg name
 * matches, else -1. */
int ippFindMediaSize(const char* pwgKeyword);

/* ipphelper.c mapDFMediaToIPPKeyword: pwg name for a media size code, falling
 * back to letter (row 0) when the code is unknown. */
const char* mapDFMediaToIPPKeyword(int mediaSize);

/* ipphelper.c getMediaSizeNameFromDimens: match by x/y dimension in 1/100 mm,
 * writing the media size code; returns the table index or -1. */
int getMediaSizeNameFromDimens(unsigned int width, unsigned int height, int* mediaSize);

/* ipp_print.c _get_pwg_media_size: width/height in 1/100 mm plus the pwg name
 * for a media size code; letter fallback when unknown. */
void getPwgMediaSize(int mediaSize, float* mediaWidth, float* mediaHeight,
        const char** mediaSizeName);

/* Java LocalPrinterCapabilities.buildCapabilities media-name normalization:
 * keep only names present in the table, drop duplicates (order preserved),
 * fall back to DEFAULT_MEDIA_NAMES when nothing survives. */
std::vector<std::string> toKnownMediaNames(const std::vector<std::string>& pwgNames);

}  // namespace ipp
}  // namespace net
}  // namespace cdroid

#endif  // CDROID_NET_IPP_MEDIASIZES_H
