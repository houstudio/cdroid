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
#ifndef __FONT_RESOURCES_PARSER_H__
#define __FONT_RESOURCES_PARSER_H__
#include <core/cdroidefs.h>
#include <memory>
#include <string>
#include <vector>

namespace cdroid{

class XmlPullParser;   // core — the merged pull-parser/AttributeSet (Resources::getXml)
class Resources;       // content — obtainAttributes host (AOSP parse(parser, resources))

// android.content.res.FontResourcesParser (@hide): parser for xml font
// resources — the <font-family> documents under res/font that R.font ids
// with an .xml value resolve to. One FamilyResourceEntry per document.
class CDROID_PUBLIC_API FontResourcesParser{
public:
    // A class represents single entry of font-family in xml file.
    class CDROID_PUBLIC_API FamilyResourceEntry{
    public:
        virtual ~FamilyResourceEntry() = default;
    };

    // A class represents font provider based font-family element in xml file.
    class CDROID_PUBLIC_API ProviderResourceEntry : public FamilyResourceEntry{
    public:
        ProviderResourceEntry(const std::string& authority, const std::string& pkg,
                const std::string& query, int certsId,
                const std::string& systemFontFamilyName)
            : mProviderAuthority(authority), mProviderPackage(pkg), mQuery(query)
            , mCertsId(certsId), mSystemFontFamilyName(systemFontFamilyName) {}
        const std::string& getAuthority() const { return mProviderAuthority; }
        const std::string& getPackage() const { return mProviderPackage; }
        const std::string& getQuery() const { return mQuery; }
        // The @array certs resource id, unresolved (AOSP resolves to string
        // sets for FontsContract identity checks — no FontsContract in the
        // port; the id rides along for a future port).
        int getCertsId() const { return mCertsId; }
        const std::string& getSystemFontFamilyName() const { return mSystemFontFamilyName; }
    private:
        std::string mProviderAuthority;
        std::string mProviderPackage;
        std::string mQuery;
        int mCertsId;
        std::string mSystemFontFamilyName;
    };

    // A class represents font element in xml file which points a file in resource.
    class CDROID_PUBLIC_API FontFileResourceEntry{
    public:
        static constexpr int RESOLVE_BY_FONT_TABLE = -1;
        static constexpr int UPRIGHT = 0;
        static constexpr int ITALIC = 1;

        FontFileResourceEntry(const std::string& fileName, int weight, int italic,
                const std::string& variationSettings, int ttcIndex)
            : mFileName(fileName), mWeight(weight), mItalic(italic)
            , mVariationSettings(variationSettings), mTtcIndex(ttcIndex) {}
        const std::string& getFileName() const { return mFileName; }
        int getWeight() const { return mWeight; }
        int getItalic() const { return mItalic; }
        const std::string& getVariationSettings() const { return mVariationSettings; }
        int getTtcIndex() const { return mTtcIndex; }
    private:
        std::string mFileName;
        int mWeight;
        int mItalic;
        std::string mVariationSettings;
        int mTtcIndex;
    };

    // A class represents file based font-family element in xml file.
    class CDROID_PUBLIC_API FontFamilyFilesResourceEntry : public FamilyResourceEntry{
    public:
        FontFamilyFilesResourceEntry(std::vector<FontFileResourceEntry> entries)
            : mEntries(std::move(entries)) {}
        const std::vector<FontFileResourceEntry>& getEntries() const { return mEntries; }
    private:
        std::vector<FontFileResourceEntry> mEntries;
    };

    // AOSP parse(XmlPullParser, Resources): walks to the first START_TAG and
    // reads the document. Returns null when the root is not <font-family> or
    // the family declares no usable <font> children; throws std::runtime_error
    // (AOSP XmlPullParserException, caught by the ResourcesImpl loader) on
    // malformed input.
    static std::unique_ptr<FamilyResourceEntry> parse(XmlPullParser* parser, const Resources* resources);
private:
    static std::unique_ptr<FamilyResourceEntry> readFamily(XmlPullParser* parser, const Resources* resources);
    static std::unique_ptr<FontFileResourceEntry> readFont(XmlPullParser* parser, const Resources* resources);
    static void skip(XmlPullParser* parser);
};

}//endof namespace
#endif
