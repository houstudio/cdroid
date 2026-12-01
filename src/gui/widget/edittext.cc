/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <widget/edittext.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <widget/editor.h>
#include <widget/editorinfo.h>
#include <text/selection.h>
#include <text/method/textkeylistener.h>
#include <text/method/arrowkeymovementmethod.h>
#include <core/inputmethodmanager.h>
#include <text/textutils.h>
#include <porting/cdlog.h>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(EditText, "android.widget.EditText");

EditText::EditText(Context*ctx)
    :EditText(ctx,nullptr){
}

EditText::EditText(Context*ctx,const AttributeSet* attrs):EditText(ctx,attrs,cdroid::internal::R::attr::editTextStyle){
}

EditText::EditText(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :TextView(ctx,pAttrs, defStyleAttr){
    /* AOSP EditText ctor (EditText.java:128-151): the
     * useLocalePreferredLineHeightForMinimum flag DEFAULTS TRUE for EditText
     * unless the styleable explicitly set it (the framework's CompatChanges
     * LINE_HEIGHT_FOR_LOCALE is on for apps targeting recent SDKs). The port
     * read only the XML default (false) - the CTS default-EditText case
     * expected true. */
    if (pAttrs == nullptr) {
        setLocalePreferredLineHeightForMinimumUsed(true);
    }
    // TextView's ctor evaluates virtual getDefaultEditable() while only the
    // base subobject exists, so C++ dispatches statically to TextView's
    // (false) where Java's super() would reach this override (true). Re-apply
    // AOSP TextView's editable branch (TextView.java "else if (editable)":
    // TextKeyListener + TYPE_CLASS_TEXT) here: setKeyListener installs the
    // listener and derives mInputType from it (= TYPE_CLASS_TEXT). The guard
    // keeps the ctor's branch priority — attrs that already configured the
    // editor (inputType/digits/numeric/phone/autotext) are left untouched.
    // Without this mEditor->mInputType stays TYPE_NULL, onCheckIsTextEditor()
    // is false and the soft keyboard never shows on focus.
    if (getInputType() == EditorInfo::TYPE_NULL) {
        // AOSP seeds the default editable listener without latching
        // mListenerChanged (the TextView ctor direct-assigns it; this post-
        // ctor compensation exists because getDefaultEditable's virtual
        // dispatch is not live during the base ctor). setInputType installs
        // the same TextKeyListener through the input-type path, which — like
        // AOSP's ctor seeding — leaves the listener locale-swappable.
        setInputType(EditorInfo::TYPE_CLASS_TEXT);
    }
    setMovementMethod(getDefaultMovementMethod());
    // Android-aligned: an EditText's buffer is Editable from construction via
    // setText(EDITABLE) — not a runtime setEditable() conversion. setText also
    // creates the Editor and syncs mTransformed, so the Layout draws the same
    // buffer Editor edits.
    setText(mText, BufferType::EDITABLE);
}

void EditText::setText(const std::string&txt){
    mBufferType = BufferType::EDITABLE;
    TextView::setText(txt);
}

void EditText::setText(const std::u16string&txt){
    // Same contract as the std::string door above: every EditText setText is
    // EDITABLE (AOSP EditText semantics); without this override the u16 door
    // would store a NORMAL buffer (Editor/selection/IME all assume Editable).
    mBufferType = BufferType::EDITABLE;
    TextView::setText(txt);
}

void EditText::setText(const CharSequence&txt){
    TextView::setText(txt);
}

void EditText::setText(CharSequence*txt){
    TextView::setText(txt);
}

void EditText::setText(CharSequence* text, BufferType type){
    TextView::setText(text, BufferType::EDITABLE);
}

Editable& EditText::getText() {
    CharSequence& text = TextView::getText();
    // This can only happen during construction.
    //if (text == nullptr) { return nullptr; }
    if (dynamic_cast<Editable*>(&text)) {
        return dynamic_cast<Editable&>(text);
    }
    TextView::setText(&text, BufferType::EDITABLE);
    return dynamic_cast<Editable&>(TextView::getText());
}

bool EditText::getDefaultEditable() const{
    return true;
}

MovementMethod* EditText::getDefaultMovementMethod() const {
    // android-36 EditText.java:197-199.
    return ArrowKeyMovementMethod::getInstance();
}

int EditText::commitText(const std::wstring&ws){
    // Editing logic lives in Editor now (it owns the editable buffer + caret).
    if (getEditor()) return getEditor()->commitText(ws);
    return 0;
}

void EditText::setComposingText(const std::wstring&ws){
    if (getEditor()) getEditor()->setComposingText(ws);
}

void EditText::finishComposingText(){
    if (getEditor()) getEditor()->finishComposingText();
}

void EditText::setSelection(int start, int stop) {
    // Android EditText.setSelection:Selection::setSelection(&getText(), start, stop).
    if (Spannable* e = getEditableText()) Selection::setSelection(e, start, stop);
}

void EditText::setSelection(int index) {
    // Android EditText.setSelection(index): Selection.setSelection(getText(), index).
    if (Spannable* e = getEditableText()) Selection::setSelection(e, index);
}

// AOSP EditText.java:154.
bool EditText::getFreezesText()const {
    return true;
}

void EditText::selectAll() {
    // Android EditText.selectAll: Selection::selectAll(&getText());
    if (Spannable* e = getEditableText()) Selection::selectAll(e);
}

void EditText::extendSelection(int index) {
    // Android EditText.extendSelection: Selection.extendSelection(getText(), index).
    if (Spannable* e = getEditableText()) Selection::extendSelection(e, index);
}

void EditText::setEllipsize(TextUtils::TruncateAt ellipsis){
    if (ellipsis == TextUtils::TruncateAt::MARQUEE) {
        throw std::invalid_argument("EditText cannot use MARQUEE ellipsize");
    }
    TextView::setEllipsize(ellipsis);
}

std::string EditText::getAccessibilityClassName()const{
    return "EditText";
}

void EditText::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info){
    TextView::onInitializeAccessibilityNodeInfoInternal(info);
    if (isEnabled()) {
        info.addAction(AccessibilityNodeInfo::ACTION_SET_TEXT);
    }
}
}//end namespace
