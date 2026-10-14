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
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 *********************************************************************************/
#include <widget/alphabetindexer.h>
#include <algorithm>
#include <climits>

namespace cdroid{

/* java.text.Collator is not ported. AOSP constructs
 * `java.text.Collator.getInstance()` with PRIMARY strength — base-letter
 * comparison, ignoring case and accents, locale-tailored. This approximation
 * folds ASCII case only: correct for the ASCII alphabets the indexer is
 * documented for ("characters must be uppercase and sorted in ascii/unicode
 * order"); accented letters (e.g. "É" vs "E") compare as distinct code units
 * instead of PRIMARY-equal, and locale collation orders (Icelandic, German ß,
 * ...) are not honored. Growing the port past this seam means porting
 * java.text.Collator (or bridging i18n), not editing this function. */
static char16_t asciiToUpperFold(char16_t c){
    return (c >= u'a' && c <= u'z') ? char16_t(c - u'a' + u'A') : c;
}

static int collatorCompare(const std::u16string& lhs, const std::u16string& rhs){
    const size_t n = std::min(lhs.size(), rhs.size());
    for (size_t i = 0; i < n; i++) {
        const char16_t a = asciiToUpperFold(lhs[i]);
        const char16_t b = asciiToUpperFold(rhs[i]);
        if (a != b) return a < b ? -1 : 1;
    }
    if (lhs.size() == rhs.size()) return 0;
    return lhs.size() < rhs.size() ? -1 : 1;
}

AlphabetIndexer::AlphabetIndexer(Cursor* cursor, int sortedColumnIndex, const std::u16string& alphabet)
    : mDataCursor(cursor), mColumnIndex(sortedColumnIndex), mAlphabet(alphabet) {
    mAlphabetLength = (int)alphabet.size();
    mAlphabetArray.resize(mAlphabetLength);
    for (int i = 0; i < mAlphabetLength; i++) {
        mAlphabetArray[i] = std::u16string(1, alphabet[i]);
    }
    /* Java: mAlphaMap = new SparseIntArray(mAlphabetLength) — the port's
     * SparseIntArray has no initial-capacity ctor; default-constructed. */
    /* Wire the DataSetObserver face (Java: `extends DataSetObserver`, and the
     * @hide onChanged/onInvalidated overrides drop the index cache). The
     * lambdas carry the liveness token so a copy held by a cursor no-ops once
     * this indexer is destroyed (the GC-pinned `this` of the original). */
    mAlive = std::make_shared<bool>(true);
    const std::weak_ptr<bool> token(mAlive);
    mObserver.onChanged     = [token, this]() { if (token.lock()) mAlphaMap.clear(); };
    mObserver.onInvalidated = [token, this]() { if (token.lock()) mAlphaMap.clear(); };
    if (cursor != nullptr) {
        cursor->registerDataSetObserver(mObserver);
    }
    /* Get a Collator for the current locale for string comparisons.
     * (java.text.Collator missing — see collatorCompare above.) */
}

AlphabetIndexer::~AlphabetIndexer() {
    /* Java relies on GC here (no unregister anywhere in AOSP). The observer
     * copies registered on cursors carry the liveness token and no-op after
     * this destructor; nothing to tear down. */
}

const DataSetObserver& AlphabetIndexer::getDataSetObserver()const{
    return mObserver;
}

std::vector<void*> AlphabetIndexer::getSections() {
    /* Java returns the mAlphabetArray reference (Object[]); the port's
     * SectionIndexer face (widget/adapter.h) carries std::vector<void*>, so
     * hand out pointers to the (stable, never-resized) elements. */
    std::vector<void*> sections(mAlphabetArray.size());
    for (size_t i = 0; i < mAlphabetArray.size(); i++) {
        sections[i] = &mAlphabetArray[i];
    }
    return sections;
}

SectionIndexer AlphabetIndexer::asSectionIndexer() {
    /* C++-only bridge (Java gets this for free via `implements
     * SectionIndexer`): bind the three methods into the port's function-struct
     * face, with the same liveness token as the observer. */
    const std::weak_ptr<bool> token(mAlive);
    SectionIndexer sectionIndexer;
    sectionIndexer.getSections = [token, this]() -> std::vector<void*> {
        return token.lock() ? this->getSections() : std::vector<void*>();
    };
    sectionIndexer.getPositionForSection = [token, this](int sectionIndex) -> int {
        return token.lock() ? this->getPositionForSection(sectionIndex) : 0;
    };
    sectionIndexer.getSectionForPosition = [token, this](int position) -> int {
        return token.lock() ? this->getSectionForPosition(position) : 0;
    };
    return sectionIndexer;
}

void AlphabetIndexer::setCursor(Cursor* cursor) {
    if (mDataCursor != nullptr) {
        mDataCursor->unregisterDataSetObserver(mObserver);
    }
    mDataCursor = cursor;
    if (cursor != nullptr) {
        mDataCursor->registerDataSetObserver(mObserver);
    }
    mAlphaMap.clear();
}

int AlphabetIndexer::compare(const std::u16string& word, const std::u16string& letter) {
    std::u16string firstLetter;
    if (word.empty()) {
        firstLetter = u" ";
    } else {
        firstLetter = word.substr(0, 1);
    }

    return collatorCompare(firstLetter, letter);
}

int AlphabetIndexer::getPositionForSection(int sectionIndex) {
    SparseIntArray& alphaMap = mAlphaMap;
    Cursor* cursor = mDataCursor;

    /* Java: `cursor == null || mAlphabet == null` — the port stores the
     * alphabet by value, so only the cursor can be null here. */
    if (cursor == nullptr) {
        return 0;
    }

    // Check bounds
    if (sectionIndex <= 0) {
        return 0;
    }
    if (sectionIndex >= mAlphabetLength) {
        sectionIndex = mAlphabetLength - 1;
    }

    const int savedCursorPos = cursor->getPosition();

    const int count = cursor->getCount();
    int start = 0;
    int end = count;
    int pos;

    const char16_t letter = mAlphabet[sectionIndex];
    const std::u16string targetLetter(1, letter);
    const int key = letter;
    // Check map
    pos = alphaMap.get(key, INT_MIN);
    if (INT_MIN != pos) {
        // Is it approximate? Using negative value to indicate that it's
        // an approximation and positive value when it is the accurate
        // position.
        if (pos < 0) {
            pos = -pos;
            end = pos;
        } else {
            // Not approximate, this is the confirmed start of section, return it
            return pos;
        }
    }

    // Do we have the position of the previous section?
    if (sectionIndex > 0) {
        const int prevLetter = mAlphabet[sectionIndex - 1];
        const int prevLetterPos = alphaMap.get(prevLetter, INT_MIN);
        if (prevLetterPos != INT_MIN) {
            start = std::abs(prevLetterPos);
        }
    }

    // Now that we have a possibly optimized start and end, let's binary search

    pos = (end + start) / 2;

    while (pos < end) {
        // Get letter at pos
        cursor->moveToPosition(pos);
        std::u16string curName = cursor->getString(mColumnIndex);
        if (cursor->isNull(mColumnIndex)) {   // Java: `curName == null`
            if (pos == 0) {
                break;
            } else {
                pos--;
                continue;
            }
        }
        const int diff = compare(curName, targetLetter);
        if (diff != 0) {
            // TODO: Commenting out approximation code because it doesn't work for certain
            // lists with custom comparators
            // Enter approximation in hash if a better solution doesn't exist
            // String startingLetter = Character.toString(getFirstLetter(curName));
            // int startingLetterKey = startingLetter.charAt(0);
            // int curPos = alphaMap.get(startingLetterKey, Integer.MIN_VALUE);
            // if (curPos == Integer.MIN_VALUE || Math.abs(curPos) > pos) {
            //     Negative pos indicates that it is an approximation
            //     alphaMap.put(startingLetterKey, -pos);
            // }
            // if (mCollator.compare(startingLetter, targetLetter) < 0) {
            if (diff < 0) {
                start = pos + 1;
                if (start >= count) {
                    pos = count;
                    break;
                }
            } else {
                end = pos;
            }
        } else {
            // They're the same, but that doesn't mean it's the start
            if (start == pos) {
                // This is it
                break;
            } else {
                // Need to go further lower to find the starting row
                end = pos;
            }
        }
        pos = (start + end) / 2;
    }
    alphaMap.put(key, pos);
    cursor->moveToPosition(savedCursorPos);
    return pos;
}

int AlphabetIndexer::getSectionForPosition(int position) {
    const int savedCursorPos = mDataCursor->getPosition();
    mDataCursor->moveToPosition(position);
    std::u16string curName = mDataCursor->getString(mColumnIndex);
    mDataCursor->moveToPosition(savedCursorPos);
    // Linear search, as there are only a few items in the section index
    // Could speed this up later if it actually gets used.
    for (int i = 0; i < mAlphabetLength; i++) {
        const char16_t letter = mAlphabet[i];
        const std::u16string targetLetter(1, letter);
        if (compare(curName, targetLetter) == 0) {
            return i;
        }
    }
    return 0; // Don't recognize the letter - falls under zero'th section
}

}//endof namespace
