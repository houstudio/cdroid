#ifndef __METRIC_AFFECTING_SPAN_H__
#define __METRIC_AFFECTING_SPAN_H__
#include <core/cdroidefs.h>
#include <core/typeface.h>
#include <text/textpaint.h>
#include <text/parcelablespan.h>
#include <content/LocaleList.h>
namespace cdroid{
class Parcel;   // fwd: the per-class parcel face (ctor/writeToParcel) takes it by ref

/*AOSP: `MetricAffectingSpan extends CharacterStyle implements UpdateLayout` —
  DynamicLayout's ChangeWatcher reflows exactly when a span is an UpdateLayout
  (e.g. adding a ReplacementSpan must flag its block as always-needing-redraw).
  Both bases virtual so the ParcelableSpan diamond collapses to one subobject
  (CharacterStyle already inherits it virtually).*/
class CDROID_PUBLIC_API MetricAffectingSpan:virtual public CharacterStyle,virtual public UpdateLayout{
public:
    virtual void updateMeasureState(TextPaint& textPaint)const{};
    MetricAffectingSpan* getUnderlying() const override {
        return const_cast<MetricAffectingSpan*>(this);
    }
};

/*android-36 MetricAffectingSpan.Passthrough — the wrap() arm for metric
  spans: delegates both update hooks and the underlying lookup. mStyle is
  BORROWED (see CharacterStylePassthrough).*/
class CDROID_PUBLIC_API MetricAffectingSpanPassthrough:public MetricAffectingSpan{
public:
    explicit MetricAffectingSpanPassthrough(MetricAffectingSpan* cs):mStyle(cs){}
    void updateDrawState(TextPaint& tp)const override{
        if(mStyle) mStyle->updateDrawState(tp);
    }
    void updateMeasureState(TextPaint& tp)const override{
        if(mStyle) mStyle->updateMeasureState(tp);
    }
    MetricAffectingSpan* getUnderlying() const override {
        return mStyle ? mStyle->getUnderlying() : nullptr;
    }
    MetricAffectingSpanPassthrough* clone() const override {
        return new MetricAffectingSpanPassthrough(*this);
    }
private:
    MetricAffectingSpan* mStyle;
};

class CDROID_PUBLIC_API AbsoluteSizeSpan : public MetricAffectingSpan {
public:
    explicit AbsoluteSizeSpan(int size) : mSize(size), mDip(false) {}
    AbsoluteSizeSpan(int size, bool dip) : mSize(size), mDip(dip) {}

    // android-36 AbsoluteSizeSpan.java:60-91 — parcel face.
    explicit AbsoluteSizeSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;

    int getSize() const { return mSize; }
    bool getDip() const { return mDip; }

    void updateDrawState(TextPaint& paint) const override;
    void updateMeasureState(TextPaint& paint) const override;
    AbsoluteSizeSpan* clone() const override { return new AbsoluteSizeSpan(*this); }
private:
    int mSize;
    bool mDip;
};

class CDROID_PUBLIC_API RelativeSizeSpan : public MetricAffectingSpan {
public:
    explicit RelativeSizeSpan(float proportion) : mProportion(proportion) {}

    // android-36 RelativeSizeSpan.java:54-83 — parcel face.
    explicit RelativeSizeSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;

    float getSizeChange() const { return mProportion; }

