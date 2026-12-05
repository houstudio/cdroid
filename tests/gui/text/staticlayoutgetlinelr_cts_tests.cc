// Port of AOSP CTS StaticLayoutGetLineLeftRightTest (android-12) — the
// alignment/leading-margin/text-direction matrix over getLineLeft and
// getLineRight: 4 margins x 4 alignments (null -> center) x 2 directions,
// each layout wrapped to ~10 lines.
//
// Adaptations:
//  - The @Parameterized matrix becomes an in-test loop; every combination
//    reports its (margin, align, dir) tag on failure.
//  - LeadingMarginSpan.Standard is not ported; a fixed-margin subclass
//    carries the same contract for layout purposes.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/staticlayout.h>
#include <text/spannablestring.h>
#include <text/textpaint.h>
#include <text/textdirectionheuristics.h>
#include <text/style/leadingmarginspan.h>
#include <text/String.h>

using namespace cdroid;

namespace {

constexpr int ALIGN_LEFT = 0;
constexpr int ALIGN_RIGHT = 1;
constexpr int ALIGN_CENTER = 2;

// LeadingMarginSpan.Stand-in: fixed margin on every line.
struct FixedMarginSpan : public LeadingMarginSpan {
    explicit FixedMarginSpan(int margin) : mMargin(margin) {}
    int getLeadingMargin(bool) const override { return mMargin; }
    FixedMarginSpan* clone() const override { return new FixedMarginSpan(*this); }
private:
    int mMargin;
};

const std::u16string& testString() {
    static const std::u16string* s = new std::u16string(100, u'a');
    return *s;
}

struct Combo {
    int leadingMargin;
    Layout::Alignment align;      // nullptr-case modeled by useDefault
    bool useDefault;
    const TextDirectionHeuristic* dir;
    const char* dirName;
    const char* alignName;
};

std::vector<Combo> combos() {
    const Layout::Alignment aligns[] = {
        Layout::Alignment::ALIGN_NORMAL, Layout::Alignment::ALIGN_OPPOSITE,
        Layout::Alignment::ALIGN_CENTER, Layout::Alignment::ALIGN_NORMAL /*null->center*/
    };
    const char* names[] = {"NORMAL", "OPPOSITE", "CENTER", "NULL"};
    const bool defaults[] = {false, false, false, true};
    const struct { const TextDirectionHeuristic* h; const char* n; } dirs[] = {
        {TextDirectionHeuristics::LTR, "DIR_LTR"},
        {TextDirectionHeuristics::RTL, "DIR_RTL"},
    };
    const int margins[] = {0, 17, 23, 37};

    std::vector<Combo> out;
    for (int margin : margins) {
        for (int a = 0; a < 4; a++) {
            for (auto& d : dirs) {
                out.push_back({margin, aligns[a], defaults[a], d.h, d.n, names[a]});
            }
        }
    }
    return out;
}

struct Built {
    TextPaint paint;
    String text{testString()};
    FixedMarginSpan* span = nullptr;
    StaticLayout* layout = nullptr;
    int width = 0;
    int expectedAlign = ALIGN_CENTER;
    const Combo* combo = nullptr;

    ~Built() { delete layout; }  // span owned by the SpannableString tree
};

Built build(const Combo& c) {
    Built b;
    b.combo = &c;

    if (c.leadingMargin > 0) {
        // The span is owned by the SpannableString (non-NoCopySpan) — the
        // String in `b.text` is replaced by the spanned copy which the
        // layout's CharSequence points at; keep both alive via members.
        b.span = new FixedMarginSpan(c.leadingMargin);
    }
    b.paint.setTextSize(32);
    String probe(testString());
    const int measured = (int) b.paint.measureText(&probe, 0, probe.length());
    b.width = c.leadingMargin + measured / 10;

    CharSequence* source;
    if (b.span) {
        SpannableString* ss = new SpannableString(testString());
        ss->setSpan(b.span, 0, ss->length(), Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
        source = ss;
    } else {
        source = new String(testString());
    }
    StaticLayout::Builder* builder = StaticLayout::Builder::obtain(
            source, 0, (int) testString().size(), &b.paint, b.width);
    builder->setAlignment(c.useDefault ? Layout::Alignment::ALIGN_CENTER : c.align);
    builder->setTextDirection(c.dir);
    b.layout = builder->build();

    if (c.useDefault) {
        b.expectedAlign = ALIGN_CENTER;
    } else if (c.align == Layout::Alignment::ALIGN_NORMAL) {
        b.expectedAlign = (c.dir == TextDirectionHeuristics::RTL) ? ALIGN_RIGHT : ALIGN_LEFT;
    } else if (c.align == Layout::Alignment::ALIGN_OPPOSITE) {
        b.expectedAlign = (c.dir == TextDirectionHeuristics::RTL) ? ALIGN_LEFT : ALIGN_RIGHT;
    } else {
        b.expectedAlign = ALIGN_CENTER;
    }
    return b;
}

float textWidth(const Built& b, int line) {
    const int start = b.layout->getLineStart(line);
    const int end = b.layout->getLineEnd(line);
    return b.paint.measureText(b.layout->getText(), start, end);
}

class StaticLayoutLineLR : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(StaticLayoutLineLR, GetLineLeft) {
    for (const Combo& c : combos()) {
        Built b = build(c);
        const int lineCount = b.layout->getLineCount();
        for (int line = 0; line < lineCount; ++line) {
            const float tw = textWidth(b, line);
            float expectedLeft;
            if (b.expectedAlign == ALIGN_LEFT) {
                expectedLeft = 0.0f;
            } else if (b.expectedAlign == ALIGN_RIGHT) {
                expectedLeft = b.width - tw - c.leadingMargin;
            } else if (c.dir == TextDirectionHeuristics::RTL) {
                expectedLeft = std::floor((b.width - c.leadingMargin - tw) / 2);
            } else {
                expectedLeft = std::floor(c.leadingMargin + (b.width - c.leadingMargin - tw) / 2);
            }
            EXPECT_FLOAT_EQ(expectedLeft, b.layout->getLineLeft(line))
                    << "margin " << c.leadingMargin << " align " << c.alignName
                    << " dir " << c.dirName << " line " << line;
        }
    }
}

TEST_F(StaticLayoutLineLR, GetLineRight) {
    for (const Combo& c : combos()) {
        Built b = build(c);
        const int lineCount = b.layout->getLineCount();
        for (int line = 0; line < lineCount; ++line) {
            const float tw = textWidth(b, line);
            float expectedRight;
            if (b.expectedAlign == ALIGN_LEFT) {
                expectedRight = c.leadingMargin + tw;
            } else if (b.expectedAlign == ALIGN_RIGHT) {
                expectedRight = (float) b.width;
            } else if (c.dir == TextDirectionHeuristics::RTL) {
                expectedRight = std::ceil(b.width - c.leadingMargin
                        - (b.width - c.leadingMargin - tw) / 2);
            } else {
                expectedRight = std::ceil(b.width - (b.width - c.leadingMargin - tw) / 2);
            }
            EXPECT_FLOAT_EQ(expectedRight, b.layout->getLineRight(line))
                    << "margin " << c.leadingMargin << " align " << c.alignName
                    << " dir " << c.dirName << " line " << line;
        }
    }
}

}  // namespace
