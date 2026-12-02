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
#ifndef __FONT_VARIATION_AXIS_H__
#define __FONT_VARIATION_AXIS_H__
#include <core/cdroidefs.h>
#include <string>
#include <vector>

namespace cdroid{
// android.graphics.fonts.FontVariationAxis (public API since 21): one
// OpenType variable-font axis ('wdth', 'wght', ...) plus its style value.
class CDROID_PUBLIC_API FontVariationAxis{
public:
    // AOSP ctor: the tag must be exactly four chars in U+0020..U+007E
    // (invalid -> IllegalArgumentException; here std::invalid_argument).
    FontVariationAxis(const std::string& tagString, float styleValue);

    int getOpenTypeTagValue() const;
    const std::string& getTag() const;
    float getStyleValue() const;
    std::string toString() const;

    // AOSP makeTag: pack four chars big-endian ('wdth' -> 0x77647468).
    static int makeTag(const std::string& tagString);

    // AOSP fromFontVariationSettings: parse "'tag' value[, 'tag' value ...]".
    // Returns an empty vector for a null/empty/whitespace-only string (AOSP
    // null); malformed input throws std::invalid_argument (AOSP
    // IllegalArgumentException).
    static std::vector<FontVariationAxis> fromFontVariationSettings(const std::string& settings);
    // AOSP toFontVariationSettings: serialize axes back to the settings
    // string ("'tag' value" joined with ", ").
    static std::string toFontVariationSettings(const std::vector<FontVariationAxis>& axes);
private:
    int mTag;
    std::string mTagString;
    float mStyleValue;
};
}//endof namespace
#endif