    void updateDrawState(TextPaint& paint) const override;
    void updateMeasureState(TextPaint& paint) const override;
    RelativeSizeSpan* clone() const override { return new RelativeSizeSpan(*this); }
private:
    float mProportion;
};

class CDROID_PUBLIC_API SubscriptSpan :public MetricAffectingSpan {
public:
    SubscriptSpan() { }
    // android-36 SubscriptSpan.java:52-79 — parcel face (state-less: the
    // parcel ctor and writeToParcel read/write nothing).
    explicit SubscriptSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;
    void updateDrawState(TextPaint& textPaint)const override;
    void updateMeasureState(TextPaint& textPaint)const override;
    SubscriptSpan* clone() const override { return new SubscriptSpan(*this); }
};

class CDROID_PUBLIC_API SuperscriptSpan :public MetricAffectingSpan {
public:
    SuperscriptSpan() { }
    // android-36 SuperscriptSpan.java:49-76 — parcel face (state-less: the
    // parcel ctor and writeToParcel read/write nothing).
    explicit SuperscriptSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;
    void updateDrawState(TextPaint& textPaint)const override;
    void updateMeasureState(TextPaint& textPaint)const override;
    SuperscriptSpan* clone() const override { return new SuperscriptSpan(*this); }
};

class CDROID_PUBLIC_API StyleSpan:public MetricAffectingSpan{
private:
    int mStyle;
    int mFontWeightAdjustment;
    static void apply(Paint& paint, int style, int fontWeightAdjustment);
public:
    StyleSpan(int style):StyleSpan(style,0){}
    StyleSpan(int style, int fontWeightAdjustment) : mStyle(style), mFontWeightAdjustment(fontWeightAdjustment) {}
    // android-36 StyleSpan.java:86-117 — parcel face.
    explicit StyleSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;
    int getStyle() const{
        return mStyle;
    }
    int getFontWeightAdjustment() const{
        return mFontWeightAdjustment;
    }
    void updateDrawState(TextPaint& paint)const override;
    void updateMeasureState(TextPaint& paint) const override;
    StyleSpan* clone() const override { return new StyleSpan(*this); }
};

class CDROID_PUBLIC_API TypefaceSpan : public MetricAffectingSpan {
public:
    explicit TypefaceSpan(const std::string& family) : mFamily(family) {}
    // android-36: ctor(Typeface) keeps family null and applies the typeface
    // directly (updateTypeface prefers mTypeface over mFamily).
    explicit TypefaceSpan(Typeface* typeface) : mTypeface(typeface) {}
    const std::string& getFamily() const { return mFamily; }
    sp<Typeface> getTypeface() const { return mTypeface; }

    // android-36 TypefaceSpan.java:86-122 — parcel face.
    explicit TypefaceSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;

    void updateDrawState(TextPaint& paint) const override;
    void updateMeasureState(TextPaint& paint) const override;
    TypefaceSpan* clone() const override { return new TypefaceSpan(*this); }
private:
    std::string mFamily;
    // AOSP TypefaceSpan.mTypeface is a final STRONG Java reference (TypefaceSpan.java:60).
    // The sp slot is the port translation — the span keeps the face alive.
    sp<Typeface> mTypeface;
};

// android-36 ScaleXSpan: multiplies the paint's text scaleX.
class CDROID_PUBLIC_API ScaleXSpan : public MetricAffectingSpan {
public:
    explicit ScaleXSpan(float proportion) : mProportion(proportion) {}

    // android-36 ScaleXSpan.java:57-86 — parcel face.
    explicit ScaleXSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;

    float getScaleX() const { return mProportion; }

    void updateDrawState(TextPaint& ds) const override;
    void updateMeasureState(TextPaint& ds) const override;
    ScaleXSpan* clone() const override { return new ScaleXSpan(*this); }
private:
    float mProportion;
};

/*AOSP android.text.style.LocaleSpan (LocaleSpan.java): a MetricAffectingSpan
  carrying a LocaleList; measure/draw both route through
  Paint.setTextLocales so the spanned range picks locale-specific font
  selection and shaping.*/
class CDROID_PUBLIC_API LocaleSpan : public MetricAffectingSpan {
public:
    explicit LocaleSpan(const Locale& locale) : mLocales(locale, nullptr) {}
    explicit LocaleSpan(const LocaleList& locales) : mLocales(locales) {}

    const LocaleList& getLocales() const { return mLocales; }
    Locale getLocale() const { return mLocales.get(0); }   // deprecated in AOSP

    // android-36 LocaleSpan.java:68-95 — parcel face.
    explicit LocaleSpan(Parcel& src);
    int getSpanTypeId() const;
    int describeContents() const;
    void writeToParcel(Parcel& dest, int flags) const;

    void updateDrawState(TextPaint& paint) const override;
    void updateMeasureState(TextPaint& paint) const override;
    LocaleSpan* clone() const override { return new LocaleSpan(*this); }
private:
    static void apply(Paint& paint, const LocaleList& locales);
    LocaleList mLocales;
};

}/*endof namespace*/
#endif/*__METRIC_AFFECTING_SPAN_H__*/
