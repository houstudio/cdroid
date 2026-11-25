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
#ifndef __CDROID_EDITTEXT_PREFERENCE_H__
#define __CDROID_EDITTEXT_PREFERENCE_H__
#include <core/cdroidefs.h>

#include <preference/dialogpreference.h>

namespace cdroid {

class EditText;
class Parcel;

/**
 * Port of androidx.preference.EditTextPreference — a DialogPreference that
 * shows an EditText in the dialog. This preference saves a string value.
 */
class CDROID_PUBLIC_API EditTextPreference : public DialogPreference {
public:
    /**
     * Interface definition for a callback to be invoked when the
     * corresponding dialog view for this preference is bound.
     *
     * CallbackBase value type — android's implementers implement the
     * interface; here it is assigned a lambda.
     */
    using OnBindEditTextListener = CallbackBase<void, EditText&>;

    /**
     * A simple SummaryProvider implementation for an EditTextPreference. If
     * no value has been set, the summary displayed will be 'Not set',
     * otherwise the summary displayed will be the value set for this
     * preference.
     *
     * android: a singleton subclass of Preference.SummaryProvider with
     * getInstance(); now a CallbackBase factory returning the provider by value.
     */
    static Preference::SummaryProvider SimpleSummaryProvider();

    EditTextPreference(Context& context);
    EditTextPreference(Context& context, const AttributeSet& attrs);
    EditTextPreference(Context& context, const AttributeSet& attrs, int defStyleAttr);
    EditTextPreference(Context& context, const AttributeSet& attrs,
            int defStyleAttr, int defStyleRes);
    ~EditTextPreference() override;

    /** Saves the text to the current data storage. */
    void setText(const std::string& text);

    /** Gets the text from the current data storage. */
    std::string getText() const;

    /**
     * Returns the EditText widget that will be shown in the dialog.
     *
     * Framework android.preference API (EditTextPreference.java:191-193);
     * the androidx shape binds the dialog layout's own EditText instead -
     * this member keeps the framework surface present.
     */
    EditText* getEditText();

    any onGetDefaultValue(const TypedArray& a, int index) override;
    void onSetInitialValue(const any& defaultValue) override;
    bool shouldDisableDependents() const override;

    void setOnBindEditTextListener(const OnBindEditTextListener& onBindEditTextListener);
    OnBindEditTextListener getOnBindEditTextListener() const;

    std::string getPreferenceClassName() const override { return "EditTextPreference"; }

    class CDROID_PUBLIC_API SavedState : public Preference::BaseSavedState {
    public:
        std::string mText;
        SavedState(Parcel& source);
        SavedState(Parcelable* superState);
        void writeToParcel(Parcel& dest, int flags) override;
    };

protected:
    Parcelable* onSaveInstanceState() override;
    void onRestoreInstanceState(Parcelable* state) override;

private:
    std::string mText;
    /** The edit text shown in the dialog (framework API, 36:60). */
    EditText* mEditText;
    OnBindEditTextListener mOnBindEditTextListener;
};

} // namespace cdroid

#endif // __CDROID_EDITTEXT_PREFERENCE_H__
