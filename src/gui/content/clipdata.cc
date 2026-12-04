/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipData (android-36, Apache 2.0).
 *********************************************************************************/
#include <content/clipdata.h>
#include <content/intent.h>
#include <text/String.h>
#include <text/spannablestring.h>
#include <core/uri.h>
#include <core/context.h>
#include <porting/cdlog.h>
#include <cstring>

namespace cdroid{

/* AOSP's Item keeps the CharSequence identity, so a Spanned clip carries its
 * spans and TextView.paste's withFormatting face reads them back. The port owns
 * the text, so every copy must clone the spans: SpannableString(source) is the
 * AOSP span-copying clone.
 *
 * NoCopySpan records (selection markers, the Editor's watchers) are DROPPED:
 * they are borrowed pointers into live text objects, and a clip outlives the
 * text mutations that free them - carrying them made the second copy (the
 * styled paste) dereference a freed watcher. A clipboard parcel could not carry
 * them either; AOSP's clip text is a plain ParcelableSpan list. */
static CharSequence* cloneClipText(const CharSequence* text) {
    if (text == nullptr) return nullptr;
    if (dynamic_cast<const Spanned*>(text) != nullptr) {
        return new SpannableString(text, true /* ignoreNoCopySpan */);
    }
    return text->toString();
}

// ---- ClipData.Item ---------------------------------------------------------

ClipData::Item::Item(const CharSequence* text)
    : Item(text, std::string(), nullptr, nullptr) {
}

ClipData::Item::Item(const CharSequence* text, const std::string& htmlText)
    : Item(text, htmlText, nullptr, nullptr) {
}

ClipData::Item::Item(const Intent* intent)
    : Item(nullptr, std::string(), intent, nullptr) {
}

ClipData::Item::Item(const Uri* uri)
    : Item(nullptr, std::string(), nullptr, uri) {
}

ClipData::Item::Item(const CharSequence* text, const Intent* intent, const Uri* uri)
    : Item(text, std::string(), intent, uri) {
}

/* ClipData.java:369-383 (the private full form): plain text is REQUIRED with
 * HTML text - coercion never goes HTML -> plain. The text copy rides the
 * CharSequence::toString() ownership contract (returns an owned String). */
ClipData::Item::Item(const CharSequence* text, const std::string& htmlText,
        const Intent* intent, const Uri* uri)
    : mIntent(intent), mUri(uri) {
    if (!htmlText.empty() && text == nullptr) {
        LOGE("Plain text must be supplied if HTML text is supplied");
    }
    mHtmlText = htmlText;
    mText = cloneClipText(text);   // owned deep copy in (span-preserving)
}

ClipData::Item::Item(const Item& other) {
    copyFrom(other);
}

ClipData::Item::~Item() {
    delete mText;
}

ClipData::Item& ClipData::Item::operator=(const Item& other) {
    if (this != &other) {
        delete mText;
        mText = nullptr;
        copyFrom(other);
    }
    return *this;
}

void ClipData::Item::copyFrom(const Item& other) {
    mText = cloneClipText(other.mText);
    mHtmlText = other.mHtmlText;
    mIntent = other.mIntent;
    mUri = other.mUri;
}

const CharSequence* ClipData::Item::getText() const {
    return mText;
}

const std::string& ClipData::Item::getHtmlText() const {
    return mHtmlText;
}

const Intent* ClipData::Item::getIntent() const {
    return mIntent;
}

const Uri* ClipData::Item::getUri() const {
    return mUri;
}

/* ClipData.java:489-571 (coerceToText), ContentResolver leg degraded: the port
 * has no resolver, so a URI falls straight to the URI-as-string branch - the
 * same shape AOSP takes for non-content: schemes. */
CharSequence* ClipData::Item::coerceToText(Context*) const {
    if (mText != nullptr) {
        // AOSP returns the item's CharSequence as-is (spans included); the
        // plain-paste stripping belongs to the paste layer, not here.
        return cloneClipText(mText);
    }
    if (mUri != nullptr) {
        const std::string scheme = mUri->getScheme();
        if (scheme == "content" || scheme == "android.resource" || scheme == "file") {
            return nullptr;
        }
        return new String(mUri->toString());
    }
    if (mIntent != nullptr) {
        // toUri is non-const (the port's shape); Item borrows the intent.
        return new String(const_cast<Intent*>(mIntent)->toUri(Intent::URI_INTENT_SCHEME));
    }
    return nullptr;
}

CharSequence* ClipData::Item::coerceToStyledText(Context* context) const {
    /* AOSP: a Spanned text passes through untouched; HTML -> spans needs the
     * Html porter (not ported), so the fallback stays plain text. */
    return mText ? cloneClipText(mText) : coerceToText(context);
}

/* ClipData.java:600-641 (coerceToHtmlText): uriToHtml for URIs, the stored
 * htmlText, HTML-escaping of plain text, else null. */
std::string ClipData::Item::coerceToHtmlText(Context*) const {
    if (mHtmlText.empty()) {
        if (mUri != nullptr) {
            return "<a href=\"" + mUri->toString() + "\">" + mUri->toString() + "</a>";
        }
        if (mText != nullptr) {
            // AOSP: Html.escapeHtml(text); the minimal entity set.
            const std::string s = mText->toUTF8();
            std::string out;
            for (char c : s) {
                switch (c) {
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '&': out += "&amp;"; break;
                case '"': out += "&quot;"; break;
                case '\'': out += "&#39;"; break;
                default:  out += c;
                }
            }
            return out;
        }
        return std::string();
    }
    return mHtmlText;
}

std::string ClipData::Item::toString() const {
    std::string out = "ClipData.Item{ ";
    if (mText) { out += "T:\""; out += mText->toUTF8(); out += "\" "; }
    if (!mHtmlText.empty()) { out += "HTD-len:"; out += std::to_string(mHtmlText.size()); out += " "; }
    if (mIntent) out += "I ";
    if (mUri) { out += "U:"; out += mUri->toString(); out += " "; }
    out += "}";
    return out;
}

// ---- ClipData ---------------------------------------------------------------

ClipData::ClipData(const std::string& label, const std::vector<std::string>& mimeTypes,
        const Item& item)
    : mClipDescription(label, mimeTypes) {
    mItems.push_back(item);
    mClipDescription.setIsStyledText(false);   // isStyledText(): span check, port TODO
}

ClipData::ClipData(const ClipDescription& description, const Item& item)
    : mClipDescription(description) {
    mItems.push_back(item);
    mClipDescription.setIsStyledText(false);
}

ClipData::ClipData(const ClipData& other)
    : mClipDescription(other.mClipDescription) {
    mItems = other.mItems;
}

ClipData::~ClipData() = default;

ClipData& ClipData::operator=(const ClipData& other) {
    if (this != &other) copyFrom(other);
    return *this;
}

void ClipData::copyFrom(const ClipData& other) {
    mClipDescription = other.mClipDescription;
    mItems = other.mItems;
}

ClipData* ClipData::newPlainText(const std::string& label, const CharSequence* text) {
    return new ClipData(label, {ClipDescription::MIMETYPE_TEXT_PLAIN}, Item(text));
}

ClipData* ClipData::newHtmlText(const std::string& label, const CharSequence* text,
        const std::string& htmlText) {
    return new ClipData(label, {ClipDescription::MIMETYPE_TEXT_HTML}, Item(text, htmlText));
}

ClipData* ClipData::newIntent(const std::string& label, const Intent* intent) {
    return new ClipData(label, {ClipDescription::MIMETYPE_TEXT_INTENT}, Item(intent));
}

ClipData* ClipData::newRawUri(const std::string& label, const Uri* uri) {
    return new ClipData(label, {ClipDescription::MIMETYPE_TEXT_URILIST}, Item(uri));
}

const ClipDescription& ClipData::getDescription() const {
    return mClipDescription;
}

void ClipData::addItem(const Item& item) {
    mItems.push_back(item);
}

int ClipData::getItemCount() const {
    return (int)mItems.size();
}

const ClipData::Item& ClipData::getItemAt(int index) const {
    return mItems[index];
}

void ClipData::setItemAt(int index, const Item& item) {
    mItems[index] = item;
}

std::string ClipData::toString() const {
    std::string out = "ClipData{ ";
    out += mClipDescription.toString();
    out += " ";
    for (const auto& item : mItems) {
        out += item.toString();
        out += " ";
    }
    out += "}";
    return out;
}

}//namespace cdroid
