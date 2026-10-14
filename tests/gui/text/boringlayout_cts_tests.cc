// Port of AOSP CTS BoringLayoutTest (android-12) — the single-line fast
// path: constructor forms, spacing scale math, line/precondition contract,
// replaceOrMake identity, alignment math, padding semantics, and the
// isBoring classifier.
//
// The Mockito ellipsize-callback verification (draw-side) is not ported; the
// ellipsized(start, end) bookkeeping IS asserted in Preconditions.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/boringlayout.h>
#include <text/String.h>
#include <text/textpaint.h>

using namespace cdroid;

namespace {

constexpr float SPACING_MULT = 1.0f;
constexpr float SPACING_ADD = 0.0f;
constexpr int DEFAULT_OUTER_WIDTH = 100;
constexpr int METRICS_TOP = 10;
constexpr int METRICS_ASCENT = 20;
constexpr int METRICS_DESCENT = 40;
constexpr int METRICS_BOTTOM = 50;
constexpr int METRICS_WIDTH = 50;
constexpr int METRICS_LEADING = 50;

BoringLayout::Metrics makeMetrics() {
    BoringLayout::Metrics m;
    m.top = METRICS_TOP;
    m.ascent = METRICS_ASCENT;
    m.descent = METRICS_DESCENT;
    m.bottom = METRICS_BOTTOM;
    m.width = METRICS_WIDTH;
    m.leading = METRICS_LEADING;
    return m;
}

class BoringLayoutCts : public testing::Test {
protected:
    TextPaint mPaint;
    BoringLayout::Metrics mMetrics{makeMetrics()};
    std::u16string mText = u"default";

    BoringLayout* make() {
        return new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
                Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, true);
    }

    BoringLayout* makeScaled(float mult, float add) {
        return new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
                Layout::ALIGN_CENTER, mult, add, mMetrics, true);
    }

    BoringLayout* makeAlign(Layout::Alignment align) {
        return new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
                align, SPACING_MULT, SPACING_ADD, mMetrics, true);
    }

    void TearDown() override { pumpFor(50); }
};

TEST_F(BoringLayoutCts, Constructors) {
    BoringLayout* a = new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, true);
    BoringLayout* b = new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, true,
            TextUtils::TruncateAt::START, DEFAULT_OUTER_WIDTH);
    delete a;
    delete b;
}

#define verifyMultAddScale(spacingMult, spacingAdd) \
    do { \
        const int height_ = METRICS_BOTTOM - METRICS_TOP; \
        BoringLayout* layout_ = makeScaled(spacingMult, spacingAdd); \
        ASSERT_EQ(height_, layout_->getHeight()); \
        ASSERT_EQ(height_ + METRICS_TOP, layout_->getLineDescent(0)); \
        delete layout_; \
    } while (0)

TEST_F(BoringLayoutCts, Scale) {
    verifyMultAddScale(1.0f, 0.0f);
    // line spacing multiplier
    verifyMultAddScale(2.0f, 0.0f);
    verifyMultAddScale(0.5f, 0.0f);
    // line spacing add
    verifyMultAddScale(1.0f, 1.5f);
    verifyMultAddScale(1.0f, -1.6f);
    verifyMultAddScale(1.0f, 1.4f);
    verifyMultAddScale(1.0f, -1.4f);
    verifyMultAddScale(1.0f, 3.0f);
    verifyMultAddScale(1.0f, -3.0f);
}

TEST_F(BoringLayoutCts, Preconditions) {
    BoringLayout* layout = make();
    ASSERT_EQ(1, layout->getLineCount());
    ASSERT_EQ(0, layout->getLineTop(0));
    ASSERT_EQ(layout->getHeight(), layout->getLineTop(1));
    ASSERT_EQ(layout->getHeight(), layout->getLineTop(10));
    ASSERT_EQ(0, layout->getLineStart(0));
    ASSERT_EQ((int) mText.size(), layout->getLineStart(1));
    ASSERT_EQ((int) mText.size(), layout->getLineStart(10));
    ASSERT_EQ(Layout::DIR_LEFT_TO_RIGHT, layout->getParagraphDirection(0));
    ASSERT_FALSE(layout->getLineContainsTab(0));
    ASSERT_FLOAT_EQ((float) METRICS_WIDTH, layout->getLineMax(0));
    ASSERT_EQ(0, layout->getEllipsisCount(0));
    layout->ellipsized(0, 1);
    ASSERT_EQ(1, layout->getEllipsisCount(0));
    layout->ellipsized(1, 2);
    ASSERT_EQ(1, layout->getEllipsisStart(0));
    delete layout;
}

