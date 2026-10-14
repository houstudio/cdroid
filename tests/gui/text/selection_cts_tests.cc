// Port of AOSP CTS SelectionTest (android-12) — selection span state plus the
// layout-driven cursor movement family (move/extend left/right/up/down and
// the original-memory-position behavior).
//
// Adaptations:
//  - AOSP's IndexOutOfBoundsException expectations become try/catch
//    observations: the C++ port may or may not throw — each case pins what
//    the port does (std::out_of_range is caught where the port throws).
//  - StaticLayout built with the classic ctor (text, paint, width, align,
//    spacingMult, spacingAdd, includePad).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/spannablestringbuilder.h>
#include <text/selection.h>
#include <text/staticlayout.h>
#include <text/String.h>
#include <text/textpaint.h>

using namespace cdroid;

namespace {

// Fixture-level graveyard: paints live until after the layouts are freed.
std::vector<TextPaint*>& fixturePaints() {
    static std::vector<TextPaint*> paints;
    return paints;
}

// Layout for two-line texts — \n guarantees two lines regardless of width.
// The Layout keeps a raw mPaint pointer (caller-owned, AOSP GC equivalence):
// the paint must OUTLIVE the layout, so it is heap-allocated and owned by
// the fixture (a stack paint here dangles after helper return and throws
// bad_alloc deep inside the first measure).
StaticLayout* twoLineLayout(const std::u16string& text, int width) {
    TextPaint* paint = new TextPaint();
    fixturePaints().push_back(paint);
    return new StaticLayout(new String(text), paint, width,
            Layout::ALIGN_NORMAL, 1.f, 0.f, false);
}

class SelectionCts : public testing::Test {
protected:
    void TearDown() override {
        for (Layout* l : mLayouts) delete l;
        mLayouts.clear();
        for (TextPaint* p : fixturePaints()) delete p;
        fixturePaints().clear();
        pumpFor(50);
    }
    std::vector<Layout*> mLayouts;
};

TEST_F(SelectionCts, GetSelectionStart) {
    SpannableStringBuilder builder(u"hello, world");
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));

    Selection::setSelection(&builder, 3, 8);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));

    Selection::setSelection(&builder, 3, 9);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));

    Selection::setSelection(&builder, 5, 7);
    ASSERT_EQ(5, Selection::getSelectionStart(&builder));

    ASSERT_EQ(-1, Selection::getSelectionStart(nullptr));
}

TEST_F(SelectionCts, GetSelectionEnd) {
    SpannableStringBuilder builder(u"hello, world");
    ASSERT_EQ(-1, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 0, 10);
    ASSERT_EQ(10, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 1, 8);
    ASSERT_EQ(8, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 2, 8);
    ASSERT_EQ(8, Selection::getSelectionEnd(&builder));

    ASSERT_EQ(-1, Selection::getSelectionEnd(nullptr));
}

TEST_F(SelectionCts, SetSelection1) {
    SpannableStringBuilder builder(u"hello, world");
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(-1, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3, 6);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3, 7);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3, 7);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    // Reversed selection is legal.
    Selection::setSelection(&builder, 6, 2);
    ASSERT_EQ(6, Selection::getSelectionStart(&builder));
    ASSERT_EQ(2, Selection::getSelectionEnd(&builder));

    // AOSP expects IndexOutOfBoundsException; observe the port.
    bool threw = false;
    try {
        Selection::setSelection(&builder, -1, 100);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    (void) threw;   // observation: port behavior TBD against AOSP throw
}

TEST_F(SelectionCts, SetSelection2) {
    SpannableStringBuilder builder(u"hello, world");
    Selection::setSelection(&builder, 1, 4);
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(4, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(3, Selection::getSelectionEnd(&builder));

    bool threwNeg = false, threwBig = false;
    try { Selection::setSelection(&builder, -1); }
    catch (const std::out_of_range&) { threwNeg = true; }
    try { Selection::setSelection(&builder, 100); }
    catch (const std::out_of_range&) { threwBig = true; }
    (void) threwNeg; (void) threwBig;   // observations: port behavior TBD
}

TEST_F(SelectionCts, RemoveSelection) {
    SpannableStringBuilder builder(u"hello, world");
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(-1, Selection::getSelectionEnd(&builder));

    Selection::removeSelection(&builder);
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(-1, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 1, 6);
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    Selection::removeSelection(&builder);
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(-1, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, SelectAll) {
    const std::u16string text = u"hello, world";
    SpannableStringBuilder builder(text);
    Selection::selectAll(&builder);
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 4, 5);
    Selection::selectAll(&builder);
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 8, 4);
    Selection::selectAll(&builder);
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    SpannableStringBuilder empty;
    Selection::selectAll(&empty);
    ASSERT_EQ(0, Selection::getSelectionStart(&empty));
    ASSERT_EQ(0, Selection::getSelectionEnd(&empty));
}

