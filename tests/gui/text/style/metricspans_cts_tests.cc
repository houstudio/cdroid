// Port of AOSP CTS MetricAffectingSpanTest (android-16) — the
// getUnderlying()/wrap() contract for the metric-span arm. The value-span
// suites (Style/Absolute/Relative/...) port into this file in the next
// sub-wave.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <text/parcelablespan.h>
#include <text/style/metricaffectingspan.h>

using namespace cdroid;

namespace {

class MyMetricAffectingSpan : public MetricAffectingSpan {
public:
    void updateMeasureState(TextPaint& p) const override {}
    void updateDrawState(TextPaint& tp) const override {}
};

// Port of testGetUnderlying.
TEST(MetricSpansCts, MetricAffectingSpanGetUnderlying) {
    MetricAffectingSpan* metricAffectingSpan = new MyMetricAffectingSpan();
    ASSERT_EQ(metricAffectingSpan, metricAffectingSpan->getUnderlying());
    delete metricAffectingSpan;

    metricAffectingSpan = new SuperscriptSpan();
    CharacterStyle* result = CharacterStyle::wrap(metricAffectingSpan);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<MetricAffectingSpan*>(result));
    ASSERT_EQ(metricAffectingSpan, result->getUnderlying());
    delete result;
    delete metricAffectingSpan;
}

}  // namespace
