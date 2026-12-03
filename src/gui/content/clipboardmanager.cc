/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipboardManager (android-36, Apache 2.0).
 *********************************************************************************/
#include <content/clipboardmanager.h>
#include <porting/cdlog.h>

namespace cdroid{

ClipboardManager& ClipboardManager::getInstance() {
    static ClipboardManager instance;
    return instance;
}

/* AOSP's service stores its own copy (the binder marshals the clip across);
 * the in-process port copies too, so a later mutation of the caller's ClipData
 * never retroactively edits the clipboard. */
void ClipboardManager::setPrimaryClip(const ClipData& clip) {
    delete mPrimaryClip;
    mPrimaryClip = new ClipData(clip);
    reportPrimaryClipChanged();
}

void ClipboardManager::clearPrimaryClip() {
    delete mPrimaryClip;
    mPrimaryClip = nullptr;
    reportPrimaryClipChanged();
}

const ClipData* ClipboardManager::getPrimaryClip() const {
    return mPrimaryClip;
}

bool ClipboardManager::hasPrimaryClip() const {
    return mPrimaryClip != nullptr;
}

/* ClipboardManager.java:300-317 + :377-393: the add/remove pair manages the
 * registration; the port has no service listener to hook, so only the local
 * list runs. CallbackBase compares by the shared functor slot. */
void ClipboardManager::addPrimaryClipChangedListener(const OnPrimaryClipChangedListener& listener) {
    for (auto& l : mPrimaryClipChangedListeners) {
        if (l == nullptr) { l = listener; return; }   // reuse a removed slot
    }
    mPrimaryClipChangedListeners.push_back(listener);
}

void ClipboardManager::removePrimaryClipChangedListener(const OnPrimaryClipChangedListener& listener) {
    for (auto it = mPrimaryClipChangedListeners.begin();
         it != mPrimaryClipChangedListeners.end(); ++it) {
        if (*it == listener) {
            *it = nullptr;   // tombstone; reused by add
            return;
        }
    }
}

void ClipboardManager::reportPrimaryClipChanged() {
    // AOSP posts to a handler; every caller so far is on the looper already.
    for (auto& l : mPrimaryClipChangedListeners) {
        if (l) l();
    }
}

CharSequence* ClipboardManager::getText() const {
    if (mPrimaryClip != nullptr && mPrimaryClip->getItemCount() > 0) {
        return mPrimaryClip->getItemAt(0).coerceToText(nullptr);
    }
    return nullptr;
}

void ClipboardManager::setText(const CharSequence* text) {
    setPrimaryClip(*ClipData::newPlainText(std::string(), text));
}

bool ClipboardManager::hasText() const {
    if (mPrimaryClip == nullptr || mPrimaryClip->getItemCount() == 0) return false;
    const ClipData::Item& item = mPrimaryClip->getItemAt(0);
    if (item.getText() != nullptr) return !item.getText()->toUTF8().empty();
    // AOSP's service coerces the clip; a bare uri/intent item is not text.
    return false;
}

}//namespace cdroid
