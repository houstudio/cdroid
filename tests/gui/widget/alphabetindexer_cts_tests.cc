// Port of AOSP CTS AlphabetIndexerTest
// (cts/tests/tests/widget/src/android/widget/cts/AlphabetIndexerTest.java, android-12).
// Headless: AlphabetIndexer is a plain data helper riding a Cursor — no view
// attachment and no pumping needed (same tier as the ArrayAdapter data-face
// cases in arrayadapter_cts_tests.cc).
//
// Test double: the port has no android.database.MatrixCursor, so MatrixCursor
// below is a minimal in-memory stand-in (columns + addRow) implementing the
// Cursor surface (widget/cursor.h) that AlphabetIndexer consumes.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <string>
#include <utility>
#include <vector>
#include <widget/alphabetindexer.h>
#include <widget/cursor.h>

using namespace cdroid;

namespace {

const std::vector<std::u16string> COUNTRIES_LIST = {
        u"Argentina", u"Australia", u"China", u"France",
        u"Germany", u"Italy", u"Japan", u"United States"};
const std::vector<std::u16string> NAMES_LIST = {
        u"Andy", u"Bergkamp", u"David", u"Jacky",
        u"Kevin", u"Messi", u"Michael", u"Steven"};
const std::u16string ALPHABET = u" ABCDEFGHIJKLMNOPQRSTUVWXYZ";
const int SORTED_COLUMN_INDEX = 1;

const int INDEX_OF_ARGENTINA = 0;
const int INDEX_OF_CHINA = 2;
const int INDEX_OF_UNITED_STATES = 7;

const int INDEX_OF_BERGKAMP = 1;
const int INDEX_OF_MESSI = 5;
const int INDEX_OF_STEVEN = 7;

// Java String.indexOf(char) for the alphabet lookups (every letter asked for
// here is present, so the npos branch is unreachable in this suite).
int indexOf(const std::u16string& s, char16_t c) {
    const size_t i = s.find(c);
    return i == std::u16string::npos ? -1 : (int)i;
}

/* Minimal MatrixCursor (android.database.MatrixCursor) double: a fixed column
 * set plus rows appended with addRow(). moveToPosition follows
 * AbstractCursor.moveToPosition (android-36): clamp to before-first/after-last
 * and return false, no-op moves return true. Observer registry mirrors the
 * Adapter convention in widget/adapter.cc (copy + EventSet identity). */
class MatrixCursor : public Cursor {
public:
    MatrixCursor(std::vector<std::u16string> columns, int initialCapacity)
        : mColumns(std::move(columns)) {
        (void)initialCapacity;   // Java pre-sizes the row array; irrelevant here
    }

    void addRow(const std::vector<std::u16string>& row) { mRows.push_back(row); }

