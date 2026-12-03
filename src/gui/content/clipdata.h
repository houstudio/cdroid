/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipData (android-36, Apache 2.0).
 * Unwired delivery: no Context service seam references this type yet.
 *
 * Porting notes:
 *  - Item's text is an owned CharSequence* (the port's setText convention:
 *    ownership transfers in). Uri/Intent are borrowed pointers (AOSP holds
 *    them by reference too).
 *  - TextLinks / ActivityInfo / IntentSender / Builder are elided: their
 *    host subsystems (TextClassifier, IntentSender) are not ported.
 *  - coerceToText's ContentResolver leg (open the URI as a text stream) has
 *    no resolver in the port; it degrades to the URI-as-string fallback,
 *    exactly the shape AOSP itself takes for non-content: schemes.
 *********************************************************************************/
#ifndef CDROID_CLIPDATA_H
#define CDROID_CLIPDATA_H

#include <core/cdroidefs.h>
#include <content/clipdescription.h>
#include <text/charsequence.h>
#include <string>
#include <vector>

namespace cdroid{

class Context;
class Intent;
class Uri;

class CDROID_PUBLIC_API ClipData{
public:
    class Item{
    public:
        Item(const CharSequence* text);                              // Item(CharSequence)
        Item(const CharSequence* text, const std::string& htmlText); // Item(CharSequence, String)
        Item(const Intent* intent);                                  // Item(Intent)
        Item(const Uri* uri);                                        // Item(Uri)
        Item(const CharSequence* text, const Intent* intent, const Uri* uri);      // complex
        Item(const CharSequence* text, const std::string& htmlText,
             const Intent* intent, const Uri* uri);                                 // full form
        Item(const Item& other);        // deep copy (java copy semantics)
        ~Item();
        Item& operator=(const Item& other);

        const CharSequence* getText() const;
        const std::string& getHtmlText() const;
        const Intent* getIntent() const;
        const Uri* getUri() const;

        /** The item's textual representation (ClipData.java:489-571). */
        CharSequence* coerceToText(Context* context) const;
        /** HTML -> styled spans when possible; falls back on plain text. */
        CharSequence* coerceToStyledText(Context* context) const;
        /** HTML form (uri.toHtml), plain htmlText, or null. */
        std::string coerceToHtmlText(Context* context) const;

        std::string toString() const;

    private:
        void copyFrom(const Item& other);
        CharSequence* mText = nullptr;      // owned
        std::string mHtmlText;
        const Intent* mIntent = nullptr;    // borrowed
        const Uri* mUri = nullptr;          // borrowed
    };

    ClipData(const std::string& label, const std::vector<std::string>& mimeTypes, const Item& item);
    ClipData(const ClipDescription& description, const Item& item);
    ClipData(const ClipData& other);
    ~ClipData();
    ClipData& operator=(const ClipData& other);

    static ClipData* newPlainText(const std::string& label, const CharSequence* text);
    static ClipData* newHtmlText(const std::string& label, const CharSequence* text,
            const std::string& htmlText);
    static ClipData* newIntent(const std::string& label, const Intent* intent);
    static ClipData* newRawUri(const std::string& label, const Uri* uri);

    const ClipDescription& getDescription() const;

    /** Add an Item (MIME types are NOT extended - ClipData.java:1101 note). */
    void addItem(const Item& item);
    int getItemCount() const;
    const Item& getItemAt(int index) const;
    void setItemAt(int index, const Item& item);

    std::string toString() const;

private:
    static std::vector<std::string> mimeTypesFor(const std::string& type);
    void copyFrom(const ClipData& other);

    ClipDescription mClipDescription;
    std::vector<Item> mItems;
};

}//namespace cdroid
#endif
