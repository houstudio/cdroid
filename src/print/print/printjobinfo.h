/*********************************************************************************
 * Port of android.print.PrintJobInfo (android-35). A snapshot of the state of
 * a print job: id, label, target printer, state, copies, pages, attributes,
 * document info, progress and advanced (printer specific) options. The
 * Parcelable marshalling is not ported.
 *
 * CDROID seams:
 *  - The advanced options Bundle becomes two typed maps (string + int);
 *    hasAdvancedOption covers both, getAdvancedStringOption returns null when
 *    absent (the Java @Nullable String) and getAdvancedIntOption returns 0.
 *  - @Nullable object members (id, printerId, attributes, documentInfo) map
 *    to owned const pointers, deep-copied on copy; nullable strings map to
 *    empty std::strings (house idiom).
 *  - The @StringRes status variant keeps its fields, but getStatus(PackageManager)
 *    is dropped — no PackageManager in the value types.
 *  - The Builder carries the spooler-side @hide setters the module plan asked
 *    for (setName/setState/setDocumentInfo/setPrinterId/setTag) alongside the
 *    upstream Builder surface; like upstream's, they return void.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTJOBINFO_H__
#define __CDROID_PRINT_PRINTJOBINFO_H__

#include <print/pagerange.h>
#include <print/printattributes.h>
#include <print/printdocumentinfo.h>
#include <print/printjobid.h>
#include <print/printerid.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace cdroid {
namespace print {

class PrintJobInfo final {
public:
    /** @hide Constant for matching any print job state. */
    static const int32_t STATE_ANY = -1;
    /** @hide Constant for matching any print job state visible to clients. */
    static const int32_t STATE_ANY_VISIBLE_TO_CLIENTS = -2;
    /** @hide Constant for matching any active print job state. */
    static const int32_t STATE_ANY_ACTIVE = -3;
    /** @hide Constant for matching any scheduled, i.e. delivered to a print service, state. */
    static const int32_t STATE_ANY_SCHEDULED = -4;

    /**
     * Print job state: The print job is being created but not yet ready to
     * be printed.
     * <p>
     * Next valid states: STATE_QUEUED
     * </p>
     */
    static const int32_t STATE_CREATED = 1;

    /**
     * Print job state: The print jobs is created, it is ready to be printed
     * and should be processed.
     * <p>
     * Next valid states: STATE_STARTED, STATE_FAILED, STATE_CANCELED
     * </p>
     */
    static const int32_t STATE_QUEUED = 2;

    /**
     * Print job state: The print job is being printed.
     * <p>
     * Next valid states: STATE_COMPLETED, STATE_FAILED, STATE_CANCELED,
     * STATE_BLOCKED
     * </p>
     */
    static const int32_t STATE_STARTED = 3;

    /**
     * Print job state: The print job is blocked.
     * <p>
     * Next valid states: STATE_FAILED, STATE_CANCELED, STATE_STARTED
     * </p>
     */
    static const int32_t STATE_BLOCKED = 4;

    /**
     * Print job state: The print job is successfully printed.
     * This is a terminal state.
     * <p>
     * Next valid states: None
     * </p>
     */
    static const int32_t STATE_COMPLETED = 5;

    /**
     * Print job state: The print job was printing but printing failed.
     * <p>
     * Next valid states: STATE_CANCELED, STATE_STARTED
     * </p>
     */
    static const int32_t STATE_FAILED = 6;

    /**
     * Print job state: The print job is canceled.
     * This is a terminal state.
     * <p>
     * Next valid states: None
     * </p>
     */
    static const int32_t STATE_CANCELED = 7;

    /** @hide */
    PrintJobInfo();

    /** @hide Copy constructor — Java's PrintJobInfo(other). */
    PrintJobInfo(const PrintJobInfo& other);

    PrintJobInfo& operator=(const PrintJobInfo& other);
    ~PrintJobInfo();

    /** Gets the unique print job id, or null. */
    const PrintJobId* getId() const;

    /** @hide Sets the unique print job id. */
    void setId(const PrintJobId& id);

    /** Gets the human readable job label. */
    const std::string& getLabel() const;

    /** @hide Sets the human readable job label. */
    void setLabel(const std::string& label);

    /** Gets the unique target printer id, or null. */
    const PrinterId* getPrinterId() const;

    /** @hide Sets the unique target printer id. */
    void setPrinterId(const PrinterId& printerId);

    /** @hide Gets the name of the target printer (empty when unset). */
    const std::string& getPrinterName() const;

    /** @hide Sets the name of the target printer. */
    void setPrinterName(const std::string& printerName);

    /**
     * Gets the current job state.
     *
     * @see #STATE_CREATED
     * @see #STATE_QUEUED
     * @see #STATE_STARTED
     * @see #STATE_COMPLETED
     * @see #STATE_BLOCKED
     * @see #STATE_FAILED
     * @see #STATE_CANCELED
     */
    int32_t getState() const;

    /** @hide Sets the current job state. */
    void setState(int32_t state);

    /**
     * @hide Sets the progress of the print job.
     *
     * @throws std::invalid_argument if progress is outside [0, 1].
     */
    void setProgress(float progress);

    /**
     * @hide Sets the status of the print job (a plain string; resets the
     * string-resource variant).
     */
    void setStatus(const std::string& status);

    /**
     * @hide Sets the status of the print job as a string resource belonging
     * to appPackageName (no PackageManager resolution here — the fields ride
     * along for the UI layer).
     */
    void setStatus(int32_t statusRes, const std::string& appPackageName);

    /** @hide Gets the owning application id. */
    int32_t getAppId() const;

    /** @hide Sets the owning application id. */
    void setAppId(int32_t appId);

    /** @hide Gets the optional tag assigned by a print service (empty when unset). */
    const std::string& getTag() const;

    /** @hide Sets the optional tag assigned by a print service. */
    void setTag(const std::string& tag);

    /** Gets the wall time in milliseconds when this print job was created. */
    int64_t getCreationTime() const;

    /**
     * @hide Sets the wall time in milliseconds when this print job was created.
     *
     * @throws std::invalid_argument if creationTime is negative.
     */
    void setCreationTime(int64_t creationTime);

    /** Gets the number of copies, or zero if not set. */
    int32_t getCopies() const;

    /**
     * @hide Sets the number of copies.
     *
     * @throws std::invalid_argument if copyCount is less than one.
     */
    void setCopies(int32_t copyCount);

    /** Gets the included pages (empty when not set). */
    const std::vector<PageRange>& getPages() const;

    /** @hide Sets the included pages. */
    void setPages(const std::vector<PageRange>& pageRanges);

    /** Gets the print job attributes, or null when not set. */
    const PrintAttributes* getAttributes() const;

    /** @hide Sets the print job attributes. */
    void setAttributes(const PrintAttributes& attributes);

    /** @hide Gets the info describing the printed document, or null. */
    const PrintDocumentInfo* getDocumentInfo() const;

    /** @hide Sets the info describing the printed document. */
    void setDocumentInfo(const PrintDocumentInfo& info);

    /** @hide Gets whether this print is being cancelled. */
    bool isCancelling() const;

    /** @hide Sets whether this print is being cancelled. */
    void setCancelling(bool cancelling);

    /** @hide If the print job is actively processed, i.e. the device needs to stay on. */
    bool shouldStayAwake() const;

    /**
     * Gets whether this job has a given advanced (printer specific) print
     * option.
     */
    bool hasAdvancedOption(const std::string& key) const;

    /**
     * Gets the value of an advanced (printer specific) print option, or null
     * if not set (or set as an int).
     */
    const std::string* getAdvancedStringOption(const std::string& key) const;

    /**
     * Gets the value of an advanced (printer specific) print option, or zero
     * if not set (or set as a string).
     */
    int32_t getAdvancedIntOption(const std::string& key) const;

    /** @hide CDROID seam: the string-valued advanced options (Java: Bundle). */
    const std::map<std::string, std::string>& getAdvancedStringOptions() const;

    /** @hide CDROID seam: the int-valued advanced options (Java: Bundle). */
    const std::map<std::string, int32_t>& getAdvancedIntOptions() const;

    std::string toString() const;

    /** @hide */
    static std::string stateToString(int32_t state);

    /**
     * @hide Get the progress that has been made printing this job, or -1 if
     * not set.
     */
    float getProgress() const;

    /** @hide Get the plain-string status of this job (empty when unset). */
    const std::string& getStatus() const;

    /**
     * Builder for creating a PrintJobInfo.
     */
    class Builder {
    public:
        /**
         * Constructor.
         *
         * @param prototype Prototype to use as a starting point. Can be null.
         */
        explicit Builder(const PrintJobInfo* prototype);

        Builder(const Builder& other);
        Builder& operator=(const Builder& other);
        ~Builder();

        /** Sets the number of copies. */
        void setCopies(int32_t copies);

        /** Sets the print job attributes. */
        void setAttributes(const PrintAttributes& attributes);

        /** Sets the included pages. */
        void setPages(const std::vector<PageRange>& pages);

        /**
         * @hide Sets the progress of the print job.
         *
         * @throws std::invalid_argument if progress is outside [0, 1].
         */
        void setProgress(float progress);

        /** @hide Sets the status of the print job (can be empty to clear). */
        void setStatus(const std::string& status);

        /**
         * Puts an advanced (printer specific) option. (Java only null-checks
         * the key; a C++ string cannot be null, so no check remains.)
         */
        void putAdvancedOption(const std::string& key, const std::string& value);

        /** Puts an advanced (printer specific) int option. */
        void putAdvancedOption(const std::string& key, int32_t value);

        /* CDROID seam: the spooler-side @hide PrintJobInfo setters, exposed
         * on the Builder per the module plan (upstream's Builder has none of
         * these; like upstream's setters they return void). */

        /** Sets the human readable job label (@hide PrintJobInfo.setLabel). */
        void setName(const std::string& name);

        /** Sets the current job state (@hide PrintJobInfo.setState). */
        void setState(int32_t state);

        /** Sets the info describing the printed document (@hide). */
        void setDocumentInfo(const PrintDocumentInfo& info);

        /** Sets the unique target printer id (@hide PrintJobInfo.setPrinterId). */
        void setPrinterId(const PrinterId& printerId);

        /** Sets the optional tag assigned by a print service (@hide). */
        void setTag(const std::string& tag);

        /** Creates a new PrintJobInfo instance (a value copy of the prototype). */
        PrintJobInfo build() const;

    private:
        /* Java: new PrintJobInfo(prototype); pointer because the enclosing
         * type is incomplete inside its own nested class. Owned. */
        PrintJobInfo* mPrototype;
    };