    int getCount() const override { return (int)mRows.size(); }
    int getPosition() const override { return mPos; }
    bool moveToPosition(int position) override {
        // Make sure position isn't past the end of the cursor
        const int count = getCount();
        if (position >= count) {
            mPos = count;
            return false;
        }
        // Make sure position isn't before the beginning of the cursor
        if (position < 0) {
            mPos = -1;
            return false;
        }
        // Check for no-op moves, and skip the rest of the work for them
        if (position == mPos) {
            return true;
        }
        mPos = position;
        return true;
    }
    std::u16string getString(int columnIndex) const override {
        return mRows[mPos][columnIndex];
    }
    bool isNull(int columnIndex) const override {
        (void)columnIndex;   // this double never stores null cells
        return false;
    }
    void registerDataSetObserver(const DataSetObserver& observer) override {
        for (const auto& obs : mObservers) {
            if (obs == observer) return;   // duplicate rejected (Adapter convention)
        }
        mObservers.push_back(observer);
    }
    void unregisterDataSetObserver(const DataSetObserver& observer) override {
        for (auto it = mObservers.begin(); it != mObservers.end(); ++it) {
            if (*it == observer) {
                mObservers.erase(it);
                return;
            }
        }
    }

private:
    std::vector<std::u16string> mColumns;
    std::vector<std::vector<std::u16string>> mRows;
    std::vector<DataSetObserver> mObservers;
    int mPos = -1;   // before first (AbstractCursor initial position)
};

Cursor* createCursor(const std::u16string& listName, const std::vector<std::u16string>& listData) {
    const std::vector<std::u16string> columns = {u"_id", listName};

    MatrixCursor* cursor = new MatrixCursor(columns, (int)listData.size());
    for (size_t i = 0; i < listData.size(); i++) {
        // Java addRow(new Object[] { i, listData[i] }) — the _id cell is an
        // Integer; stored as its decimal digits (ASCII), never read by the suite.
        const std::string id = std::to_string(i);
        cursor->addRow({std::u16string(id.begin(), id.end()), listData[i]});
    }
    return cursor;
}

/**
 * MyAlphabetIndexer for test — makes the protected compare() callable
 * (the AOSP subclass does the same to reach the protected super method).
 */
class MyAlphabetIndexer : public AlphabetIndexer {
public:
    MyAlphabetIndexer(Cursor* cursor, int sortedColumnIndex, const std::u16string& alphabet)
        : AlphabetIndexer(cursor, sortedColumnIndex, alphabet) {
    }
    int compare(const std::u16string& word, const std::u16string& letter) override {
        return AlphabetIndexer::compare(word, letter);
    }
};

TEST(AlphabetIndexerCts, AlphabetIndexer) {
    Cursor* c1 = createCursor(u"Country", COUNTRIES_LIST);

    AlphabetIndexer indexer(c1, SORTED_COLUMN_INDEX, ALPHABET);

    // test getSections
    // Java asserts `sections instanceof String[]` — the port's section
    // elements are std::u16string* (getSections()); the casts below verify it.
    std::vector<void*> sections = indexer.getSections();
    ASSERT_EQ(ALPHABET.size(), sections.size());
    ASSERT_EQ(ALPHABET[0], (*static_cast<const std::u16string*>(sections[0]))[0]);
    ASSERT_EQ(ALPHABET[1], (*static_cast<const std::u16string*>(sections[1]))[0]);
    ASSERT_EQ(ALPHABET[ALPHABET.size() - 2],
            (*static_cast<const std::u16string*>(sections[ALPHABET.size() - 2]))[0]);
    ASSERT_EQ(ALPHABET[ALPHABET.size() - 1],
            (*static_cast<const std::u16string*>(sections[ALPHABET.size() - 1]))[0]);

    // test getPositionForSection
    // search for 'A'
    int index = indexOf(ALPHABET, u'A');
    ASSERT_EQ(INDEX_OF_ARGENTINA, indexer.getPositionForSection(index));

    // search for 'C'
    index = indexOf(ALPHABET, u'C');
    ASSERT_EQ(INDEX_OF_CHINA, indexer.getPositionForSection(index));

    // search for 'T', and it should search for "United States"
    index = indexOf(ALPHABET, u'T');
    ASSERT_EQ(INDEX_OF_UNITED_STATES, indexer.getPositionForSection(index));

    // search for 'X', return the length
    index = indexOf(ALPHABET, u'X');
    ASSERT_EQ((int)COUNTRIES_LIST.size(), indexer.getPositionForSection(index));

    // test getSectionForPosition
    ASSERT_EQ(indexOf(ALPHABET, u'A'), indexer.getSectionForPosition(0));
    ASSERT_EQ(indexOf(ALPHABET, u'C'), indexer.getSectionForPosition(2));
    ASSERT_EQ(indexOf(ALPHABET, u'G'), indexer.getSectionForPosition(4));
    ASSERT_EQ(indexOf(ALPHABET, u'J'), indexer.getSectionForPosition(6));

    // test setCursor
    Cursor* c2 = createCursor(u"Name", NAMES_LIST);

    indexer.setCursor(c2);

    // test getPositionForSection in Name Cursor
    // search for 'B'
    index = indexOf(ALPHABET, u'B');
    ASSERT_EQ(INDEX_OF_BERGKAMP, indexer.getPositionForSection(index));

    // search for 'M'
    index = indexOf(ALPHABET, u'M');
    ASSERT_EQ(INDEX_OF_MESSI, indexer.getPositionForSection(index));

    // search for 'P', and it should search for "Steven"
    index = indexOf(ALPHABET, u'P');
    ASSERT_EQ(INDEX_OF_STEVEN, indexer.getPositionForSection(index));

    // search for 'T', return the length
    index = indexOf(ALPHABET, u'T');
    ASSERT_EQ((int)NAMES_LIST.size(), indexer.getPositionForSection(index));

    // Ownership: the indexer holds raw Cursor*s (Java is GC-pinned); the
    // cursors outlive the queries above, so plain deletes are safe here.
    delete c1;
    delete c2;
}

TEST(AlphabetIndexerCts, Compare) {
    Cursor* cursor = createCursor(u"Country", COUNTRIES_LIST);

    MyAlphabetIndexer indexer(cursor, SORTED_COLUMN_INDEX, ALPHABET);
    ASSERT_EQ(0, indexer.compare(u"Golfresort", u"G"));
    ASSERT_GT(indexer.compare(u"Golfresort", u"F"), 0);
    ASSERT_LT(indexer.compare(u"Golfresort", u"H"), 0);

    delete cursor;
}

}  // namespace
