#include <gtest/gtest.h>
#include <cdroid.h>
#include <text/String.h>

// ScopedChar16Buffer's depth-keying contract: the CharSequence* adapter
// layer accepts arbitrary user sequences, and getChars() is user code — it
// may re-enter the adapter (measure/draw text) while the caller's scratch
// buffer is live. A nesting level must never see another level's storage.
// The nesting probe below fills its buffer FIRST and then re-enters, the
// sharpest ordering: a single shared buffer would come back resized and
// overwritten, corrupting the outer measurement.

class CHAR16SCRATCH : public testing::Test {
public:
    virtual void SetUp() {}
    virtual void TearDown() {}
};

namespace {

class ReenteringSequence : public cdroid::String {
public:
    explicit ReenteringSequence(const char16_t* s) : String(s) {}
    mutable const cdroid::Paint* nestedPaint = nullptr;
    mutable const cdroid::CharSequence* nestedText = nullptr;
    void getChars(int start, int end, char16_t* dest, int destPos) const override {
        String::getChars(start, end, dest, destPos);
        if (nestedPaint && nestedText) {
            volatile float w = nestedPaint->measureText(nestedText, 0,
                    static_cast<int>(nestedText->length()));
            (void)w;
        }
    }
};

} // namespace

TEST_F(CHAR16SCRATCH, NestedGetCharsReenteringMeasureKeepsOuterBufferIntact) {
    cdroid::Paint paint;
    paint.setTextSize(40.f);
    const char16_t longText[]  = u"char16 scratch nesting probe - longer line";
    const char16_t shortText[] = u"abc";
    cdroid::String plain(longText);
    cdroid::String inner(shortText);

    const float plainWidth = paint.measureText(&plain, 0, static_cast<int>(plain.length()));
    ASSERT_GT(plainWidth, 0.f);

    ReenteringSequence nested(longText);
    nested.nestedPaint = &paint;
    nested.nestedText = &inner;
    const float nestedWidth = paint.measureText(&nested, 0, static_cast<int>(nested.length()));

    // The outer measurement must be byte-for-byte the plain one: the inner
    // adapter call (a fresh nesting level) must not have touched it.
    EXPECT_EQ(nestedWidth, plainWidth);
}

TEST_F(CHAR16SCRATCH, CapacityReuseAcrossVaryingLengths) {
    cdroid::Paint paint;
    paint.setTextSize(40.f);
    const char16_t longText[]  = u"capacity reuse across varying lengths";
    const char16_t shortText[] = u"x";
    cdroid::String plainLong(longText);
    cdroid::String plainShort(shortText);

    // long -> short -> long: the shrunk call leaves stale bytes past its
    // size in the retained capacity; the next long call must measure
    // identically to the first (nothing past [0, size) may be consumed).
    const float w1 = paint.measureText(&plainLong, 0, static_cast<int>(plainLong.length()));
    const float wS = paint.measureText(&plainShort, 0, static_cast<int>(plainShort.length()));
    const float w2 = paint.measureText(&plainLong, 0, static_cast<int>(plainLong.length()));
    EXPECT_GT(wS, 0.f);
    EXPECT_EQ(w2, w1);
}
