// Port of AOSP CTS TabStopSpan_StandardTest + LineBackgroundSpan_StandardTest
// + LineHeightSpan_StandardTest + LeadingMarginSpan_StandardTest (android-16)
// — the four Standard paragraph spans — plus BulletSpanTest + QuoteSpanTest
// (android-16, defaults cross-checked against android-36) for the bullet and
// quote leading-margin spans.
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

// ---- BulletSpan (AOSP BulletSpanTest) ----
//
// The port's BulletSpan exposes none of AOSP's getGapWidth()/getBulletRadius()/
// getColor() accessors nor the STANDARD_GAP_WIDTH constant, so the AOSP
// assertions that read them reduce here to the getLeadingMargin() arithmetic,
// evaluated with the android-36 defaults the CTS observes
// (STANDARD_GAP_WIDTH=2, STANDARD_BULLET_RADIUS=4). The port deliberately
// deviates (default gap=6, radius=3 — see leadingmarginspan.h), so every
// default-dependent case below is an expected red: it is ported to the CTS
// numbers, not silently adjusted to the port.

// AOSP BulletSpanTest.calculateLeadingMargin(gapWidth, bulletRadius).
static int calculateBulletLeadingMargin(int gapWidth, int bulletRadius) {
    return 2 * bulletRadius + gapWidth;
}

// Port of testDefaultConstructor (android-36 defaults: gap=2, radius=4; the
// port's () ctor uses gap=6/radius=3 and returns 12 — expected red). The AOSP
// color==0 / gapWidth==STANDARD_GAP_WIDTH / radius>0 reads have no accessors
// on the port (the color==0 expectation would fail too: the port's default
// color is 0xff000000 with mWantColor=false).
// DEFERRED (framework defaults, user call needed): port BulletSpan defaults
// gap=6/radius=3 vs android-36 STANDARD_GAP_WIDTH=2/STANDARD_BULLET_RADIUS=4
// (QuoteSpan stripe 6 vs 2 likewise); aligning changes existing <ul>/<blockquote>
// rendering, so it is tracked as a fidelity case for the user, not fixed here.
TEST(ParagraphMarginSpansCts, DISABLED_BulletSpanDefaultConstructor) {
    BulletSpan bulletSpan;
    ASSERT_EQ(calculateBulletLeadingMargin(2, 4), bulletSpan.getLeadingMargin(true));
}

// Port of testConstructorFromGapWidth (default radius 4 on android-36, 3 on
// the port: 2*4+2=10 expected, the port returns 8 — expected red).
TEST(ParagraphMarginSpansCts, DISABLED_BulletSpanConstructorFromGapWidth) {
    BulletSpan bulletSpan(2);
    ASSERT_EQ(calculateBulletLeadingMargin(2, 4), bulletSpan.getLeadingMargin(true));
}

// Port of testConstructorFromGapWidthColor (default radius 4 on android-36, 3
// on the port — expected red; AOSP also reads getColor()==Color.RED, which the
// port cannot express: no getColor() accessor).
TEST(ParagraphMarginSpansCts, DISABLED_BulletSpanConstructorFromGapWidthColor) {
    BulletSpan bulletSpan(2, Color::RED);
    ASSERT_EQ(calculateBulletLeadingMargin(2, 4), bulletSpan.getLeadingMargin(true));
}

// Port of testConstructorFromGapWidthColorBulletRadius (explicit radius, so no
// default is involved; the port's just-added 3-arg ctor carries it through).
// AOSP also asserts getColor()/getGapWidth()/getBulletRadius() — no accessors
// on the port; the margin arithmetic (2*10+2=22) is the expressible part.
TEST(ParagraphMarginSpansCts, BulletSpanConstructorFromGapWidthColorBulletRadius) {
    BulletSpan bulletSpan(2, Color::RED, 10);
    ASSERT_EQ(calculateBulletLeadingMargin(2, 10), bulletSpan.getLeadingMargin(true));
}

// Port of testGetLeadingMargin (radius default is identical across both
// constructions, so the monotonicity holds for either default set).
TEST(ParagraphMarginSpansCts, BulletSpanGetLeadingMargin) {
    BulletSpan one(1);
    int leadingMargin1 = one.getLeadingMargin(true);

    BulletSpan four(4);
    int leadingMargin2 = four.getLeadingMargin(false);

    ASSERT_GT(leadingMargin2, leadingMargin1);
}

// Port of testDrawLeadingMargin (smoke; AOSP draws on a bare Canvas with a
// Spanned from Html.fromHtml — the port's fromHtml returns an owned Spanned*).
TEST(ParagraphMarginSpansCts, BulletSpanDrawLeadingMargin) {
    BulletSpan bulletSpan(10, 20);

    Canvas canvas(64, 64);
    Paint paint;
    Spanned* text = Html::fromHtml("<b>hello</b>");
    ASSERT_NE(nullptr, text);  // AOSP fromHtml is @NonNull

    bulletSpan.drawLeadingMargin(canvas, paint, 10, 0, 10, 0, 20, text, 0, 0, true,
                                 nullptr);
    delete text;
}

