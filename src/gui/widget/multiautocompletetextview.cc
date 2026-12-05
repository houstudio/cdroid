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
#include <widget/multiautocompletetextview.h>
#include <text/textutils.h>
#include <functional>
#include <memory>
#include <text/spannablestringbuilder.h>

namespace cdroid {

DECLARE_WIDGET2(MultiAutoCompleteTextView, "android.widget.MultiAutoCompleteTextView")

/* AOSP ctor chain :61-77 — every ctor funnels into the 4-arg super call. */
MultiAutoCompleteTextView::MultiAutoCompleteTextView(Context* context)
    : MultiAutoCompleteTextView(context, nullptr) {
}

MultiAutoCompleteTextView::MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs)
    : MultiAutoCompleteTextView(context, attrs, 0) {
    /* AOSP passes com.android.internal.R.attr.autoCompleteTextViewStyle as
     * defStyleAttr; the port's ACTV resolves the default from the theme the
     * same way its own 2-arg ctor does. */
}

MultiAutoCompleteTextView::MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs,
                                                      int defStyleAttr)
    : MultiAutoCompleteTextView(context, attrs, defStyleAttr, 0) {
}

MultiAutoCompleteTextView::MultiAutoCompleteTextView(Context* context, const AttributeSet* attrs,
                                                      int defStyleAttr, int defStyleRes)
    : AutoCompleteTextView(context, attrs, defStyleAttr, defStyleRes) {
    /* AOSP finishInit() :79 is an empty package-private hook. */
}

MultiAutoCompleteTextView::~MultiAutoCompleteTextView() {
    /* The base class's dtor already flips its token early for the same
     * dying-view gate; nothing further to do here (the subclass's separate
     * wheel existed only because the base's old member was private). */
}

void MultiAutoCompleteTextView::setTokenizer(Tokenizer* t) {
    mTokenizer = t;
}

/* AOSP :97-110. */
void MultiAutoCompleteTextView::performFiltering(const std::string& text, int keyCode) {
    if (enoughToFilter()) {
        const int end = getSelectionEnd();
        const int start = mTokenizer->findTokenStart(text, end);
        performFiltering(text, start, end, keyCode);
    } else {
        dismissDropDown();

        Filter* f = getFilter();
        if (f != nullptr) {
            /* AOSP passes null (reset to the unfiltered list); the port's
             * Filter face takes a constraint string — empty is the reset
             * idiom, guarded by the alive flag like the base class. */
            f->filter(std::string(), [this, alive = getAliveFlag()](int count) {
                auto flag = alive.lock();
                if (!flag || !*flag) return;
                onFilterComplete(count);
            });
        }
    }
}

/* AOSP :168-171. */
void MultiAutoCompleteTextView::performFiltering(const std::string& text, int start,
                                                 int end, int keyCode) {
    (void)keyCode;
    getFilter()->filter(text.substr(start, end - start), [this, alive = getAliveFlag()](int count) {
        auto flag = alive.lock();
        if (!flag || !*flag) return;
        onFilterComplete(count);
    });
}

/* AOSP :113-134. */
bool MultiAutoCompleteTextView::enoughToFilter() const {
    const int end = getSelectionEnd();
    if (end < 0 || mTokenizer == nullptr) {
        return false;
    }
    /* getText() is non-const on the port's TextView face (Java has no
     * const); the read below does not mutate, mirroring AOSP :119. */
    const std::string text = const_cast<MultiAutoCompleteTextView*>(this)->getText().toUTF8();
    const int start = mTokenizer->findTokenStart(text, end);
    return end - start >= getThreshold();
}

/* AOSP :137-164 — walk tokens from the end backwards so in-place edits never
 * invalidate the offsets still to be visited. */
void MultiAutoCompleteTextView::performValidation() {
    Validator* v = getValidator();

    if (v == nullptr || mTokenizer == nullptr) {
        return;
    }

    Editable& e = getText();
    const std::string text = e.toUTF8();
    int i = (int)text.length();
    while (i > 0) {
        const int start = mTokenizer->findTokenStart(text, i);
        const int end = mTokenizer->findTokenEnd(text, start);

        const std::string sub = text.substr(start, end - start);
        if (sub.empty()) {
            e.replace(start, i, SpannableStringBuilder(std::u16string()));
        } else if (!v->isValid(sub)) {
            e.replace(start, i, SpannableStringBuilder(
                    TextUtils::utf8_utf16(mTokenizer->terminateToken(v->fixText(sub)))));
        }

        i = start;
    }
}

/* AOSP :173-198. */
void MultiAutoCompleteTextView::replaceText(const std::string& text) {
    /* TODO(text): clearComposingText() is not ported (same as the base
     * ACTV::replaceText). */

    const int end = getSelectionEnd();
    Editable& editable = getText();
    const std::string current = editable.toUTF8();
    const int start = mTokenizer->findTokenStart(current, end);

    /* TODO(text): QwertyKeyListener.markAsReplaced (AOSP :191, the
     * TextKeyListener.Replaced undo marker) is not ported — the DEL-undoes-
     * the-completion behavior needs the Replaced span machinery. */
    editable.replace(start, end, SpannableStringBuilder(
            TextUtils::utf8_utf16(mTokenizer->terminateToken(text))));
}

std::string MultiAutoCompleteTextView::getAccessibilityClassName() const {
    return "android.widget.MultiAutoCompleteTextView";
}

/* AOSP CommaTokenizer :246-256. */
int MultiAutoCompleteTextView::CommaTokenizer::findTokenStart(const std::string& text,
                                                              int cursor) const {
    int i = cursor;

    while (i > 0 && text.at(i - 1) != ',') {
        i--;
    }
    while (i < cursor && text.at(i) == ' ') {
        i++;
    }

    return i;
}

/* AOSP :258-270. */
int MultiAutoCompleteTextView::CommaTokenizer::findTokenEnd(const std::string& text,
                                                            int cursor) const {
    const int len = (int)text.length();
    int i = cursor;

    while (i < len) {
        if (text.at(i) == ',') {
            return i;
        } else {
            i++;
        }
    }

    return len;
}

/* AOSP :272-282. The AOSP preserves spans on the terminated token via
 * SpannableString + TextUtils.copySpansFrom when the input is a Spanned;
 * the port's tokenizer face is the UTF-8 string face (no span carrier), so
 * every input takes the plain-append branch. */
std::string MultiAutoCompleteTextView::CommaTokenizer::terminateToken(const std::string& text) const {
    int i = (int)text.length();

    while (i > 0 && text.at(i - 1) == ' ') {
        i--;
    }

    if (i > 0 && text.at(i - 1) == ',') {
        return text;
    }
    return text + ", ";
}

}//endof namespace cdroid
