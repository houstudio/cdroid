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
#include <content/fontresourcesparser.h>
#include <content/resources.h>
#include <content/typedarray.h>
#include <core/typeface.h>          // Typeface::RESOLVE_BY_FONT_TABLE
#include <core/xmlpullparser.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <cdlog.h>
#include <stdexcept>

namespace cdroid{
using namespace cdroid::internal;

// AOSP FontResourcesParser.parse: advance to the first START_TAG (throws on
// a document with none — AOSP XmlPullParserException).
std::unique_ptr<FontResourcesParser::FamilyResourceEntry> FontResourcesParser::parse(
        XmlPullParser* parser, const Resources* resources) {
    int type;
    while (((type = parser->next()) != XmlPullParser::START_TAG)
            && (type != XmlPullParser::END_DOCUMENT)) {
        // Empty loop.
    }
    if (type != XmlPullParser::START_TAG) {
        throw std::runtime_error("No start tag found");
    }
    // AOSP readFamilies: only a <font-family> root is a family document.
    if (parser->getName() != "font-family") {
        LOGE("Failed to find font-family tag");
        return nullptr;
    }
    return readFamily(parser, resources);
}

// AOSP readFamily: the provider flavor is distinguished by
// fontProviderAuthority/Package/Query all being set; anything else is the
// file flavor (a list of <font> children). A family with no usable <font>
// children yields null.
std::unique_ptr<FontResourcesParser::FamilyResourceEntry> FontResourcesParser::readFamily(
        XmlPullParser* parser, const Resources* resources) {
    auto array = resources->obtainAttributes(parser, R::styleable::FontFamily);
    const std::string authority = array->getString(R::styleable::FontFamily_fontProviderAuthority);
    const std::string providerPackage = array->getString(R::styleable::FontFamily_fontProviderPackage);
    const std::string query = array->getString(R::styleable::FontFamily_fontProviderQuery);
    const int certsId = array->getResourceId(R::styleable::FontFamily_fontProviderCerts, 0);
    const std::string systemFontFamilyName =
            array->getString(R::styleable::FontFamily_fontProviderSystemFontFamily);
    array.reset();
    if (!authority.empty() && !providerPackage.empty() && !query.empty()) {
        while (parser->next() != XmlPullParser::END_TAG) {
            skip(parser);
        }
        return std::make_unique<ProviderResourceEntry>(
                authority, providerPackage, query, certsId, systemFontFamilyName);
    }
    std::vector<FontFileResourceEntry> fonts;
    while (parser->next() != XmlPullParser::END_TAG) {
        if (parser->getEventType() != XmlPullParser::START_TAG) continue;
        if (parser->getName() == "font") {
            const auto entry = readFont(parser, resources);
            if (entry) fonts.push_back(std::move(*entry));
        } else {
            skip(parser);
        }
    }
    if (fonts.empty()) {
        return nullptr;
    }
    return std::make_unique<FontFamilyFilesResourceEntry>(std::move(fonts));
}

// AOSP readFont: defaults per attribute — weight/style resolve through the
// font's own tables (-1), ttcIndex 0; a <font> without android:font is
// unusable and dropped (null).
std::unique_ptr<FontResourcesParser::FontFileResourceEntry> FontResourcesParser::readFont(
        XmlPullParser* parser, const Resources* resources) {
    auto array = resources->obtainAttributes(parser, R::styleable::FontFamilyFont);
    const int weight = array->getInt(R::styleable::FontFamilyFont_fontWeight,
            Typeface::RESOLVE_BY_FONT_TABLE);
    const int italic = array->getInt(R::styleable::FontFamilyFont_fontStyle,
            FontFileResourceEntry::RESOLVE_BY_FONT_TABLE);
    const std::string variationSettings =
            array->getString(R::styleable::FontFamilyFont_fontVariationSettings);
    const int ttcIndex = array->getInt(R::styleable::FontFamilyFont_ttcIndex, 0);
    const std::string filename = array->getString(R::styleable::FontFamilyFont_font);
    array.reset();
    while (parser->next() != XmlPullParser::END_TAG) {
        skip(parser);
    }
    if (filename.empty()) {
        return nullptr;
    }
    return std::make_unique<FontFileResourceEntry>(filename, weight, italic,
            variationSettings, ttcIndex);
}

// AOSP skip: consume the remainder of the current element (depth walk).
void FontResourcesParser::skip(XmlPullParser* parser) {
    int depth = 1;
    while (depth > 0) {
        switch (parser->next()) {
        case XmlPullParser::START_TAG:
            depth++;
            break;
        case XmlPullParser::END_TAG:
            depth--;
            break;
        default:
            break;
        }
    }
}

}//endof namespace