TEST_F(BoringLayoutCts, ReplaceOrMake) {
    BoringLayout* layout = make();
    const std::u16string source = u"This is a SpannableString.";
    String src(source);
    BoringLayout* r1 = layout->replaceOrMake(&src, &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, true);
    ASSERT_EQ(layout, r1);

    BoringLayout* r2 = layout->replaceOrMake(&src, &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, true,
            TextUtils::TruncateAt::START, 100);
    ASSERT_EQ(layout, r2);
    ASSERT_EQ(100, layout->getEllipsizedWidth());
    delete layout;
}

TEST_F(BoringLayoutCts, Alignment) {
    BoringLayout* layout = makeAlign(Layout::ALIGN_NORMAL);
    ASSERT_FLOAT_EQ(0.0f, layout->getLineLeft(0));
    ASSERT_FLOAT_EQ((float) METRICS_WIDTH, layout->getLineRight(0));
    delete layout;

    layout = makeAlign(Layout::ALIGN_CENTER);
    ASSERT_FLOAT_EQ((DEFAULT_OUTER_WIDTH - METRICS_WIDTH) / 2.f, layout->getLineLeft(0));
    ASSERT_FLOAT_EQ((DEFAULT_OUTER_WIDTH + METRICS_WIDTH) / 2.f, layout->getLineRight(0));
    delete layout;

    layout = makeAlign(Layout::ALIGN_OPPOSITE);
    ASSERT_FLOAT_EQ((float) (DEFAULT_OUTER_WIDTH - METRICS_WIDTH), layout->getLineLeft(0));
    ASSERT_FLOAT_EQ((float) DEFAULT_OUTER_WIDTH, layout->getLineRight(0));
    delete layout;
}

TEST_F(BoringLayoutCts, GetLineDescentWithIncludePadding) {
    BoringLayout* layout = make();
    const int height = METRICS_BOTTOM - METRICS_TOP;
    ASSERT_EQ(height + METRICS_TOP, layout->getLineDescent(0));
    delete layout;
}

TEST_F(BoringLayoutCts, GetLineDescentWithoutIncludePadding) {
    BoringLayout* layout = new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, false);
    const int height = METRICS_DESCENT - METRICS_ASCENT;
    ASSERT_EQ(height + METRICS_ASCENT, layout->getLineDescent(0));
    delete layout;
}

TEST_F(BoringLayoutCts, IncludePadding) {
    BoringLayout* layout = make();
    ASSERT_EQ(METRICS_TOP - METRICS_ASCENT, layout->getTopPadding());
    ASSERT_EQ(METRICS_BOTTOM - METRICS_DESCENT, layout->getBottomPadding());
    ASSERT_EQ(METRICS_BOTTOM - METRICS_TOP, layout->getHeight());
    delete layout;

    layout = new BoringLayout(new String(mText), &mPaint, DEFAULT_OUTER_WIDTH,
            Layout::ALIGN_CENTER, SPACING_MULT, SPACING_ADD, mMetrics, false);
    ASSERT_EQ(0, layout->getTopPadding());
    ASSERT_EQ(0, layout->getBottomPadding());
    ASSERT_EQ(METRICS_DESCENT - METRICS_ASCENT, layout->getHeight());
    delete layout;
}

TEST_F(BoringLayoutCts, IsBoringString) {
    TextPaint paint;
    String hello(u"hello android");
    ASSERT_NE(nullptr, BoringLayout::isBoring(&hello, &paint));

    BoringLayout::Metrics metrics;
    metrics.width = 100;
    ASSERT_NE(nullptr, BoringLayout::isBoring(&hello, &paint, &metrics));

    // RTL, tab and multi-line text are NOT boring.
    String rtl(std::u16string({0x0590, u' ', 0x0591}));
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&rtl, &paint));
    String tab(u"hello \t android");
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&tab, &paint));
    String nl(u"hello \n android");
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&nl, &paint));
    String nl3(u"hello \n\n\n android");
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&nl3, &paint));
    String nlWrap(std::u16string(u"\nhello \n android\n"));
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&nlWrap, &paint));
    String tail(u"hello android\n\n\n");
    ASSERT_EQ(nullptr, BoringLayout::isBoring(&tail, &paint));
}

TEST_F(BoringLayoutCts, IsBoringForEmptyString) {
    TextPaint paint;
    String empty(u"");
    // The empty string IS boring.
    ASSERT_NE(nullptr, BoringLayout::isBoring(&empty, &paint));
}

}  // namespace