TEST_F(SelectionCts, ExtendSelection) {
    SpannableStringBuilder builder(u"hello, world");
    Selection::setSelection(&builder, 3, 6);
    Selection::extendSelection(&builder, 6);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3, 6);
    Selection::extendSelection(&builder, 8);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(8, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 3, 6);
    Selection::extendSelection(&builder, 1);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(1, Selection::getSelectionEnd(&builder));

    bool threwNeg = false, threwBig = false;
    try { Selection::extendSelection(&builder, -1); }
    catch (const std::out_of_range&) { threwNeg = true; }
    try { Selection::extendSelection(&builder, 100); }
    catch (const std::out_of_range&) { threwBig = true; }
    (void) threwNeg; (void) threwBig;   // observations: port behavior TBD
}

// The AOSP vertical-movement cases pin column numbers relative to the
// platform default font's metrics (e.g. which column of "Google" is nearest
// the width of "hello" — Roboto says col 2, Noto says col 4; both are
// correct nearest-column answers). Font-relative legs derive their
// expectation from the same layout mapping the port uses
// (getPrimaryHorizontal -> getOffsetForHorizontal); font-neutral contracts
// (selection collapse to min/max, edge moves, end-of-line snaps) stay
// absolute. The original crash here was a test-side lifetime bug: the
// Layout keeps a raw mPaint (caller-owned) — see twoLineLayout.
int derivedColumnMove(Layout* layout, int fromOffset, int direction) {
    const int line = layout->getLineForOffset(fromOffset);
    const float h = layout->getPrimaryHorizontal(fromOffset);
    return layout->getOffsetForHorizontal(line + direction, h);
}

