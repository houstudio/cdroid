#ifndef __PRE_COMPUTED_TEXT_H__
#define __PRE_COMPUTED_TEXT_H__
#include <core/cdroidefs.h>
#include <core/rect.h>
#include <text/linebreakconfig.h>
#include <text/spannablestring.h>
#include <text/measuredparagraph.h>
namespace cdroid{
class MeasuredParagraph;
class TextDirectionHeuristic;
class CDROID_PUBLIC_API PrecomputedText :public Spannable {
private:
    static constexpr char LINE_FEED = '\n';
public:
    class CDROID_PUBLIC_API Params {
    public:
        static constexpr int UNUSABLE = 0;
        static constexpr int NEED_RECOMPUTE = 1;
        static constexpr int USABLE = 2;
    private:
        friend PrecomputedText;
        TextPaint mPaint;
        const TextDirectionHeuristic* mTextDir;
        int mBreakStrategy;
        int mHyphenationFrequency;
        LineBreakConfig mLineBreakConfig;
    public:
        Params(const TextPaint& paint,const LineBreakConfig&lbConfig,const TextDirectionHeuristic* textDir,int strategy, int frequency);
        const TextPaint& getTextPaint() const{
            return mPaint;
        }
        const TextDirectionHeuristic* getTextDirection() const{
            return mTextDir;
        }
        int getBreakStrategy() const{
            return mBreakStrategy;
        }
        int getHyphenationFrequency() const{
            return mHyphenationFrequency;
        }
        const LineBreakConfig& getLineBreakConfig() const{
            return mLineBreakConfig;
        }
        int checkResultUsable(const TextPaint& paint,const TextDirectionHeuristic* textDir, int strategy,  int frequency,const LineBreakConfig&lbc) const;
    };

    class CDROID_PUBLIC_API ParagraphInfo {
    public:
        int paragraphEnd;
        MeasuredParagraph* measured;
        ParagraphInfo(int paraEnd, MeasuredParagraph* measured) {
            this->paragraphEnd = paraEnd;
            this->measured = measured;
        }
    };
    /* AOSP rides the GC for both the ctor's private text copy and the
       measured paragraphs; C++ must free them. StaticLayout only BORROWS
       the paragraphs during generate() (the ownsMeasuredParagraphs path
       deletes its own). App-reachable: replacing a PrecomputedText
       (TextView::setText swap deletes the old mText) leaked the whole
       graph — valgrind, 96-block family. */
    ~PrecomputedText();
private:
    SpannableString* mText;
    int mStart;
    int mEnd;
    Params mParams;
    std::vector<ParagraphInfo> mParagraphInfo;

    static std::vector<ParagraphInfo> createMeasuredParagraphsFromPrecomputedText(
            PrecomputedText* pct, const Params& params, bool computeLayout);
    PrecomputedText(CharSequence* text, int start,  int end,const Params& params, const std::vector<ParagraphInfo>& paraInfo);
public:
    static PrecomputedText* create(CharSequence* text,const Params& params);

    static std::vector<ParagraphInfo> createMeasuredParagraphs(CharSequence* text,const Params& params, int start, int end, bool computeLayout, bool computeBounds);

    CharSequence* getText() const{
        return mText;
    }
    int getStart() const{
        return mStart;
    }
    int getEnd() const{
        return mEnd;
    }
    const Params& getParams() const{
        return mParams;
    }
    int getParagraphCount() const{
        return mParagraphInfo.size();
    }
    int getParagraphStart(int paraIndex) const{
        return paraIndex == 0 ? mStart : getParagraphEnd(paraIndex - 1);
    }
    int getParagraphEnd(int paraIndex) const{
        return mParagraphInfo[paraIndex].paragraphEnd;
    }
    MeasuredParagraph* getMeasuredParagraph(int paraIndex) const{
        return mParagraphInfo[paraIndex].measured;
    }
    std::vector<ParagraphInfo> getParagraphInfo() const{
        return mParagraphInfo;
    }

    int checkResultUsable(int start, int end, const TextDirectionHeuristic* textDir,const TextPaint& paint,
            int strategy, int frequency,const LineBreakConfig&lbConfig)const;

    int findParaIndex(int pos) const;
    float getWidth(int start,int end) const;
    void getBounds(int start, int end, Rect& bounds) const;
    float getCharWidthAt(int offset) const;
    int getMemoryUsage() const;
    void setSpan(const ParcelableSpan* what, int start, int end, int flags) override;
    void removeSpan(const ParcelableSpan* what) override;

    ///////////////////////////////////////////////////////////////////////////////////////////////
    // Spanned overrides

    std::vector<const ParcelableSpan*> getSpans(int start, int end,const SpanFilter& type)const override{
        return mText->getSpans(start, end, type);
    }
    int getSpanStart(const ParcelableSpan* tag)const override{
        return mText->getSpanStart(tag);
    }
    int getSpanEnd(const ParcelableSpan* tag)const override{
        return mText->getSpanEnd(tag);
    }
    int getSpanFlags(const ParcelableSpan* tag)const override{
        return mText->getSpanFlags(tag);
    }
    int nextSpanTransition(int start, int limit,const SpanFilter& type)const override{
        return mText->nextSpanTransition(start, limit, type);
    }
    ///////////////////////////////////////////////////////////////////////////////////////////////
    void getChars(int start, int end, char16_t* dest, int destPos) const override;
    const char16_t* u16data() const override { return mText ? mText->u16data() : nullptr; }
    size_t length() const override{
        return mText->length();
    }
    int charAt(int index) const override{
        return mText->charAt(index);
    }
    CharSequence* subSequence(int start, int end) const override{
        return PrecomputedText::create(mText->subSequence(start, end), mParams);
    }
    String* toString() const override;
    std::string toUTF8() const override { return mText->toUTF8(); }
    std::u16string toUTF16() const override { return mText->toUTF16(); }
};
}/*endof namespace*/
#endif/*__PRE_COMPUTED_TEXT_H__*/