private:
    const PrintJobId* mId = nullptr;             // The unique print job id.
    std::string mLabel;                          // The human readable print job label.
    const PrinterId* mPrinterId = nullptr;       // The unique id of the printer.
    std::string mPrinterName;                    // The name of the printer - internally used.
    int32_t mState = 0;                          // The state of the print job.
    int32_t mAppId = 0;                          // The id of the app that created the job.
    std::string mTag;                            // Optional tag assigned by a print service.
    int64_t mCreationTime = 0;                   // The wall time when the print job was created.
    int32_t mCopies = 1;                         // How many copies to print.
    std::vector<PageRange> mPageRanges;          // The pages to print.
    const PrintAttributes* mAttributes = nullptr; // The print job attributes.
    const PrintDocumentInfo* mDocumentInfo = nullptr; // Info about the printed document.
    float mProgress = -1.0f;                     // The progress made, or -1 if not set.
    std::string mStatus;                         // A short string describing the status of this job.
    int32_t mStatusRes = 0;                      // A string resource describing the status.
    std::string mStatusResAppPackageName;        // The app the status resource belongs to.
    bool mCanceling = false;                     // Whether we are trying to cancel this job.

    /* Advanced printer specific options (Java: a single Bundle). */
    std::map<std::string, std::string> mAdvancedStringOptions;
    std::map<std::string, int32_t> mAdvancedIntOptions;
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTJOBINFO_H__