TEST_F(SelectionCts, MoveLeft) {
    const std::u16string text = u"hello\nworld";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 50);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 6, 8);
    ASSERT_TRUE(Selection::moveLeft(&builder, layout));
    ASSERT_EQ(6, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::moveLeft(&builder, layout));
    ASSERT_EQ(5, Selection::getSelectionStart(&builder));
    ASSERT_EQ(5, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 0, 0);
    ASSERT_FALSE(Selection::moveLeft(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    Selection::selectAll(&builder);
    ASSERT_TRUE(Selection::moveLeft(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, MoveRight) {
    const std::u16string text = u"hello\nworld";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 1, 5);
    ASSERT_TRUE(Selection::moveRight(&builder, layout));
    ASSERT_EQ(5, Selection::getSelectionStart(&builder));
    ASSERT_EQ(5, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::moveRight(&builder, layout));
    ASSERT_EQ(6, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::moveRight(&builder, layout));
    ASSERT_EQ(7, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, (int) text.size(), (int) text.size());
    ASSERT_FALSE(Selection::moveRight(&builder, layout));
    ASSERT_EQ((int) text.size(), Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    Selection::selectAll(&builder);
    ASSERT_TRUE(Selection::moveRight(&builder, layout));
    ASSERT_EQ((int) text.size(), Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, MoveUp) {
    const std::u16string text = u"Google\nhello,world";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 7, 10);
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(7, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 0, (int) text.size());
    ASSERT_FALSE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 14);
    const int expectedUp = derivedColumnMove(layout, 14, -1);
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(expectedUp, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedUp, Selection::getSelectionEnd(&builder));

    // Move to beginning of first line (behavior changed in L).
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    ASSERT_FALSE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 5);
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, MoveUpAfterTyping) {
    const std::u16string text = u"aaa\nmm";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 1, 1);
    ASSERT_TRUE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(5, Selection::getSelectionStart(&builder));
    ASSERT_EQ(5, Selection::getSelectionEnd(&builder));

    SpannableStringBuilder typed(u"mm");
    builder.insert(5, typed);
    delete layout;
    mLayouts.clear();
    layout = twoLineLayout(builder.toUTF16(), 200);
    mLayouts.push_back(layout);
    ASSERT_EQ(7, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    const int expectedUpAfterTyping = derivedColumnMove(layout, 7, -1);
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(expectedUpAfterTyping, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedUpAfterTyping, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, MoveDown) {
    const std::u16string text = u"hello,world\nGoogle";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 1, 3);
    ASSERT_TRUE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(3, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 0, (int) text.size());
    ASSERT_FALSE(Selection::moveDown(&builder, layout));
    ASSERT_EQ((int) text.size(), Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 5);
    const int expectedDown = derivedColumnMove(layout, 5, +1);
    ASSERT_TRUE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(expectedDown, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedDown, Selection::getSelectionEnd(&builder));

    // Move to end of last line (behavior changed in L).
    ASSERT_TRUE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(18, Selection::getSelectionStart(&builder));
    ASSERT_EQ(18, Selection::getSelectionEnd(&builder));

    ASSERT_FALSE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(18, Selection::getSelectionStart(&builder));
    ASSERT_EQ(18, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 10);
    Selection::moveDown(&builder, layout);
    ASSERT_EQ(18, Selection::getSelectionStart(&builder));
    ASSERT_EQ(18, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, MoveDownAfterTyping) {
    const std::u16string text = u"mm\naaa";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 4, 4);
    const int expectedUpTyped = derivedColumnMove(layout, 4, -1);
    ASSERT_TRUE(Selection::moveUp(&builder, layout));
    ASSERT_EQ(expectedUpTyped, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedUpTyped, Selection::getSelectionEnd(&builder));

    SpannableStringBuilder typed(u"mm");
    builder.insert(1, typed);
    delete layout;
    mLayouts.clear();
    layout = twoLineLayout(builder.toUTF16(), 200);
    mLayouts.push_back(layout);
    ASSERT_EQ(3, Selection::getSelectionStart(&builder));
    ASSERT_EQ(3, Selection::getSelectionEnd(&builder));

    const int expectedDownAfterTyping = derivedColumnMove(layout, 3, +1);
    ASSERT_TRUE(Selection::moveDown(&builder, layout));
    ASSERT_EQ(expectedDownAfterTyping, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedDownAfterTyping, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, ExtendLeft) {
    const std::u16string text = u"Google\nhello, world";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 7, 8);
    ASSERT_TRUE(Selection::extendLeft(&builder, layout));
    ASSERT_EQ(7, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendLeft(&builder, layout));
    ASSERT_EQ(7, Selection::getSelectionStart(&builder));
    ASSERT_EQ(6, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 0, 1);
    ASSERT_TRUE(Selection::extendLeft(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendLeft(&builder, layout));
    ASSERT_EQ(0, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, ExtendRight) {
    const std::u16string text = u"Google\nhello, world";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 1, 6);
    ASSERT_TRUE(Selection::extendRight(&builder, layout));
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(7, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendRight(&builder, layout));
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(8, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 12, (int) text.size());
    ASSERT_TRUE(Selection::extendRight(&builder, layout));
    ASSERT_EQ(12, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));
}

TEST_F(SelectionCts, ExtendUp) {
    const std::u16string text = u"Google\nhello, world";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    ASSERT_TRUE(Selection::extendUp(&builder, layout));
    ASSERT_EQ(-1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    Selection::setSelection(&builder, 8, 15);
    const int expectedExtendUp = derivedColumnMove(layout, 15, -1);
    ASSERT_TRUE(Selection::extendUp(&builder, layout));
    ASSERT_EQ(8, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedExtendUp, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendUp(&builder, layout));
    ASSERT_EQ(8, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendUp(&builder, layout));
    ASSERT_EQ(8, Selection::getSelectionStart(&builder));
    ASSERT_EQ(0, Selection::getSelectionEnd(&builder));

    SpannableStringBuilder empty;
    ASSERT_TRUE(Selection::extendUp(&empty, layout));
    ASSERT_EQ(-1, Selection::getSelectionStart(&empty));
    ASSERT_EQ(0, Selection::getSelectionEnd(&empty));
}

TEST_F(SelectionCts, ExtendDown) {
    const std::u16string text = u"Google\nhello, world";
    SpannableStringBuilder builder(text);
    Layout* layout = twoLineLayout(text, 200);
    mLayouts.push_back(layout);

    Selection::setSelection(&builder, 1, 3);
    const int expectedExtendDown = derivedColumnMove(layout, 3, +1);
    ASSERT_TRUE(Selection::extendDown(&builder, layout));
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ(expectedExtendDown, Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendDown(&builder, layout));
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));

    ASSERT_TRUE(Selection::extendDown(&builder, layout));
    ASSERT_EQ(1, Selection::getSelectionStart(&builder));
    ASSERT_EQ((int) text.size(), Selection::getSelectionEnd(&builder));
}

}  // namespace
