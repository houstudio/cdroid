/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * (LGPL v2.1+) — C++ port of Android's AllCapsTransformationMethod.
 *********************************************************************************/
#include <text/method/allcapstransformationmethod.h>
#include <text/textutils.h>
#include <text/spannablestring.h>
#include <widget/textview.h>   // Spanned (for copySpans test)

namespace cdroid{

AllCapsTransformationMethod::AllCapsTransformationMethod(Context* context) {
    // AOSP :44-46: the display locale from the configuration (the view-side
    // TextView::getTextLocale wins per-getTransformation; this is the fallback).
    if (context != nullptr) {
        mLocale = context->getResources().getConfiguration().getLocales().get(0);
    }
}

CharSequence* AllCapsTransformationMethod::getTransformation(CharSequence& source, View& view) {
    if (!mEnabled) {
        // Android logs: "Caller did not enable length changes; not transforming text".
        return &source;
    }
    // AOSP :57-63: a TextView host's text locale wins; fall back to the
    // ctor-read display locale.
    Locale viewLocale;
    const Locale* locale = &mLocale;
    if (auto* tv = dynamic_cast<TextView*>(&view)) {
        viewLocale = tv->getTextLocale();   // by value (rvalue) - park it
        locale = &viewLocale;
    }
    // Spanned sources keep their spans (cloned into the result by toUpperCase, so
    // source and result never share an owned span).
    const bool copySpans = (dynamic_cast<Spanned*>(&source) != nullptr);
    return TextUtils::toUpperCase(locale, &source, copySpans);
}

void AllCapsTransformationMethod::onFocusChanged(View& /*view*/, CharSequence& /*sourceText*/,
        bool /*focused*/, int /*direction*/, const Rect& /*previouslyFocusedRect*/) {
    // No-op, matching Android.
}

void AllCapsTransformationMethod::setLengthChangesAllowed(bool allowLengthChanges) {
    mEnabled = allowLengthChanges;
}

}/*endof namespace*/
