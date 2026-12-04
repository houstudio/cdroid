/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP android.content.ClipDescription (android-36, Apache 2.0).
 * Unwired delivery: no Context service seam references this type yet; the
 * text-classification (TextLinks) and shortcut/task extras are elided until
 * their host subsystems land.
 *********************************************************************************/
#ifndef CDROID_CLIPDESCRIPTION_H
#define CDROID_CLIPDESCRIPTION_H

#include <core/cdroidefs.h>
#include <string>
#include <vector>

namespace cdroid{

class CDROID_PUBLIC_API ClipDescription{
public:
    static constexpr const char* MIMETYPE_TEXT_PLAIN       = "text/plain";
    static constexpr const char* MIMETYPE_TEXT_HTML        = "text/html";
    static constexpr const char* MIMETYPE_TEXT_URILIST     = "text/uri-list";
    static constexpr const char* MIMETYPE_TEXT_INTENT      = "text/vnd.android.intent";
    static constexpr const char* MIMETYPE_APPLICATION_ACTIVITY  = "application/vnd.android.activity";
    static constexpr const char* MIMETYPE_APPLICATION_SHORTCUT = "application/vnd.android.shortcut";
    static constexpr const char* MIMETYPE_APPLICATION_TASK      = "application/vnd.android.task";
    static constexpr const char* MIMETYPE_UNKNOWN         = "application/octet-stream";

    /* Classification status of the text content (ClipDescription.java:184-197). */
    enum ClassificationStatus {
        CLASSIFICATION_NOT_COMPLETE  = 1,
        CLASSIFICATION_NOT_PERFORMED = 2,
        CLASSIFICATION_COMPLETE      = 3,
    };

    ClipDescription(const std::string& label, const std::vector<std::string>& mimeTypes);

    /* Java's copy ctor deep-copies the extras; ours hold none yet. */
    ClipDescription(const ClipDescription& o) = default;

    static bool compareMimeTypes(const std::string& concreteType, const std::string& desiredType);

    void setTimestamp(long timeStamp);
    long getTimestamp() const;

    const std::string& getLabel() const;
    bool hasMimeType(const std::string& mimeType) const;

    /** The number of MIME types. */
    int getMimeTypeCount() const;

    /** One of {@link #MIMETYPE_TEXT_...} or the raw type of the data. */
    std::string getMimeType(int index) const;

    /** All MIME types matching the given (possibly pattern) type; empty if none. */
    std::vector<std::string> filterMimeTypes(const std::string& mimeType) const;

    std::string toString() const;

    /* Styled-text marker (the system sets this when a TextView copies spans;
     * CDROID has no system service, so copy sites would). */
    bool isStyledText() const;
    void setIsStyledText(bool styledText);

    /* Text classification status (NOT_PERFORMED until TextClassifier lands). */
    ClassificationStatus getClassificationStatus() const;
    void setClassificationStatus(ClassificationStatus status);

    bool operator==(const ClipDescription& o) const;
    bool operator!=(const ClipDescription& o) const { return !(*this == o); }

private:
    std::string mLabel;
    std::vector<std::string> mMimeTypes;
    long mTimestamp = 0;
    bool mIsStyledText = false;
    ClassificationStatus mClassificationStatus = CLASSIFICATION_NOT_PERFORMED;
};

}//namespace cdroid
#endif
