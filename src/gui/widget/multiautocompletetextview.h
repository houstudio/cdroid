/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License
 * as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 *********************************************************************************/
#ifndef __MULTIAUTOCOMPLETETEXTVIEW_H__
#define __MULTIAUTOCOMPLETETEXTVIEW_H__
#include <core/cdroidefs.h>
#include <widget/autocompletetextview.h>
#include <memory>

namespace cdroid {

/* AOSP android.widget.MultiAutoCompleteTextView (MultiAutoCompleteTextView.java,
 * android-36 reviewed: 282 lines). An editable text view, extending
 * AutoCompleteTextView, that shows completion suggestions for the token the
 * cursor is in instead of the entire contents. You must provide a Tokenizer
 * to distinguish the tokens. */
class CDROID_PUBLIC_API MultiAutoCompleteTextView : public AutoCompleteTextView {
public:
    /* AOSP :223-241. Token offsets are in the port's UTF-8 string face
     * (ASCII-identical to AOSP char offsets; ',' and ' ' are single-byte in
     * UTF-8 so scanning is safe on multibyte text). */
    class CDROID_PUBLIC_API Tokenizer {
    public:
        virtual ~Tokenizer() = default;
        /* Returns the start of the token that ends at offset cursor. */
        virtual int findTokenStart(const std::string& text, int cursor) const = 0;
        /* Returns the end of the token (minus trailing punctuation) that
         * begins at offset cursor. */
        virtual int findTokenEnd(const std::string& text, int cursor) const = 0;
        /* Returns text, modified if necessary to ensure it ends with a token
         * terminator (for example a space or comma). */
        virtual std::string terminateToken(const std::string& text) const = 0;
    };

    /* AOSP :244-282. Simple Tokenizer for lists where the items are
     * separated by a comma and one or more spaces. */
    class CDROID_PUBLIC_API CommaTokenizer : public Tokenizer {
    public:
        int findTokenStart(const std::string& text, int cursor) const override;
        int findTokenEnd(const std::string& text, int cursor) const override;
        std::string terminateToken(const std::string& text) const override;
    };

    MultiAutoCompleteTextView(Context* context);
    MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs);
    MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs, int defStyleAttr);
    MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs,
                              int defStyleAttr, int defStyleRes);
    ~MultiAutoCompleteTextView() override;

    /* AOSP :84. Sets the Tokenizer used to determine the relevant range of
     * the text where the user is typing. Borrowed reference (AOSP GC): the
     * caller keeps ownership — same convention as setValidator. */
    void setTokenizer(Tokenizer* t);

    std::string getAccessibilityClassName() const override;

protected:
    /* AOSP :97-110 — filter on the current token only. */
    void performFiltering(const std::string& text, int keyCode) override;
    /* AOSP :168-171 — filtering entry with an explicit token range. */
    void performFiltering(const std::string& text, int start, int end, int keyCode);
    /* AOSP :113-134 — threshold applies to the token, not the whole text. */
    bool enoughToFilter() const override;
    /* AOSP :137-164 — validate each token individually; empty tokens removed. */
    void performValidation() override;
    /* AOSP :173-198 — replace the current token with terminateToken(text). */
    void replaceText(const std::string& text) override;

private:
    Tokenizer* mTokenizer = nullptr;
    /* Liveness token for the Filter result callbacks this subclass installs
     * (AOSP passes `this` as the FilterListener under GC); mirrors the base
     * class's private mAliveFlag without widening its access. */
    std::shared_ptr<bool> mAlive = std::make_shared<bool>(true);
};

} //endof namespace cdroid

#endif//__MULTIAUTOCOMPLETETEXTVIEW_H__
