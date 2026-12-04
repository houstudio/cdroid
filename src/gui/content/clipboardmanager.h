/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipboardManager (android-36, Apache 2.0).
 * Unwired delivery: Context::getSystemService(CLIPBOARD_SERVICE) does not
 * hand this out yet; TextView's copy/cut/paste stubs stay as they are.
 *
 * Porting note: CDROID has no system_server, so there is no IClipboard binder
 * service. The manager itself IS the service - a process-wide singleton
 * holding the primary clip, exactly the in-process adapter shape of the
 * InputMethodManager port. Every public method keeps the AOSP contract.
 *********************************************************************************/
#ifndef CDROID_CLIPBOARDMANAGER_H
#define CDROID_CLIPBOARDMANAGER_H

#include <core/cdroidefs.h>
#include <core/callbackbase.h>
#include <content/clipdata.h>
#include <vector>

namespace cdroid{

class CDROID_PUBLIC_API ClipboardManager{
public:
    /* ClipboardManager.java:116. CallbackBase: comparable by identity (the
     * shared functor slot), so remove() finds what add() registered. */
    using OnPrimaryClipChangedListener = CallbackBase<void>;

    static ClipboardManager& getInstance();

    void setPrimaryClip(const ClipData& clip);
    void clearPrimaryClip();
    /** The primary clip, or nullptr (the AOSP null on empty clipboard). */
    const ClipData* getPrimaryClip() const;
    bool hasPrimaryClip() const;

    void addPrimaryClipChangedListener(const OnPrimaryClipChangedListener& listener);
    void removePrimaryClipChangedListener(const OnPrimaryClipChangedListener& listener);

    /** ClipboardManager.java:362 (deprecated): getPrimaryClip -> coerce. */
    CharSequence* getText() const;
    /** ClipboardManager.java:373 (deprecated). */
    void setText(const CharSequence* text);
    /** ClipboardManager.java:386 (deprecated). */
    bool hasText() const;

private:
    ClipboardManager() = default;
    ~ClipboardManager() = default;
    void reportPrimaryClipChanged();

    ClipData* mPrimaryClip = nullptr;   // owned deep copy (AOSP's service side copy)
    std::vector<OnPrimaryClipChangedListener> mPrimaryClipChangedListeners;
};

}//namespace cdroid
#endif
