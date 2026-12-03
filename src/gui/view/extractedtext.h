#ifndef __EXTRACTED_TEXT_H__
#define __EXTRACTED_TEXT_H__
/*********************************************************************************
 * Port of android.view.inputmethod.ExtractedText (android-36, Apache 2.0).
 *
 * A plain data holder: the IME hands it to TextView.setExtractedText to push the
 * text it is editing, the partial range that text covers, the selection and the
 * "selecting" flag. Java's fields are public and mutable; the CharSequence
 * members are borrowed (the caller owns them), matching Java reference
 * semantics, and no Parcelable face is ported (the port has no ITEM parcel leg
 * for the IME).
 *********************************************************************************/
#include <core/cdroidefs.h>
#include <text/charsequence.h>

namespace cdroid{

class CDROID_PUBLIC_API ExtractedText {
public:
    static constexpr int FLAG_SELECTING = 1 << 1;

    CharSequence* text = nullptr;      // borrowed: the extracted text
    int startOffset = 0;               // offset of text[0] inside the whole document
    int partialStartOffset = -1;       // -1: text covers the whole document
    int partialEndOffset = -1;         // -1: text covers the whole document
    int selectionStart = 0;
    int selectionEnd = 0;
    int flags = 0;
    CharSequence* hint = nullptr;      // borrowed: the view's hint while extracting
};

}   // namespace cdroid
#endif
