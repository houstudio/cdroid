/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipDescription (android-36, Apache 2.0).
 *********************************************************************************/
#include <content/clipdescription.h>

namespace cdroid{

ClipDescription::ClipDescription(const std::string& label, const std::vector<std::string>& mimeTypes)
    : mLabel(label), mMimeTypes(mimeTypes) {
}

/* ClipDescription.java:236-254, verbatim translation. */
bool ClipDescription::compareMimeTypes(const std::string& concreteType, const std::string& desiredType) {
    const size_t typeLength = desiredType.length();
    if (typeLength == 3 && desiredType == "*/*") {
        return true;
    }
    const size_t slashpos = desiredType.find('/');
    if (slashpos > 0 && slashpos != std::string::npos) {
        if (typeLength == slashpos + 2 && desiredType[slashpos + 1] == '*') {
            if (desiredType.compare(0, slashpos + 1, concreteType, 0, slashpos + 1) == 0) {
                return true;
            }
        } else if (desiredType == concreteType) {
            return true;
        }
    }
    return false;
}

void ClipDescription::setTimestamp(long timeStamp) {
    mTimestamp = timeStamp;
}

long ClipDescription::getTimestamp() const {
    return mTimestamp;
}

const std::string& ClipDescription::getLabel() const {
    return mLabel;
}

/* ClipDescription.java:293-301. */
bool ClipDescription::hasMimeType(const std::string& mimeType) const {
    for (const auto& type : mMimeTypes) {
        if (compareMimeTypes(type, mimeType)) return true;
    }
    return false;
}

int ClipDescription::getMimeTypeCount() const {
    return (int)mMimeTypes.size();
}

std::string ClipDescription::getMimeType(int index) const {
    return (index >= 0 && index < (int)mMimeTypes.size()) ? mMimeTypes[index] : std::string();
}

std::vector<std::string> ClipDescription::filterMimeTypes(const std::string& mimeType) const {
    std::vector<std::string> out;
    for (const auto& type : mMimeTypes) {
        if (compareMimeTypes(type, mimeType)) out.push_back(type);
    }
    return out;
}

bool ClipDescription::isStyledText() const {
    return mIsStyledText;
}

void ClipDescription::setIsStyledText(bool styledText) {
    mIsStyledText = styledText;
}

ClipDescription::ClassificationStatus ClipDescription::getClassificationStatus() const {
    return mClassificationStatus;
}

void ClipDescription::setClassificationStatus(ClassificationStatus status) {
    mClassificationStatus = status;
}

std::string ClipDescription::toString() const {
    std::string out = "ClipDescription{";
    out += mLabel;
    out += " ";
    for (size_t i = 0; i < mMimeTypes.size(); i++) {
        if (i) out += " ";
        out += mMimeTypes[i];
    }
    out += "}";
    return out;
}

bool ClipDescription::operator==(const ClipDescription& o) const {
    return mLabel == o.mLabel && mMimeTypes == o.mMimeTypes;
}

}//namespace cdroid
