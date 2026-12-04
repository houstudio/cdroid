// Paint locale wiring tests: Configuration/LocaleList → Paint →
// MinikinPaint.localeListId → minikin LocaleListCache.
//
// Covers the AOSP chain ported in src/gui/text/paint.cc:
//  - Paint ctor seeds LocaleList::getAdjustedDefault() (Paint.java:709)
//  - setTextLocale(s) no-op guards keep the minikin layout cache valid
//    (Paint.java:1745/1785)
//  - tags are canonicalized with an explicit script because the vendored
//    myicu uloc_* layer does no case folding / likely-subtag expansion
//    (LocaleList::minikinLanguageTag): "zh-cn" → "zh-Hans-CN",
//    "zh-tw" → "zh-Hant-TW", "ZH-CN" must not collapse to the empty list.
//  - zh-CN vs zh-TW pick different fallback families (width differential)
//    when the host fonts.xml carries both (skipped otherwise).
#include <gtest/gtest.h>
#include <text/textpaint.h>
#include <text/textutils.h>
#include <content/LocaleList.h>
#include <minikin/LocaleList.h>
#include <minikin/MinikinPaint.h>
#include <minikin/Layout.h>

using namespace cdroid;

namespace {

std::string tagsOf(const LocaleList& locales) {
    std::string tags;
    for (int i = 0; i < locales.size(); i++) {
        const std::string tag = LocaleList::minikinLanguageTag(locales.get(i));
        if (tag.empty()) continue;
        if (!tags.empty()) tags += ',';
        tags += tag;
    }
    return tags;
}

} // namespace

TEST(PaintLocale, CtorSeedsAdjustedDefault) {
    TextPaint paint;
    const LocaleList adjusted = LocaleList::getAdjustedDefault();
    ASSERT_GE(adjusted.size(), 1);
    EXPECT_EQ(minikin::registerLocaleList(tagsOf(adjusted)),
              paint.getMinikinPaint()->localeListId);
    EXPECT_EQ(adjusted, paint.getTextLocales());
}

TEST(PaintLocale, SetTextLocaleRewrapsAsSingleLocaleList) {
    TextPaint paint;
    paint.setTextLocale(Locale::SIMPLIFIED_CHINESE);
    EXPECT_EQ(1, paint.getTextLocales().size());
    EXPECT_EQ(Locale::SIMPLIFIED_CHINESE, paint.getTextLocales().get(0));
    EXPECT_EQ(Locale::SIMPLIFIED_CHINESE, paint.getTextLocale());
    EXPECT_EQ(minikin::registerLocaleList("zh-Hans-CN"),
              paint.getMinikinPaint()->localeListId);
}

TEST(PaintLocale, SetTextLocaleNoOpGuard) {
    TextPaint paint;
    paint.setTextLocale(Locale::TAIWAN);
    const uint32_t before = paint.getMinikinPaint()->localeListId;
    // Same single locale again: id must not churn (layout-cache key).
    paint.setTextLocale(Locale::TAIWAN);
    EXPECT_EQ(before, paint.getMinikinPaint()->localeListId);
    // A different locale does move the id.
    paint.setTextLocale(Locale::JAPAN);
    EXPECT_NE(before, paint.getMinikinPaint()->localeListId);
}

TEST(PaintLocale, SetTextLocalesEqualityGuard) {
    TextPaint paint;
    const LocaleList list = LocaleList::forLanguageTags("zh-Hans-CN,en-US");
    paint.setTextLocales(list);
    const uint32_t before = paint.getMinikinPaint()->localeListId;
    paint.setTextLocales(list);
    EXPECT_EQ(before, paint.getMinikinPaint()->localeListId);
    EXPECT_EQ(list, paint.getTextLocales());
    // Empty list is rejected like AOSP's IllegalArgumentException.
    EXPECT_THROW(paint.setTextLocales(LocaleList::getEmptyLocaleList()),
                 std::invalid_argument);
}

TEST(PaintLocale, CopyCarriesLocale) {
    TextPaint src;
    src.setTextLocale(Locale::TRADITIONAL_CHINESE);
    TextPaint dst(src);   // Paint(const Paint&) → set() deep-copies MinikinPaint
    EXPECT_EQ(src.getMinikinPaint()->localeListId, dst.getMinikinPaint()->localeListId);
    EXPECT_EQ(Locale::TRADITIONAL_CHINESE, dst.getTextLocale());
}

