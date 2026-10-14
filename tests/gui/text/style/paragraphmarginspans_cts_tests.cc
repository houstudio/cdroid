// Port of AOSP CTS TabStopSpan_StandardTest + LineBackgroundSpan_StandardTest
// + LineHeightSpan_StandardTest + LeadingMarginSpan_StandardTest (android-16)
// — the four Standard paragraph spans.
//
// Parcel surface: the port's spans carry no writeToParcel/parcel-ctor/
// getSpanTypeId/describeContents (ParcelableSpan has no parcel metadata and
// Parcel::readParcelable is a write-marker stub); those CTS cases are kept
// as named GTEST_SKIP stubs for the audit trail.
//
// LineBackgroundSpan drawBackground: AOSP verifies the drawRect call via a
// mocked Canvas; no mock layer here — a real ImageSurface canvas renders the
// fill and the pixels inside/outside the rect are asserted instead (the
// CTS color 0x04CB2F is given an alpha byte so the fill is observable).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/canvas.h>
#include <text/paint.h>
#include <text/style/tabstopspan.h>
#include <text/style/linebackgroundspan.h>
#include <text/style/lineheightspan.h>
#include <text/style/leadingmarginspan.h>
#include <text/spannablestring.h>
#include <text/html.h>

using namespace cdroid;

namespace {

// ---- TabStopSpan.Standard ----

// Port of testConstructor.
TEST(ParagraphMarginSpansCts, TabStopStandardConstructor) {
    TabStopSpan::Standard a(3);
    TabStopSpan::Standard b(-3);
    (void) a; (void) b;
}

// Port of testGetTabStop.
TEST(ParagraphMarginSpansCts, TabStopStandardGetTabStop) {
    TabStopSpan::Standard standard(3);
    ASSERT_EQ(3, standard.getTabStop());

    TabStopSpan::Standard negative(-4);
    ASSERT_EQ(-4, negative.getTabStop());
}

// ---- LineBackgroundSpan.Standard ----

static const int LINE_BACKGROUND_COLOR = 0xFF04CB2F;  // AOSP 0x04CB2F + alpha

// Port of testGetColor.
TEST(ParagraphMarginSpansCts, LineBackgroundStandardGetColor) {
    LineBackgroundSpan::Standard span(LINE_BACKGROUND_COLOR);
    ASSERT_EQ(LINE_BACKGROUND_COLOR, span.getColor());
}

// Port of testWriteToParcel (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, LineBackgroundStandardWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// Port of testDrawBackground (mockito drawRect verification -> pixel check).
TEST(ParagraphMarginSpansCts, LineBackgroundStandardDrawBackground) {
    LineBackgroundSpan::Standard span(LINE_BACKGROUND_COLOR);

    const int left = 10, right = 200, top = 20, bottom = 50;
    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 256, 256);
    Canvas canvas(surface);
    Paint paint;
    String text("this is the test text!");

    span.drawBackground(canvas, paint, left, right, top, /*baseline*/ 40, bottom,
                        &text, 0, text.length(), 0);
    surface->flush();

    auto pixelAt = [&surface](int x, int y) -> uint32_t {
        const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
        return *(const uint32_t*) (row + (size_t) x * 4);
    };
    // Inside the rect: the span color; outside (left of it): untouched.
    ASSERT_EQ((uint32_t) LINE_BACKGROUND_COLOR, pixelAt(left + 2, top + 2));
    ASSERT_EQ((uint32_t) LINE_BACKGROUND_COLOR, pixelAt(right - 2, bottom - 2));
    ASSERT_EQ(0u, pixelAt(left - 2, top + 2));
}

// ---- LineHeightSpan.Standard ----

// Port of testHeightPositive.
TEST(ParagraphMarginSpansCts, LineHeightStandardHeightPositive) {
    // Shouldn't be any exception.
    LineHeightSpan::Standard span(100);
    (void) span;
}

// Port of testHeightZero.
TEST(ParagraphMarginSpansCts, LineHeightStandardHeightZero) {
    ASSERT_THROW(LineHeightSpan::Standard span(0), std::invalid_argument);
}

// Port of testHeightNegative.
TEST(ParagraphMarginSpansCts, LineHeightStandardHeightNegative) {
    ASSERT_THROW(LineHeightSpan::Standard span(-1), std::invalid_argument);
}

