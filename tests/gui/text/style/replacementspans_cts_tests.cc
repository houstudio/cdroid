// Port of AOSP CTS ReplacementSpanTest (android-16) — the base-class hooks
// are no-ops (updateMeasureState/updateDrawState), plus the android-36
// accessibility content-description surface. ImageSpan/DynamicDrawableSpan
// port into this file in a later sub-wave.
//
// AOSP passes a null TextPaint to the update hooks; the port takes
// TextPaint& (a reference) — a real paint is passed instead, which is
// behaviorally identical because the base hooks are no-ops.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <text/style/replacementspan.h>

using namespace cdroid;

namespace {

class MockReplacementSpan : public ReplacementSpan {
public:
    void draw(Canvas& canvas, const CharSequence* text, int start, int end,
            float x, int top, int y, int bottom, const Paint& paint) const override {}
    int getSize(const Paint& paint, const CharSequence* text, int start,
            int end, Paint::FontMetricsInt* fm) const override { return 0; }
};

// Port of testUpdateMeasureState.
TEST(ReplacementSpansCts, UpdateMeasureState) {
    MockReplacementSpan replacementSpan;
    TextPaint paint;
    replacementSpan.updateMeasureState(paint);
}

// Port of testUpdateDrawState.
TEST(ReplacementSpansCts, UpdateDrawState) {
    MockReplacementSpan replacementSpan;
    TextPaint paint;
    replacementSpan.updateDrawState(paint);
}

// Port of testContentDescription.
TEST(ReplacementSpansCts, ContentDescription) {
    const std::string testContentDescription = "testContentDescription";
    MockReplacementSpan replacementSpan;

    replacementSpan.setContentDescription(testContentDescription);

    ASSERT_EQ(testContentDescription, replacementSpan.getContentDescription());
}

}  // namespace
