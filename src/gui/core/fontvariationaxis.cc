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
#include <core/fontvariationaxis.h>
#include <cstdlib>
#include <cctype>
#include <stdexcept>

namespace cdroid{

FontVariationAxis::FontVariationAxis(const std::string& tagString, float styleValue)
        : mStyleValue(styleValue) {
    // AOSP ctor: TAG_PATTERN "[ -~]{4}"
    const bool valid = tagString.size() == 4 && [this,&tagString]{
        for (char c : tagString) {
            if (c < 0x20 || c > 0x7E) return false;
        }
        return true;
    }();
    if (!valid) throw std::invalid_argument("Illegal tag pattern: " + tagString);
    mTag = makeTag(tagString);
    mTagString = tagString;
}

int FontVariationAxis::getOpenTypeTagValue() const { return mTag; }
const std::string& FontVariationAxis::getTag() const { return mTagString; }
float FontVariationAxis::getStyleValue() const { return mStyleValue; }

std::string FontVariationAxis::toString() const {
    return "'" + mTagString + "' " + std::to_string(mStyleValue);
}

int FontVariationAxis::makeTag(const std::string& tagString) {
    return ((int)(unsigned char)tagString[0] << 24) | ((int)(unsigned char)tagString[1] << 16)
            | ((int)(unsigned char)tagString[2] << 8) | (int)(unsigned char)tagString[3];
}

std::string FontVariationAxis::toFontVariationSettings(const std::vector<FontVariationAxis>& axes) {
    // AOSP toFontVariationSettings: "'tag' value" joined with ", ".
    std::string b;
    for (size_t i = 0; i < axes.size(); i++) {
        if (i > 0) b += ", ";
        b += axes[i].toString();
    }
    return b;
}

// AOSP fromFontVariationSettings, line by line: skip whitespace, a tag is
// four chars wrapped in matching single/double quotes, then a float up to
// the next ',' (or end). Note AOSP's loop bug-for-bug: `length < i + 6`
// (the literal, not i+5+1) bounds the tag check.
std::vector<FontVariationAxis> FontVariationAxis::fromFontVariationSettings(const std::string& settings) {
    if (settings.empty()) return {};
    std::vector<FontVariationAxis> axisList;
    const size_t length = settings.length();
    for (size_t i = 0; i < length; i++) {
        const char c = settings[i];
        if (isspace((unsigned char)c)) continue;
        if (!(c == '\'' || c == '"') || length < i + 6 || settings[i + 5] != c) {
            throw std::invalid_argument("Tag should be wrapped with double or single quote: " + settings);
        }
        const std::string tagString = settings.substr(i + 1, 4);

        i += 6;  // Move to end of tag.
        size_t endOfValueString = settings.find(',', i);
        if (endOfValueString == std::string::npos) endOfValueString = length;
        // AOSP Float.parseFloat ignores leading/trailing whitespace and
        // throws NumberFormatException on garbage; strtof + full-token check
        // is the C++ equivalent (errno/next-char validated).
        const std::string valueStr = settings.substr(i, endOfValueString - i);
        char* end = nullptr;
        const float value = strtof(valueStr.c_str(), &end);
        bool ok = end != valueStr.c_str();
        while (end && ok && *end != '\0' && isspace((unsigned char)*end)) end++;
        if (!ok || end == nullptr || *end != '\0') {
            throw std::invalid_argument("Failed to parse float string: " + valueStr);
        }
        axisList.emplace_back(tagString, value);
        i = endOfValueString;
    }
    return axisList;
}

}//endof namespace