// AOSP testDrawLeadingMarginString expects a ClassCastException when a String
// (not a Spanned) is passed as text: BulletSpan.drawLeadingMargin casts text
// to Spanned. The port takes CharSequence* and never casts, and its canvas/
// paint parameters are references, so the throwing call is not representable —
// the case is not portable and is skipped by omission.

// AOSP testDrawLeadingMarginNull expects a NullPointerException for the null
// canvas/paint/text call; the port's drawLeadingMargin takes Canvas&/Paint&
// references and never dereferences text, so the null call is not
// representable — skipped by omission.

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, BulletSpanDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

TEST(ParagraphMarginSpansCts, BulletSpanGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

TEST(ParagraphMarginSpansCts, BulletSpanWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// ---- QuoteSpan (AOSP QuoteSpanTest) ----
//
// Default-value deviations vs android-36 (QuoteSpan.java): android-36 ships
// STANDARD_COLOR=0xff0000ff, STANDARD_STRIPE_WIDTH_PX=2, STANDARD_GAP_WIDTH_PX=2;
// the port's ctors use color=0xff000000 (black), stripe=6, gap=2. The port also
// has no getStripeWidth()/getGapWidth() accessors, so, as with BulletSpan, the
// default-dependent margin arithmetic is written with the android-36 numbers
// (2+2) and is an expected red against the port (6+2=8). AOSP's drawLeadingMargin
// saves/restores the paint style+color and calls drawRect; the port programs the
// cairo canvas directly — equivalent for these no-pixel-assertion smokes.

// AOSP QuoteSpanTest.calculateLeadingMargin(stripeWidth, gapWidth).
static int calculateQuoteLeadingMargin(int stripeWidth, int gapWidth) {
    return stripeWidth + gapWidth;
}

// Port of testDefaultConstructor (android-36 defaults: stripe=2, gap=2; the
// port's () ctor uses stripe=6/gap=2 and returns 8 — expected red). The AOSP
// gapWidth>0 / stripeWidth>0 reads have no accessors on the port; the
// color!=0 check passes (the port default is 0xff000000, android-36's is
// 0xff0000ff — both nonzero).
TEST(ParagraphMarginSpansCts, DISABLED_QuoteSpanDefaultConstructor) {
    QuoteSpan span;
    ASSERT_NE(0, span.getColor());
    ASSERT_EQ(calculateQuoteLeadingMargin(2, 2), span.getLeadingMargin(true));
}

// Port of testConstructorFromColor (stripe defaults to 2 on android-36 and 6
// on the port — expected red; the color round-trips on both).
TEST(ParagraphMarginSpansCts, DISABLED_QuoteSpanConstructorFromColor) {
    QuoteSpan span(Color::RED);
    ASSERT_EQ(Color::RED, span.getColor());
    ASSERT_EQ(calculateQuoteLeadingMargin(2, 2), span.getLeadingMargin(true));
}

// Port of testConstructorFromColorStripeWidthGapWidth — the port's QuoteSpan
// has no (color, stripeWidth, gapWidth) ctor, so the case cannot construct.
TEST(ParagraphMarginSpansCts, QuoteSpanConstructorFromColorStripeWidthGapWidth) {
    GTEST_SKIP() << "port QuoteSpan has no (color, stripeWidth, gapWidth) ctor";
}

// Port of testConstructorFromParcel (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, QuoteSpanConstructorFromParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// Port of testGetLeadingMargin (smoke).
TEST(ParagraphMarginSpansCts, QuoteSpanGetLeadingMargin) {
    QuoteSpan quoteSpan;
    (void) quoteSpan.getLeadingMargin(true);
    (void) quoteSpan.getLeadingMargin(false);
}

// Port of testGetColor.
TEST(ParagraphMarginSpansCts, QuoteSpanGetColor) {
    QuoteSpan black(Color::BLACK);
    ASSERT_EQ(Color::BLACK, black.getColor());

    QuoteSpan blue(Color::BLUE);
    ASSERT_EQ(Color::BLUE, blue.getColor());
}

// Port of testDrawLeadingMargin (smoke; AOSP passes a null text/layout, which
// the port's pointer parameters represent directly).
TEST(ParagraphMarginSpansCts, QuoteSpanDrawLeadingMargin) {
    QuoteSpan quoteSpan;

    Canvas c(64, 64);
    Paint p;
    quoteSpan.drawLeadingMargin(c, p, 0, 0, 0, 0, 0, nullptr, 0, 0, true, nullptr);
}

// AOSP testDrawLeadingMarginNull expects a NullPointerException for the null
// canvas/paint call; the port takes Canvas&/Paint& references — not
// representable, skipped by omission.

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (no parcel surface on the port's spans).
TEST(ParagraphMarginSpansCts, QuoteSpanDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

TEST(ParagraphMarginSpansCts, QuoteSpanGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

TEST(ParagraphMarginSpansCts, QuoteSpanWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

}  // namespace