// Port of testChooseLineHeight.
TEST(ParagraphMarginSpansCts, LineHeightStandardChooseLineHeight) {
    const int expectHeight = 50;
    LineHeightSpan::Standard span(expectHeight);
    Paint::FontMetricsInt fm{0, 0, 0, 0, 0};

    fm.ascent = -20;
    fm.bottom = 20;
    span.chooseHeight(nullptr, 0, 9, 0, fm.descent - fm.ascent, fm);
    ASSERT_EQ(expectHeight, fm.descent - fm.ascent);

    fm.ascent = -50;
    fm.descent = 30;
    span.chooseHeight(nullptr, 0, 9, 0, fm.descent - fm.ascent, fm);
    ASSERT_EQ(expectHeight, fm.descent - fm.ascent);
}

// Port of testChooseLineHeightWithNegativeOriginHeight.
TEST(ParagraphMarginSpansCts, LineHeightStandardChooseLineHeightWithNegativeOriginHeight) {
    // Nothing changes when origin height is negative
    const int ascent = 30;
    const int descent = -10;
    LineHeightSpan::Standard span(50);
    Paint::FontMetricsInt fm{0, 0, 0, 0, 0};

    fm.ascent = ascent;
    fm.descent = descent;
    span.chooseHeight(nullptr, 0, 9, 0, fm.descent - fm.ascent, fm);
    ASSERT_EQ(ascent, fm.ascent);
    ASSERT_EQ(descent, fm.descent);
}

// Port of testGetHeight.
TEST(ParagraphMarginSpansCts, LineHeightStandardGetHeight) {
    const int height = 23;
    LineHeightSpan::Standard span(height);
    ASSERT_EQ(height, span.getHeight());
}

// Port of testWriteToParcel (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, LineHeightStandardWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// ---- LeadingMarginSpan.Standard ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block
// is covered by the skipped WriteToParcel case below).
TEST(ParagraphMarginSpansCts, LeadingMarginStandardConstructor) {
    LeadingMarginSpan::Standard a(1, 2);
    LeadingMarginSpan::Standard b(3);
    LeadingMarginSpan::Standard c(-1, -2);
    LeadingMarginSpan::Standard d(-3);
    (void) a; (void) b; (void) c; (void) d;
}

// Port of testGetLeadingMargin.
TEST(ParagraphMarginSpansCts, LeadingMarginStandardGetLeadingMargin) {
    const int first = 4;
    const int rest = 5;

    LeadingMarginSpan::Standard standard(first, rest);
    ASSERT_EQ(first, standard.getLeadingMargin(true));
    ASSERT_EQ(rest, standard.getLeadingMargin(false));

    LeadingMarginSpan::Standard negative(-1);
    ASSERT_EQ(-1, negative.getLeadingMargin(true));
    ASSERT_EQ(-1, negative.getLeadingMargin(false));
}

// Port of testDrawLeadingMargin (smoke; Standard has no override — the base
// hook is a no-op. AOSP passes null canvas/paint; the port takes references,
// so real ones are passed).
TEST(ParagraphMarginSpansCts, LeadingMarginStandardDrawLeadingMargin) {
    LeadingMarginSpan::Standard standard(10);
    Canvas canvas(8, 8);
    Paint paint;
    standard.drawLeadingMargin(canvas, paint, 0, 0, 0, 0, 0,
                               nullptr, 0, 0, false, nullptr);
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, LeadingMarginStandardDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

TEST(ParagraphMarginSpansCts, LeadingMarginStandardGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

TEST(ParagraphMarginSpansCts, LeadingMarginStandardWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// Review follow-up [4]: the four new Standard clone() overrides are the same
// load-bearing wall as the Html marker clones — no case above reaches them.
// Each family is now exercised once through the SpannableString deep-copy
// path (AOSP: new SpannableString(source) deep-clones owned spans).
TEST(ParagraphMarginSpansCts, CloneThroughCopyTabStopStandard) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new TabStopSpan::Standard(42), 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<TabStopSpan::Standard>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const TabStopSpan::Standard*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(42, cloned->getTabStop());
}

TEST(ParagraphMarginSpansCts, CloneThroughCopyLineBackgroundStandard) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new LineBackgroundSpan::Standard(LINE_BACKGROUND_COLOR), 0, 5,
                Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<LineBackgroundSpan::Standard>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const LineBackgroundSpan::Standard*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(LINE_BACKGROUND_COLOR, cloned->getColor());
}

TEST(ParagraphMarginSpansCts, CloneThroughCopyLineHeightStandard) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new LineHeightSpan::Standard(50), 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<LineHeightSpan::Standard>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const LineHeightSpan::Standard*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(50, cloned->getHeight());
}

TEST(ParagraphMarginSpansCts, CloneThroughCopyLeadingMarginStandard) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new LeadingMarginSpan::Standard(10, 20), 0, 5,
                Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<LeadingMarginSpan::Standard>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const LeadingMarginSpan::Standard*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(10, cloned->getLeadingMargin(true));
    ASSERT_EQ(20, cloned->getLeadingMargin(false));
}

}  // namespace
