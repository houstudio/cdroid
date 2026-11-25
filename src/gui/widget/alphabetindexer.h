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
#ifndef __ALPHABET_INDEXER_H__
#define __ALPHABET_INDEXER_H__
#include <core/cdroidefs.h>
/* Line-by-line port of android.widget.AlphabetIndexer
 * (~/Android/Sdk/sources/android-36/android/widget/AlphabetIndexer.java).
 *
 * Port seams (the Java shape does not map 1:1):
 *  - Java `extends DataSetObserver implements SectionIndexer`. The port's
 *    DataSetObserver is a VALUE EventSet (widget/adapter.h): registration
 *    stores a copy and identity is shared, so "extends" becomes a wired
 *    observer member exposed by getDataSetObserver() — hosts and the indexer
 *    itself register copies of it on the cursor. The port's SectionIndexer is
 *    a struct of three std::functions, not a virtual interface; this class
 *    carries the three methods verbatim and asSectionIndexer() bridges them
 *    into that struct for FastScroller-style hosts.
 *  - java.text.Collator (PRIMARY strength) is not ported; compare() uses the
 *    ASCII-folding approximation in alphabetindexer.cc (see the note there).
 *  - CharSequence alphabet / String word-letter parameters become
 *    std::u16string by value — the indexer only reads them (charAt/length),
 *    and storing a borrowed CharSequence* would burden callers with lifetime.
 */
#include <memory>
#include <string>
#include <vector>
#include <core/sparsearray.h>   // SparseIntArray
#include <widget/adapter.h>     // DataSetObserver, SectionIndexer
#include <widget/cursor.h>      // Cursor (minimal android.database.Cursor port)

namespace cdroid{

class CDROID_PUBLIC_API AlphabetIndexer{
public:
    /**
     * Constructs the indexer.
     * @param cursor the cursor containing the data set
     * @param sortedColumnIndex the column number in the cursor that is sorted
     *        alphabetically
     * @param alphabet string containing the alphabet, with space as the first character.
     *        For example, use the string " ABCDEFGHIJKLMNOPQRSTUVWXYZ" for English indexing.
     *        The characters must be uppercase and be sorted in ascii/unicode order. Basically
     *        characters in the alphabet will show up as preview letters.
     */
    AlphabetIndexer(Cursor* cursor, int sortedColumnIndex, const std::u16string& alphabet);
    virtual ~AlphabetIndexer();

    /**
     * Returns the section array constructed from the alphabet provided in the constructor.
     * @return the section array (the elements are std::u16string*, stable for the
     *         indexer's lifetime — the array is never resized after the ctor).
     *         Java returns Object[]; the port's SectionIndexer face carries
     *         void* (widget/adapter.h).
     */
    std::vector<void*> getSections();

    /* The "implements SectionIndexer" bridge (C++-only; no AOSP counterpart):
     * returns the three methods bound to this indexer, in the shape
     * FastScroller-style hosts consume (SectionIndexer, widget/adapter.h). */
    SectionIndexer asSectionIndexer();

    /**
     * Sets a new cursor as the data set and resets the cache of indices.
     * @param cursor the new cursor to use as the data set
     */
    void setCursor(Cursor* cursor);

    /**
     * Performs a binary search or cache lookup to find the first row that
     * matches a given section's starting letter.
     * @param sectionIndex the section to search for
     * @return the row index of the first occurrence, or the nearest next letter.
     * For instance, if searching for "T" and no "T" is found, then the first
     * row starting with "U" or any higher letter is returned. If there is no
     * data following "T" at all, then the list size is returned.
     */
    int getPositionForSection(int sectionIndex);

    /**
     * Returns the section index for a given position in the list by querying the item
     * and comparing it with all items in the section array.
     */
    int getSectionForPosition(int position);

    /* Java: AlphabetIndexer IS-A DataSetObserver (it extends one and registers
     * itself on the cursor). The port's observer is a value EventSet, so this
     * is the face to register: cursor->registerDataSetObserver(indexer.getDataSetObserver()).
     * onChanged/onInvalidated clear the index cache (@hide overrides in AOSP). */
    const DataSetObserver& getDataSetObserver()const;

protected:
    /**
     * Default implementation compares the first character of word with letter.
     */
    virtual int compare(const std::u16string& word, const std::u16string& letter);

    /**
     * Cursor that is used by the adapter of the list view.
     */
    Cursor* mDataCursor;

    /**
     * The index of the cursor column that this list is sorted on.
     */
    int mColumnIndex;

    /**
     * The string of characters that make up the indexing sections.
     */
    std::u16string mAlphabet;

    /**
     * Cached length of the alphabet array.
     */
    int mAlphabetLength;

private:
    /**
     * This contains a cache of the computed indices so far. It will get reset whenever
     * the dataset changes or the cursor changes.
     */
    SparseIntArray mAlphaMap;

    /* Liveness token for the observer lambdas: a destroyed indexer no-ops in a
     * cursor's observer list instead of dangling (the GC-pinned `this` of the
     * Java original — see the DataSetObserver note in widget/adapter.h). */
    std::shared_ptr<bool> mAlive;

    /* The DataSetObserver face (Java: `extends DataSetObserver`). */
    DataSetObserver mObserver;

    /**
     * The section array converted from the alphabet string.
     * Java: String[] mAlphabetArray.
     */
    std::vector<std::u16string> mAlphabetArray;
};

}//endof namespace
#endif/*__ALPHABET_INDEXER_H__*/
