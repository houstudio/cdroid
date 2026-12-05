// Port of AOSP CTS StaticLayoutLineBreakingTest (android-12) — the line-
// breaking matrix against the CTS metric font (per-glyph em widths: C=100,
// L=50, X=10, '.'/space=10, V=5, I=1, _=0, U+10331 surrogate pair=10; 1em
// == 1px at textSize 1).
//
// Not ported: the three span cases (AOSP itself runs them as no-ops —
// SPAN_TESTS_SUPPORTED=false).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/staticlayout.h>
#include <text/String.h>
#include <text/textpaint.h>
#include <core/typeface.h>

using namespace cdroid;

namespace {

constexpr int WIDTH = 100;
const char16_t SURR_FIRST = 0xD800;
const char16_t SURR_SECOND = 0xDF31;

TextPaint* textPaint() {
    static TextPaint* paint = [] {
        auto* p = new TextPaint();
        p->setTypeface(Typeface::createFromAsset(
                "font/StaticLayoutLineBreakingTestFont.ttf"));
        p->setTextSize(1.0f);   // 1em == 1px
        return p;
    }();
    return paint;
}

StaticLayout* buildLayout(const std::u16string& source, int width, int breakStrategy) {
    String* text = new String(source);
    StaticLayout::Builder* b = StaticLayout::Builder::obtain(
            text, 0, text->length(), textPaint(), width);
    b->setAlignment(Layout::ALIGN_NORMAL);
    b->setLineSpacing(0.f, 1.f);
    b->setIncludePad(false);
    b->setBreakStrategy(breakStrategy);
    return b->build();
}

StaticLayout* buildMaxLines(const std::u16string& source, int maxLines) {
    String* text = new String(source);
    StaticLayout::Builder* b = StaticLayout::Builder::obtain(
            text, 0, text->length(), textPaint(), WIDTH);
    b->setAlignment(Layout::ALIGN_NORMAL);
    b->setIncludePad(false);
    b->setMaxLines(maxLines);
    return b->build();
}

// AOSP layout(): both break strategies must produce exactly these breaks.
void checkLayout(const std::u16string& source, const std::vector<int>& breaks, int width) {
    const int breakStrategies[] = {Layout::BREAK_STRATEGY_SIMPLE,
                                   Layout::BREAK_STRATEGY_HIGH_QUALITY};
    for (int strategy : breakStrategies) {
        StaticLayout* layout = buildLayout(source, width, strategy);
        const int lineCount = (int) breaks.size() + 1;
        ASSERT_EQ(lineCount, layout->getLineCount())
                << "line count " << std::u16string(source).size() << " strategy " << strategy;
        for (int line = 0; line < lineCount; line++) {
            const int lineStart = layout->getLineStart(line);
            const int lineEnd = layout->getLineEnd(line);
            if (line == 0) {
                ASSERT_EQ(0, lineStart);
            } else {
                ASSERT_EQ(breaks[line - 1], lineStart) << "line " << line;
            }
            if (line == lineCount - 1) {
                ASSERT_EQ((int) source.size(), lineEnd);
            } else {
                ASSERT_EQ(breaks[line], lineEnd) << "line " << line;
            }
        }
        delete layout;
    }
}

void checkLayout(const std::u16string& source, const std::vector<int>& breaks) {
    checkLayout(source, breaks, WIDTH);
}

class LineBreakingCts : public testing::Test {
protected:
    void SetUp() override { textPaint(); }
    void TearDown() override { pumpFor(50); }
};

TEST_F(LineBreakingCts, NoLineBreak) {
    checkLayout(u"", {});
    checkLayout(u"I", {});
    checkLayout(u"V", {});
    checkLayout(u"X", {});
    checkLayout(u"L", {});
    checkLayout(u"I VILI", {});
    checkLayout(u"XXXX", {});
    checkLayout(u"LXXXX", {});
    checkLayout(u"C", {});
    checkLayout(u"LL", {});
    checkLayout(u"L XXXX", {});
    checkLayout(u"XXXXXXXXXX", {});
    checkLayout(u"XXX XXXXXX", {});
    checkLayout(u"XXX XXXX X", {});
    checkLayout(u"XXX XXXXX ", {});
    checkLayout(u" XXXXXXXX ", {});
    checkLayout(u"  XX  XXX ", {});
    checkLayout(u"  XX  XXX  ", {});
    checkLayout(u"XX XXX XXX ", {});
    checkLayout(u"XX XXX XXX     ", {});
    checkLayout(u"XXXXXXXXXX     ", {});
}

TEST_F(LineBreakingCts, OneLineBreak) {
    checkLayout(u"XX XXX XXXX", {7});
    checkLayout(u"XX XXXX XXX", {8});
    checkLayout(u"XX XXXXX XX", {9});
    checkLayout(u"XX XXXXXX X", {10});
    checkLayout(u"XXXXXXXXXXX", {10});
    checkLayout(u"XXXXXXXXX X", {10});
    checkLayout(u"XXXXXXXX XX", {9});
    checkLayout(u"XXXXXXX XXX", {8});
    checkLayout(u"XXXXXX XXXX", {7});
    checkLayout(u"LL LL", {3});
    checkLayout(u"LLLL", {2});
    checkLayout(u"C C", {2});
    checkLayout(u"CC", {1});
}

TEST_F(LineBreakingCts, SpaceAtBreak) {
    checkLayout(u"XXXX XXXXX X", {11});
    checkLayout(u"XXXXXXXXXX X", {11});
    checkLayout(u"XXXXXXXXXV X", {11});
    checkLayout(u"C X", {2});
}

TEST_F(LineBreakingCts, MultipleSpacesAtBreak) {
    checkLayout(u"LXX XXXX", {4});
    checkLayout(u"LXX  XXXX", {5});
    checkLayout(u"LXX   XXXX", {6});
    checkLayout(u"LXX    XXXX", {7});
    checkLayout(u"LXX     XXXX", {8});
}

TEST_F(LineBreakingCts, ZeroWidthCharacters) {
    checkLayout(u"X_X_X_X_X_X_X_X_X_X", {});
    checkLayout(u"___X_X_X_X_X_X_X_X_X_X___", {});
    checkLayout(u"C_X", {2});
    checkLayout(u"C__X", {3});
}

TEST_F(LineBreakingCts, WithSurrogate) {
    checkLayout(std::u16string(u"LX") + SURR_FIRST + SURR_SECOND, {});
    checkLayout(std::u16string(u"LXXXX") + SURR_FIRST + SURR_SECOND, {});
    // 91px + 10px pair: break after the pair, never inside it.
    checkLayout(std::u16string(u"LXXXXI") + SURR_FIRST + SURR_SECOND, {6});
    // Invalid trailing surrogate is replaced (7px): break after it.
    checkLayout(std::u16string(u"LXXXXI") + SURR_SECOND + SURR_FIRST, {7});
    checkLayout(std::u16string(u"C") + SURR_FIRST + SURR_SECOND, {1});
}

TEST_F(LineBreakingCts, NarrowWidth) {
    const int widths[] = {0, 4, 10};
    const std::u16string texts[] = {u"", u"X", u" ", u"XX", u" X", u"XXX"};
    for (const auto& text : texts) {
        // 15 fits exactly one character.
        const std::vector<int> breaks = [&] {
            StaticLayout* l = buildLayout(text, 15, Layout::BREAK_STRATEGY_SIMPLE);
            std::vector<int> b;
            for (int line = 0; line < l->getLineCount() - 1; line++) b.push_back(l->getLineEnd(line));
            delete l;
            return b;
        }();
        for (int width : widths) {
            checkLayout(text, breaks, width);
        }
    }
}

TEST_F(LineBreakingCts, NarrowWidthZeroWidth) {
    const int widths[] = {1, 4};
    for (int width : widths) {
        checkLayout(u"X.", {1}, width);
        checkLayout(u"X__", {}, width);
        checkLayout(u"X__X", {3}, width);
        checkLayout(u"X__X_", {3}, width);
        checkLayout(u"_", {}, width);
        checkLayout(u"__", {}, width);
        // AOSP documents (_X etc.) as known-unreasonable; left out here too.
    }
}

TEST_F(LineBreakingCts, MaxLines) {
    struct Case { std::u16string text; std::vector<int> breaks; int maxLines; };
    const Case cases[] = {
        {u"C", {}, 1},
        {u"C C", {2}, 1},
        {u"C C", {2}, 2},
        {u"CC", {1}, 1},
        {u"CC", {1}, 2},
    };
    for (const Case& c : cases) {
        StaticLayout* layout = buildMaxLines(c.text, c.maxLines);
        const int lineCount = layout->getLineCount();
        for (int line = 0; line < lineCount; line++) {
            if (line == 0) {
                ASSERT_EQ(0, layout->getLineStart(line));
            } else {
                ASSERT_EQ(c.breaks[line - 1], layout->getLineStart(line));
            }
            if (line == lineCount - 1 && line != (int) c.breaks.size() - 1) {
                ASSERT_EQ((int) c.text.size(), layout->getLineEnd(line));
            } else {
                ASSERT_EQ(c.breaks[line], layout->getLineEnd(line));
            }
        }
        delete layout;
    }
}

// b/114454225: ellipsized narrow layout must not fault.
TEST_F(LineBreakingCts, DoesNotAccessInvalidIndex) {
    const std::u16string str = u"IIIII\nIIIII\nIIIII\n";
    String* text = new String(str);
    StaticLayout::Builder* b = StaticLayout::Builder::obtain(
            text, 0, text->length(), textPaint(), 4);
    b->setEllipsize(TextUtils::TruncateAt::END);
    b->setEllipsizedWidth(4);
    StaticLayout* layout = b->build();
    delete layout;
    SUCCEED();
}

}  // namespace
