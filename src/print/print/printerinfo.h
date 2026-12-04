/*********************************************************************************
 * Port of android.print.PrinterInfo (android-35). The description of a printer
 * as reported by a print service: id, name, status, description and
 * capabilities. Immutable once built. The Parcelable marshalling is not
 * ported.
 *
 * CDROID seams:
 *  - The @Nullable description maps to an empty std::string (the house
 *    nullability idiom for strings); capabilities map to a const pointer,
 *    null when unset, deep-copied on copy.
 *  - The custom-printer-icon plumbing is reduced to its data fields:
 *    loadIcon(Context) needs PackageManager/Drawable, and the infoIntent
 *    (PendingIntent) is out of scope for the value types — both dropped.
 *    iconResourceId is kept as a plain int placeholder.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTERINFO_H__
#define __CDROID_PRINT_PRINTERINFO_H__

#include <print/printercapabilitiesinfo.h>
#include <print/printerid.h>

#include <cstdint>
#include <functional>
#include <string>

namespace cdroid {
namespace print {

class PrinterInfo final {
public:
    /** Printer status: the printer is idle and ready to print. */
    static const int32_t STATUS_IDLE = 1;

    /** Printer status: the printer is busy printing. */
    static const int32_t STATUS_BUSY = 2;

    /** Printer status: the printer is not available. */
    static const int32_t STATUS_UNAVAILABLE = 3;

    /**
     * Creates a new instance. Java hides this constructor (private — Builder
     * is the construction path); C++ value semantics need it public. The
     * Builder's checks are the validation entry point.
     */
    PrinterInfo(const PrinterId& printerId, const std::string& name, int32_t status,
            int32_t iconResourceId, bool hasCustomPrinterIcon, const std::string& description,
            const PrinterCapabilitiesInfo* capabilities, int32_t customPrinterIconGen);

    PrinterInfo(const PrinterInfo& other);
    PrinterInfo& operator=(const PrinterInfo& other);
    ~PrinterInfo();

    /** Get the globally unique printer id. */
    const PrinterId& getId() const;

    /**
     * Check if the printer has a custom printer icon.
     *
     * @hide
     */
    bool getHasCustomPrinterIcon() const;

    /** Get the printer name. */
    const std::string& getName() const;

    /**
     * Gets the printer status.
     *
     * @see #STATUS_BUSY
     * @see #STATUS_IDLE
     * @see #STATUS_UNAVAILABLE
     */
    int32_t getStatus() const;

    /** Gets the printer description (empty when unset). */
    const std::string& getDescription() const;

    /** Gets the printer capabilities, or null. */
    const PrinterCapabilitiesInfo* getCapabilities() const;

    /**
     * Compare two PrinterInfos in all aspects beside being null and the
     * status.
     *
     * @hide
     */
    bool equalsIgnoringStatus(const PrinterInfo& other) const;

    bool operator==(const PrinterInfo& other) const;
    bool operator!=(const PrinterInfo& other) const;

    int32_t hashCode() const;

    std::string toString() const;

    /**
     * Builder for creating a PrinterInfo.
     */
    class Builder {
    public:
        /**
         * Constructor.
         *
         * @param printerId The printer id. Cannot be null.
         * @param name The printer name. Cannot be empty.
         * @param status The printer status. Must be a valid status.
         *
         * @throws std::invalid_argument (Java IllegalArgumentException) if the
         *         printer name is empty or the status is not a valid one.
         */
        Builder(const PrinterId& printerId, const std::string& name, int32_t status);

        /** Constructor: build on top of an existing info. */
        explicit Builder(const PrinterInfo& other);

        Builder(const Builder& other);
        Builder& operator=(const Builder& other);
        ~Builder();

        /**
         * Sets the printer status.
         *
         * @throws std::invalid_argument on an invalid status.
         */
        Builder& setStatus(int32_t status);

        /**
         * Set a drawable resource as icon for this printer. If no icon is set
         * the printer's service's icon is used for the printer. CDROID keeps
         * the id as an opaque placeholder (no drawable resolution here).
         *
         * @throws std::invalid_argument if iconResourceId is negative.
         */
        Builder& setIconResourceId(int32_t iconResourceId);

        /**
         * Declares that the print service can load a custom per printer icon.
         * (CDROID: the asynchronous icon loader itself is not ported; the
         * flag rides along so the UI can react.)
         */
        Builder& setHasCustomPrinterIcon(bool hasCustomPrinterIcon);

        /** Sets the <strong>localized</strong> printer name shown to the user. */
        Builder& setName(const std::string& name);

        /** Sets the <strong>localized</strong> printer description. */
        Builder& setDescription(const std::string& description);

        /** Sets the printer capabilities. */
        Builder& setCapabilities(const PrinterCapabilitiesInfo& capabilities);

        /** Creates a new PrinterInfo. */
        PrinterInfo build() const;

        /**
         * Increments the generation number of the custom printer icon. As
         * the PrinterInfo does not match the previous one anymore, users of
         * the PrinterInfo will reload the icon if needed.
         *
         * @hide
         */
        Builder& incCustomPrinterIconGen();

    private:
        static int32_t checkStatus(int32_t status);
        static const std::string& checkName(const std::string& name);

        PrinterId mPrinterId;
        std::string mName;
        int32_t mStatus;
        int32_t mIconResourceId;
        bool mHasCustomPrinterIcon;
        std::string mDescription;
        PrinterCapabilitiesInfo* mCapabilities; // owned; null until set
        int32_t mCustomPrinterIconGen;
    };

private:
    PrinterId mId;
    int32_t mIconResourceId;
    bool mHasCustomPrinterIcon;
    int32_t mCustomPrinterIconGen;
    std::string mName;
    int32_t mStatus;
    std::string mDescription;
    PrinterCapabilitiesInfo* mCapabilities; // owned; null when unset
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTERINFO_H__