TEST(PaintLocale, MinikinLanguageTagCanonicalization) {
    // Lowercase region + no script: must gain region casing and the likely
    // script, or the vendored minikin parser would drop the region silently.
    EXPECT_EQ("zh-Hans-CN", LocaleList::minikinLanguageTag(Locale::forLanguageTag("zh-cn")));
    EXPECT_EQ("zh-Hant-TW", LocaleList::minikinLanguageTag(Locale::forLanguageTag("zh-tw")));
    EXPECT_EQ("zh-Hant-HK", LocaleList::minikinLanguageTag(Locale::forLanguageTag("zh-hk")));
    // An explicit script survives untouched.
    EXPECT_EQ("ja-Jpan-JP", LocaleList::minikinLanguageTag(Locale::forLanguageTag("ja-JP")));
    // Uppercase garbage must not collapse the whole tag to empty.
    const std::string upper = LocaleList::minikinLanguageTag(Locale::forLanguageTag("ZH-CN"));
    EXPECT_FALSE(upper.empty());
    // The empty Locale (und) drops out of the tag list.
    EXPECT_TRUE(LocaleList::minikinLanguageTag(Locale::ROOT).empty());
}

TEST(PaintLocale, UpperCaseTagDoesNotCollapseList) {
    // "ZH-CN" parses (Java Locale is case-insensitive) and registers as a
    // non-empty locale list — not kEmptyLocaleListId.
    const LocaleList list = LocaleList::forLanguageTags("ZH-CN");
    ASSERT_EQ(1, list.size());
    const uint32_t id = minikin::registerLocaleList(LocaleList::minikinLanguageTag(list.get(0)));
    EXPECT_NE(minikin::kEmptyLocaleListId, id);
}

TEST(PaintLocale, ZhLocaleSelectsDifferentFallbackFont) {
    // Same Han text under zh-Hans vs zh-Hant must select different fallback
    // families (HisenseLanting-GBK vs SATGlobal from the host fonts.xml) —
    // compared by the selected Font instance, because CJK ideographs are
    // 1em-wide in both faces and a width differential is meaningless.
    // Skipped when the host only carries one CJK family.
    TextPaint hans;
    hans.setTextLocales(LocaleList::forLanguageTags("zh-Hans-CN"));
    TextPaint hant;
    hant.setTextLocales(LocaleList::forLanguageTags("zh-Hant-TW"));
    ASSERT_NE(hans.getMinikinPaint()->localeListId, hant.getMinikinPaint()->localeListId);

    const minikin::U16StringPiece cjk((const uint16_t*)u"中", 1);
    const minikin::Layout lhans(cjk, minikin::Range(0, 1), minikin::Bidi::FORCE_LTR,
                                *hans.getMinikinPaint(), minikin::StartHyphenEdit::NO_EDIT,
                                minikin::EndHyphenEdit::NO_EDIT);
    const minikin::Layout lhant(cjk, minikin::Range(0, 1), minikin::Bidi::FORCE_LTR,
                                *hant.getMinikinPaint(), minikin::StartHyphenEdit::NO_EDIT,
                                minikin::EndHyphenEdit::NO_EDIT);
    ASSERT_GE(lhans.nGlyphs(), 1u);
    ASSERT_GE(lhant.nGlyphs(), 1u);

    // Control: an en-Latn paint picks the Latin family for 'A', so the CJK
    // glyph below demonstrably went through fallback selection. (Do NOT use a
    // zh paint for this control: with a zh locale even Latin prefers the zh
    // family — its ASCII range covers 'A' and the locale score wins, which is
    // the intended AOSP semantics.)
    TextPaint en;
    en.setTextLocales(LocaleList::forLanguageTags("en-US"));
    const minikin::U16StringPiece latin((const uint16_t*)u"A", 1);
    const minikin::Layout len(latin, minikin::Range(0, 1), minikin::Bidi::FORCE_LTR,
                              *en.getMinikinPaint(), minikin::StartHyphenEdit::NO_EDIT,
                              minikin::EndHyphenEdit::NO_EDIT);
    ASSERT_GE(len.nGlyphs(), 1u);
    ASSERT_NE(len.getFontRef(0).get(), lhans.getFontRef(0).get());

    if (lhans.getFontRef(0).get() == lhant.getFontRef(0).get()) {
        GTEST_SKIP() << "host fonts.xml carries a single CJK family — no locale choice";
    }
    SUCCEED();
}
