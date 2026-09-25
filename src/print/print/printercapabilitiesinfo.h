/*********************************************************************************
 * Port of android.print.PrinterCapabilitiesInfo (android-35). The capabilities
 * of a printer as reported by a print service: supported media sizes and
 * resolutions, minimal margins, color/duplex mode masks, and the defaults.
 * The Parcelable marshalling is not ported.
 *
 * CDROID seams: Java's nullable List members (null until first add) map to
 * always-present std::vectors — an absent list and an empty list are
 * indistinguishable through the API once built. The unreachable null-check
 * on mMinMargins in build() is dropped (margins are stored by value, default
 * NO_MARGINS). Java IllegalStateException -> std::logic_error.
 *
 * NOTE on defaults: upstream's Builder REQUIRES an explicit default (build()
 * throws "No default media size specified." etc.); there is no first-entry
 * fallback in android-35. Only the duplex fallback is automatic: with no
 * duplex modes added, DUPLEX_MODE_NONE becomes the only mode and the default.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTERCAPABILITIESINFO_H__
#define __CDROID_PRINT_PRINTERCAPABILITIESINFO_H__

#include <print/printattributes.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace cdroid {
namespace print {

class PrinterId;

class PrinterCapabilitiesInfo final {
public:
    /** @hide Undefined default value. */
    static const int32_t DEFAULT_UNDEFINED = -1;

    /** @hide */
    PrinterCapabilitiesInfo();

    /** @hide Copy constructor — Java's PrinterCapabilitiesInfo(prototype). */
    PrinterCapabilitiesInfo(const PrinterCapabilitiesInfo& prototype);

    PrinterCapabilitiesInfo& operator=(const PrinterCapabilitiesInfo& other);
    ~PrinterCapabilitiesInfo() = default;

    /** @hide */
    void copyFrom(const PrinterCapabilitiesInfo& other);

    /** Gets the supported media sizes. */
    const std::vector<PrintAttributes::MediaSize>& getMediaSizes() const;

    /** Gets the supported resolutions. */
    const std::vector<PrintAttributes::Resolution>& getResolutions() const;

    /**
     * Gets the minimal margins: the minimal margins the printer physically
     * supports.
     */
    const PrintAttributes::Margins& getMinMargins() const;

    /**
     * Gets the bit mask of supported color modes.
     *
     * @see PrintAttributes#COLOR_MODE_COLOR
     * @see PrintAttributes#COLOR_MODE_MONOCHROME
     */
    int32_t getColorModes() const;

    /**
     * Gets the bit mask of supported duplex modes.
     *
     * @see PrintAttributes#DUPLEX_MODE_NONE
     * @see PrintAttributes#DUPLEX_MODE_LONG_EDGE
     * @see PrintAttributes#DUPLEX_MODE_SHORT_EDGE
     */
    int32_t getDuplexModes() const;

    /** Gets the default print attributes. */
    PrintAttributes getDefaults() const;

    bool operator==(const PrinterCapabilitiesInfo& other) const;
    bool operator!=(const PrinterCapabilitiesInfo& other) const;

    int32_t hashCode() const;

    std::string toString() const;

    /**
     * Builder for creating a PrinterCapabilitiesInfo. This class is
     * responsible to enforce that all required attributes have at least one
     * default value. In other words, this class creates only well-formed
     * PrinterCapabilitiesInfos.
     */
    class Builder {
    public:
        /**
         * Creates a new instance.
         *
         * @param printerId The printer id. Cannot be null.
         *
         * @throws std::invalid_argument (Java IllegalArgumentException) if the
         *         printer id is null.
         */
        explicit Builder(const PrinterId& printerId);

        Builder(const Builder& other);
        Builder& operator=(const Builder& other);
        ~Builder();

        /**
         * Adds a supported media size.
         * <p>
         * <strong>Required:</strong> Yes
         * </p>
         *
         * @param mediaSize A media size.
         * @param isDefault Whether this is the default.
         *
         * @throws std::invalid_argument if set as default and there is
         *         already a default.
         */
        Builder& addMediaSize(const PrintAttributes::MediaSize& mediaSize, bool isDefault);

        /**
         * Adds a supported resolution.
         * <p>
         * <strong>Required:</strong> Yes
         * </p>
         *
         * @param resolution A resolution.
         * @param isDefault Whether this is the default.
         *
         * @throws std::invalid_argument if set as default and there is
         *         already a default.
         */
        Builder& addResolution(const PrintAttributes::Resolution& resolution, bool isDefault);

        /**
         * Sets the minimal margins: the minimal margins the printer
         * physically supports.
         * <p>
         * <strong>Required:</strong> Yes
         * </p>
         */
        Builder& setMinMargins(const PrintAttributes::Margins& margins);

        /**
         * Sets the color modes.
         * <p>
         * <strong>Required:</strong> Yes
         * </p>
         *
         * @param colorModes The color mode bit mask.
         * @param defaultColorMode The default color mode.
         *
         * @throws std::invalid_argument if color modes contains an invalid
         *         mode bit or if the default color mode is invalid.
         */
        Builder& setColorModes(int32_t colorModes, int32_t defaultColorMode);

        /**
         * Sets the duplex modes.
         * <p>
         * <strong>Required:</strong> No
         * </p>
         *
         * @param duplexModes The duplex mode bit mask.
         * @param defaultDuplexMode The default duplex mode.
         *
         * @throws std::invalid_argument if duplex modes contains an invalid
         *         mode bit or if the default duplex mode is invalid.
         */
        Builder& setDuplexModes(int32_t duplexModes, int32_t defaultDuplexMode);

        /**
         * Creates a new PrinterCapabilitiesInfo enforcing that all required
         * properties have been specified.
         * <p>
         * <strong>Note:</strong> If you do not add supported duplex modes,
         * PrintAttributes#DUPLEX_MODE_NONE will be set as the only supported
         * mode and also as the default duplex mode.
         * </p>
         *
         * @throws std::logic_error (Java IllegalStateException) if a required
         *         attribute was not specified.
         */
        PrinterCapabilitiesInfo build();

    private:
        void throwIfDefaultAlreadySpecified(int32_t propertyIndex);

        /* Java: new PrinterCapabilitiesInfo(); pointer because the enclosing
         * type is incomplete inside its own nested class. Owned. */
        PrinterCapabilitiesInfo* mPrototype;
    };

private:
    /* Java: private static final int PROPERTY_* constants. */
    static const int32_t PROPERTY_MEDIA_SIZE = 0;
    static const int32_t PROPERTY_RESOLUTION = 1;
    static const int32_t PROPERTY_COLOR_MODE = 2;
    static const int32_t PROPERTY_DUPLEX_MODE = 3;
    static const int32_t PROPERTY_COUNT = 4;

    static void enforceValidMask(int32_t mask, const std::function<void(int32_t)>& enforceSingle);

    std::string colorModesToString() const;
    std::string duplexModesToString() const;

    /* Java: private static final Margins DEFAULT_MARGINS = new Margins(0,0,0,0). */
    PrintAttributes::Margins mMinMargins{0, 0, 0, 0};
    std::vector<PrintAttributes::MediaSize> mMediaSizes;
    std::vector<PrintAttributes::Resolution> mResolutions;

    int32_t mColorModes = 0;
    int32_t mDuplexModes = 0;

    int32_t mDefaults[PROPERTY_COUNT];
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTERCAPABILITIESINFO_H__
