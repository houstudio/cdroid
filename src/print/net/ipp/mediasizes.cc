/*
 * Port of the bips media size tables (see mediasizes.h). Values are verbatim
 * from jni/ipphelper/ipphelper.c SupportedMediaSizes and
 * src/com/android/bips/jni/MediaSizes.java.
 *
 * A note on rounding (from ipphelper.c): in some cases the Android-specified
 * width (in mils) is rounded down; the table keeps the rounded-up values.
 */
#include <net/ipp/mediasizes.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cdroid {
namespace net {
namespace ipp {

namespace {

/* bips jni/include/media_sizes.h codes for the table rows; pwg names and
 * dimensions copied from ipphelper.c SupportedMediaSizes. */
const MediaSizeTableElement kSupportedMediaSizes[] = {
    { US_LETTER, "LETTER", 8500, 11000, kUnknownValue, kUnknownValue,
      "na_letter_8.5x11in", 215900, 279400 },
    { US_LEGAL, "LEGAL", 8500, 14000, kUnknownValue, kUnknownValue,
      "na_legal_8.5x14in", 215900, 355600 },
    { LEDGER, "LEDGER", 11000, 17000, kUnknownValue, kUnknownValue,
      "na_ledger_11x17in", 279400, 431800 },
    { INDEX_CARD_5X7, "5X7", 5000, 7000, kUnknownValue, kUnknownValue,
      "na_5x7_5x7in", 127000, 177800 },

    // Android system uses width of 11690
    { ISO_A3, "A3", 11694, 16540, 297, 420, "iso_a3_297x420mm", 297000, 420000 },

    // Android system uses width of 8267
    { ISO_A4, "A4", 8268, 11692, 210, 297, "iso_a4_210x297mm", 210000, 297000 },
    { ISO_A5, "A5", 5830, 8270, 148, 210, "iso_a5_148x210mm", 148000, 210000 },

    // Android system uses width of 10118
    { JIS_B4, "JIS B4", 10119, 14331, 257, 364, "jis_b4_257x364mm", 257000, 364000 },

    // Android system uses width of 7165
    { JIS_B5, "JIS B5", 7167, 10118, 182, 257, "jis_b5_182x257mm", 182000, 257000 },
    { US_GOVERNMENT_LETTER, "8x10", 8000, 10000, kUnknownValue, kUnknownValue,
      "na_govt-letter_8x10in", 203200, 254000 },
    { INDEX_CARD_4X6, "4x6", 4000, 6000, kUnknownValue, kUnknownValue,
      "na_index-4x6_4x6in", 101600, 152400 },
    { JPN_HAGAKI_PC, "JPOST", 3940, 5830, 100, 148, "jpn_hagaki_100x148mm",
      100000, 148000 },
    { PHOTO_89X119, "89X119", 3504, 4685, 89, 119, "om_dsc-photo_89x119mm",
      89000, 119000 },
    { CARD_54X86, "54X86", 2126, 3386, 54, 86, "om_card_54x86mm", 54000, 86000 },
    { OE_PHOTO_L, "L", 3500, 5000, kUnknownValue, kUnknownValue,
      "oe_photo-l_3.5x5in", 88900, 127000 },

    // Large formats
    { ISO_AND_JIS_A0, "A0", 33110, 46810, 841, 1189, "iso_a0_841x1189mm",
      841000, 1189000 },
    { ISO_AND_JIS_A1, "A1", 23390, 33110, 594, 841, "iso_a1_594x841mm",
      594000, 841000 },
    { ISO_AND_JIS_A2, "A2", 16540, 23390, 420, 594, "iso_a2_420x594mm",
      420000, 594000 },
    { ARCH_A, "9X12", 9000, 12000, kUnknownValue, kUnknownValue,
      "na_arch-a_9x12in", 228600, 304800 },
    { ARCH_B, "12X18", 12000, 18000, kUnknownValue, kUnknownValue,
      "na_arch-b_12x18in", 304800, 457200 },
    { ARCH_C, "18x24", 18000, 24000, kUnknownValue, kUnknownValue,
      "na_arch-c_18x24in", 457200, 609600 },
    { ARCH_D, "24x36", 24000, 36000, kUnknownValue, kUnknownValue,
      "na_arch-d_24x36in", 609600, 914400 },
    { ARCH_E, "36x48", 36000, 48000, kUnknownValue, kUnknownValue,
      "na_arch-e_36x48in", 914400, 1219200 },
    { ARCH_E1, "30x42", 30000, 42000, kUnknownValue, kUnknownValue,
      "na_wide-format_30x42in", 762000, 1066800 },
    { C_SIZE, "AnsiC", 17000, 22000, kUnknownValue, kUnknownValue,
      "na_c_17x22in", 431800, 558800 },
    { D_SIZE, "AnsiD", 22000, 34000, kUnknownValue, kUnknownValue,
      "na_d_22x34in", 558800, 863600 },
    { E_SIZE, "AnsiE", 34000, 44000, kUnknownValue, kUnknownValue,
      "na_e_34x44in", 863600, 1117600 },
    { F_SIZE, "AnsiF", 28000, 40000, kUnknownValue, kUnknownValue,
      "asme_f_28x40in", 711200, 1016000 },
    { SUPER_B, "SuperB", 13000, 19000, kUnknownValue, kUnknownValue,
      "na_super-b_13x19in", 330200, 482600 },

    // CDROID additions over the bips table (codes are the bips media_sizes.h
    // values): the stock ippeveprinter advertises these two envelopes in
    // media-supported / media-col-ready, and without table rows they would
    // be dropped from the parsed capabilities.
    { NO_10_ENVELOPE, "Env10", 4125, 9500, kUnknownValue, kUnknownValue,
      "na_number-10_4.125x9.5in", 104775, 241300 },
    { INTERNATIONAL_DL, "EnvDL", 4331, 8661, 110, 220,
      "iso_dl_110x220mm", 110000, 220000 },
};

const size_t kSupportedMediaSizeCount =
        sizeof(kSupportedMediaSizes) / sizeof(kSupportedMediaSizes[0]);

/* bips plugins/media.h: convert mils to 1/100 mm */
int miTo100mm(int mils) { return (mils / 1000) * 2540; }

}  // namespace

const MediaSizeTableElement* supportedMediaSizes() {
    return kSupportedMediaSizes;
}

size_t supportedMediaSizeCount() {
    return kSupportedMediaSizeCount;
}

const char* toMediaName(int code) {
    for (size_t i = 0; i < kSupportedMediaSizeCount; ++i) {
        if (kSupportedMediaSizes[i].mediaSize == code) {
            return kSupportedMediaSizes[i].pwgName;
        }
    }
    return nullptr;
}

int toMediaCode(const std::string& name) {
    for (size_t i = 0; i < kSupportedMediaSizeCount; ++i) {
        if (name == kSupportedMediaSizes[i].pwgName) {
            return kSupportedMediaSizes[i].mediaSize;
        }
    }
    return 0;
}

const char* defaultMediaName() {
    // Java MediaSizes.DEFAULT_MEDIA_NAME = ISO_A4
    return "iso_a4_210x297mm";
}

const std::vector<std::string>& defaultMediaNames() {
    // Java MediaSizes.DEFAULT_MEDIA_NAMES (static initializer order)
    static const std::vector<std::string> kDefaultMediaNames = {
        "iso_a4_210x297mm",
        "na_letter_8.5x11in",
        "na_index-4x6_4x6in",
        "na_5x7_5x7in",
    };
    return kDefaultMediaNames;
}

int ippFindMediaSize(const char* pwgKeyword) {
    for (size_t i = 0; i < kSupportedMediaSizeCount; ++i) {
        if (std::strcmp(kSupportedMediaSizes[i].pwgName, pwgKeyword) == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

const char* mapDFMediaToIPPKeyword(int mediaSize) {
    for (size_t i = 0; i < kSupportedMediaSizeCount; ++i) {
        if (kSupportedMediaSizes[i].mediaSize == mediaSize) {
            return kSupportedMediaSizes[i].pwgName;
        }
    }
    return kSupportedMediaSizes[0].pwgName;
}

int getMediaSizeNameFromDimens(unsigned int width, unsigned int height, int* mediaSize) {
    for (size_t i = 0; i < kSupportedMediaSizeCount; ++i) {
        if (static_cast<unsigned int>(kSupportedMediaSizes[i].widthInMicrometers) / 10 == width
                && static_cast<unsigned int>(kSupportedMediaSizes[i].heightInMicrometers) / 10
                        == height) {
            *mediaSize = kSupportedMediaSizes[i].mediaSize;
            return static_cast<int>(i);
        }
    }
    return -1;
}

void getPwgMediaSize(int mediaSize, float* mediaWidth, float* mediaHeight,
        const char** mediaSizeName) {
    size_t i = 0;
    for (; i < kSupportedMediaSizeCount; ++i) {
        if (mediaSize == kSupportedMediaSizes[i].mediaSize) {
            // Dimensions in 1/100 mm. Upstream's IPP path reads the micron
            // columns directly (ipphelper.c SupportedMediaSizes); the
            // _MI_TO_100MM macro truncates fractional inches (8500 mils ->
            // 8in) and is only used by the legacy PCL paths, so prefer the
            // micron columns, then mm, and only then the (lossy) mils macro.
            if (kSupportedMediaSizes[i].widthInMicrometers > 0
                    && kSupportedMediaSizes[i].heightInMicrometers > 0) {
                *mediaWidth = kSupportedMediaSizes[i].widthInMicrometers / 10.0f;
                *mediaHeight = kSupportedMediaSizes[i].heightInMicrometers / 10.0f;
            } else if (kSupportedMediaSizes[i].widthInMm != kUnknownValue
                    && kSupportedMediaSizes[i].heightInMm != kUnknownValue) {
                *mediaWidth = kSupportedMediaSizes[i].widthInMm * 100;
                *mediaHeight = kSupportedMediaSizes[i].heightInMm * 100;
            } else {
                *mediaWidth = std::floor(miTo100mm(kSupportedMediaSizes[i].widthInInches));
                *mediaHeight = std::floor(miTo100mm(kSupportedMediaSizes[i].heightInInches));
            }
            *mediaSizeName = kSupportedMediaSizes[i].pwgName;
            break;  // match found
        }
    }

    if (i == kSupportedMediaSizeCount) {
        // Media size not found, defaulting to letter (recursive fallback)
        getPwgMediaSize(US_LETTER, mediaWidth, mediaHeight, mediaSizeName);
    }
}

std::vector<std::string> toKnownMediaNames(const std::vector<std::string>& pwgNames) {
    std::vector<std::string> mediaNames;
    for (size_t i = 0; i < pwgNames.size(); ++i) {
        if (toMediaCode(pwgNames[i]) != 0
                && std::find(mediaNames.begin(), mediaNames.end(), pwgNames[i])
                        == mediaNames.end()) {
            mediaNames.push_back(pwgNames[i]);
        }
    }

    if (mediaNames.empty()) {
        mediaNames = defaultMediaNames();
    }
    return mediaNames;
}

}  // namespace ipp
}  // namespace net
}  // namespace cdroid
