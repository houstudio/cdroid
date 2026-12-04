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
#ifndef __CDROID_EDITVIEW_H__
#define __CDROID_EDITVIEW_H__
#include <core/cdroidefs.h>
#include <widget/textview.h>

namespace cdroid{

class CDROID_PUBLIC_API EditText:public TextView{
protected:
    bool getDefaultEditable()const override;
    // android-36 EditText.getDefaultMovementMethod (EditText.java:197):
    // ArrowKeyMovementMethod — the ctor installs it through here.
    MovementMethod* getDefaultMovementMethod()const override;
    int commitText(const std::wstring&ws)override;
public:
    /* Inline composing (InputConnection.setComposingText family) - Editor
     * owns the region. NOT View virtuals: composing is an editor-only
     * concept, the IME dispatch site casts to EditText. */
    void setComposingText(const std::wstring&ws);
    void finishComposingText();
    EditText(Context*ctx);
    EditText(Context*ctx,const AttributeSet*attrs);
    EditText(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    // Java EditText inherits TextView's unary setText doors; C++ name hiding
    // drops them (a bare setText(nullptr) then resolved through a user-defined
    // string conversion — ambiguous once the u16 door exists). Re-expose the
    // two CharSequence doors as forwarders — the EDITABLE forcing survives:
    // they route through the 2-arg virtual, which EditText overrides.
    void setText(const CharSequence& txt);
    void setText(CharSequence* txt)override;
    void setText(const std::string&txt)override;
    void setText(const std::u16string&txt)override;
    void setPattern(const std::string&pattern);
    void setSelection(int start, int stop);
    void setSelection(int index);
    void selectAll();
    void extendSelection(int index);
    /* AOSP EditText.getFreezesText (EditText.java:154): hard-true — an
     * EditText always freezes its text, so setFreezesText(false) is a no-op
     * (the EditTextTest round-trips ride exactly that). */
    bool getFreezesText()const override;
    void setEllipsize(TextUtils::TruncateAt ellipsis)override;
    void setText(CharSequence* text, BufferType type)override;
    Editable& getText() override;
    std::string getAccessibilityClassName()const override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
};

}//endof cdroid

#endif
