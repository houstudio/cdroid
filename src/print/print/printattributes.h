/*********************************************************************************
 * Port of android.print.PrintAttributes (android-35). The attributes of a print
 * job: how the printed content should be laid out — media size, resolution,
 * minimal margins, color mode and duplex mode. The nested MediaSize /
 * Resolution / Margins value classes are ported 1:1. The Parcelable marshalling
 * is not ported (CDROID has no binder).
 *
 * CDROID seams:
 *  - @Nullable members/getters map to const pointers (null when unset). Copies
 *    are deep, so C++ value semantics replace Java's reference aliasing; the
 *    nested types are immutable, which makes this observationally identical.
 *  - The predefined MediaSize constants (ISO_A4, NA_LETTER, ...) become static
 *    accessor functions returning the canonical registry instances, since C++
 *    has no lazy class initialization (the registry is built once, on first
 *    use, thread-safely). They carry the framework-res default (English)
 *    labels baked in: a value type cannot reach a PackageManager, and
 *    com.android.internal.R ids do not exist here. Margins::NO_MARGINS is a
 *    plain static field, matching Java's shape.
 *  - Builder::build() returns the prototype BY VALUE (upstream hands out the
 *    very same object), so mutating a builder after build() is not observable.
 *  - Java IllegalArgumentException -> std::invalid_argument. Note upstream
 *    quirk kept verbatim: setColorMode(0)/setDuplexMode(0) throw even though
 *    the Builder javadoc promises "or zero" is accepted.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTATTRIBUTES_H__
#define __CDROID_PRINT_PRINTATTRIBUTES_H__

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace cdroid {
namespace print {

class PrintAttributes final {
public:
    /** Color mode: Monochrome color scheme, for example one color is used. */
    static const int32_t COLOR_MODE_MONOCHROME = 1;
    /** Color mode: Color color scheme, for example many colors are used. */
    static const int32_t COLOR_MODE_COLOR = 2;

    /** Duplex mode: No duplexing. */
    static const int32_t DUPLEX_MODE_NONE = 1;
    /** Duplex mode: Pages are turned sideways along the long edge - like a book. */
    static const int32_t DUPLEX_MODE_LONG_EDGE = 2;
    /** Duplex mode: Pages are turned upwards along the short edge - like a notpad. */
    static const int32_t DUPLEX_MODE_SHORT_EDGE = 4;

    /**
     * This class specifies a supported media size. Media size is the dimension
     * of the media on which the content is printed. For example, the
     * NA_LETTER media size designates a page with size 8.5" x 11".
     */
    class MediaSize {
    public:
        /**
         * The predefined media sizes (Java: public static final MediaSize
         * constants). The accessor functions return the canonical registry
         * instances, so id-based lookups and pointer identity line up with
         * upstream's single static instances.
         */
        /// Unknown media size in portrait mode; for specifying orientation
        /// without media size — do not use the reported dimensions.
        static const MediaSize& UNKNOWN_PORTRAIT();
        /// Unknown media size in landscape mode; same caveat as above.
        static const MediaSize& UNKNOWN_LANDSCAPE();
        /// ISO A0..A10: 841x1189mm .. 26x37mm.
        static const MediaSize& ISO_A0();
        static const MediaSize& ISO_A1();
        static const MediaSize& ISO_A2();
        static const MediaSize& ISO_A3();
        static const MediaSize& ISO_A4();
        static const MediaSize& ISO_A5();
        static const MediaSize& ISO_A6();
        static const MediaSize& ISO_A7();
        static const MediaSize& ISO_A8();
        static const MediaSize& ISO_A9();
        static const MediaSize& ISO_A10();
        /// ISO B0..B10: 1000x1414mm .. 31x44mm.
        static const MediaSize& ISO_B0();
        static const MediaSize& ISO_B1();
        static const MediaSize& ISO_B2();
        static const MediaSize& ISO_B3();
        static const MediaSize& ISO_B4();
        static const MediaSize& ISO_B5();
        static const MediaSize& ISO_B6();
        static const MediaSize& ISO_B7();
        static const MediaSize& ISO_B8();
        static const MediaSize& ISO_B9();
        static const MediaSize& ISO_B10();
        /// ISO C0..C10: 917x1297mm .. 28x40mm.
        static const MediaSize& ISO_C0();
        static const MediaSize& ISO_C1();
        static const MediaSize& ISO_C2();
        static const MediaSize& ISO_C3();
        static const MediaSize& ISO_C4();
        static const MediaSize& ISO_C5();
        static const MediaSize& ISO_C6();
        static const MediaSize& ISO_C7();
        static const MediaSize& ISO_C8();
        static const MediaSize& ISO_C9();
        static const MediaSize& ISO_C10();
        /// North America Letter: 8.5" x 11".
        static const MediaSize& NA_LETTER();
        /// North America Government-Letter: 8.0" x 10.5".
        static const MediaSize& NA_GOVT_LETTER();
        /// North America Legal: 8.5" x 14".
        static const MediaSize& NA_LEGAL();
        /// North America Junior Legal: 8.0" x 5.0".
        static const MediaSize& NA_JUNIOR_LEGAL();
        /// North America Ledger: 17" x 11".
        static const MediaSize& NA_LEDGER();
        /// North America Tabloid: 11" x 17".
        static const MediaSize& NA_TABLOID();
        /// North America Index Card 3x5: 3" x 5".
        static const MediaSize& NA_INDEX_3X5();
        /// North America Index Card 4x6: 4" x 6".
        static const MediaSize& NA_INDEX_4X6();
        /// North America Index Card 5x8: 5" x 8".
        static const MediaSize& NA_INDEX_5X8();
        /// North America Monarch: 7.25" x 10.5".
        static const MediaSize& NA_MONARCH();
        /// North America Quarto: 8" x 10".
        static const MediaSize& NA_QUARTO();
        /// North America Foolscap: 8" x 13".
        static const MediaSize& NA_FOOLSCAP();
        /// North America ANSI C: 17" x 22".
        static const MediaSize& ANSI_C();
        /// North America ANSI D: 22" x 34".
        static const MediaSize& ANSI_D();
        /// North America ANSI E: 34" x 44".
        static const MediaSize& ANSI_E();
        /// North America ANSI F: 28" x 40".
        static const MediaSize& ANSI_F();
        /// North America Arch A: 9" x 12".
        static const MediaSize& NA_ARCH_A();
        /// North America Arch B: 12" x 18".
        static const MediaSize& NA_ARCH_B();
        /// North America Arch C: 18" x 24".
        static const MediaSize& NA_ARCH_C();
        /// North America Arch D: 24" x 36".
        static const MediaSize& NA_ARCH_D();
        /// North America Arch E: 36" x 48".
        static const MediaSize& NA_ARCH_E();
        /// North America Arch E1: 30" x 42".
        static const MediaSize& NA_ARCH_E1();
        /// North America Super B: 13" x 19".
        static const MediaSize& NA_SUPER_B();
        /// Chinese ROC 8K: 270mm x 390mm.
        static const MediaSize& ROC_8K();
        /// Chinese ROC 16K: 195mm x 270mm.
        static const MediaSize& ROC_16K();
        /// Chinese PRC 1: 102mm x 165mm.
        static const MediaSize& PRC_1();
        /// Chinese PRC 2: 102mm x 176mm.
        static const MediaSize& PRC_2();
        /// Chinese PRC 3: 125mm x 176mm.
        static const MediaSize& PRC_3();
        /// Chinese PRC 4: 110mm x 208mm.
        static const MediaSize& PRC_4();
        /// Chinese PRC 5: 110mm x 220mm.
        static const MediaSize& PRC_5();
        /// Chinese PRC 6: 120mm x 320mm.
        static const MediaSize& PRC_6();
        /// Chinese PRC 7: 160mm x 230mm.
        static const MediaSize& PRC_7();
        /// Chinese PRC 8: 120mm x 309mm.
        static const MediaSize& PRC_8();
        /// Chinese PRC 9: 229mm x 324mm.
        static const MediaSize& PRC_9();
        /// Chinese PRC 10: 324mm x 458mm.
        static const MediaSize& PRC_10();
        /// Chinese PRC 16K: 146mm x 215mm.
        static const MediaSize& PRC_16K();
        /// Chinese Pa Kai: 267mm x 389mm.
        static const MediaSize& OM_PA_KAI();
        /// Chinese Dai Pa Kai: 275mm x 395mm.
        static const MediaSize& OM_DAI_PA_KAI();
        /// Chinese Jurro Ku Kai: 198mm x 275mm.
        static const MediaSize& OM_JUURO_KU_KAI();
        /// Japanese JIS B0..B10: 1030x1456mm .. 32x45mm.
        static const MediaSize& JIS_B0();
        static const MediaSize& JIS_B1();
        static const MediaSize& JIS_B2();
        static const MediaSize& JIS_B3();
        static const MediaSize& JIS_B4();
        static const MediaSize& JIS_B5();
        static const MediaSize& JIS_B6();
        static const MediaSize& JIS_B7();
        static const MediaSize& JIS_B8();
        static const MediaSize& JIS_B9();
        static const MediaSize& JIS_B10();
        /// Japanese JIS Exec: 216mm x 330mm.
        static const MediaSize& JIS_EXEC();
        /// Japanese Chou4: 90mm x 205mm.
        static const MediaSize& JPN_CHOU4();
        /// Japanese Chou3: 120mm x 235mm.
        static const MediaSize& JPN_CHOU3();
        /// Japanese Chou2: 111.1mm x 146mm.
        static const MediaSize& JPN_CHOU2();
        /// Japanese Hagaki: 100mm x 148mm.
        static const MediaSize& JPN_HAGAKI();
        /// Japanese Oufuku: 148mm x 200mm.
        static const MediaSize& JPN_OUFUKU();
        /// Japanese Kahu: 240mm x 322.1mm.
        static const MediaSize& JPN_KAHU();
        /// Japanese Kaku2: 240mm x 332mm.
        static const MediaSize& JPN_KAKU2();
        /// Japanese You4: 105mm x 235mm.
        static const MediaSize& JPN_YOU4();
        /// Japanese Photo L: 89mm x 127mm (3.5 x 5").
        static const MediaSize& JPN_OE_PHOTO_L();

        /**
         * @hide Creates a new predefined instance and registers it in the
         * id->size map. Upstream resolves the label from a framework string
         * resource; CDROID value types cannot, so the built-in registry
         * entries carry the default (English) labels instead.
         */
        MediaSize(const std::string& id, const std::string& packageName, int32_t labelResId,
                int32_t widthMils, int32_t heightMils);

        /**
         * Creates a new instance.
         *
         * @param id The unique media size id, unique amongst other media sizes
         *        supported by the printer.
         * @param label The <strong>localized</strong> human readable label.
         * @param widthMils The width in mils (thousandths of an inch).
         * @param heightMils The height in mils (thousandths of an inch).
         *
         * @throws std::invalid_argument (Java IllegalArgumentException) if the
         *         id is empty or the label is empty or the widthMils is less
         *         than or equal to zero or the heightMils is less than or
         *         equal to zero.
         */
        MediaSize(const std::string& id, const std::string& label,
                int32_t widthMils, int32_t heightMils);

        /**
         * @hide Creates a new instance with the full field set.
         *
         * The label has to be either a string or a (packageName, labelResId)
         * resource reference — exactly one of the two.
         */
        MediaSize(const std::string& id, const std::string& label,
                const std::string& packageName, int32_t widthMils, int32_t heightMils,
                int32_t labelResId);

        /**
         * @hide Gets all predefined media sizes beside UNKNOWN_PORTRAIT and
         * UNKNOWN_LANDSCAPE (pointers to the canonical registry instances).
         */
        static std::vector<const MediaSize*> getAllPredefinedSizes();

        /**
         * Gets the unique media size id, unique amongst other media sizes
         * supported by the printer. This id is defined by the client that
         * generated the media size instance and should not be interpreted by
         * other parties.
         */
        const std::string& getId() const;

        /**
         * Gets the human readable media size label. Upstream resolves
         * (packageName, labelResId) through a PackageManager first; the
         * CDROID seam bakes the default labels into the predefined sizes,
         * so the stored label is authoritative.
         */
        const std::string& getLabel() const;

        /** @hide The creating package, empty when the label is a plain string. */
        const std::string& getPackageName() const;

        /** @hide The label string resource, 0 when the label is a plain string. */
        int32_t getLabelResId() const;

        /** Gets the media width in mils (thousandths of an inch). */
        int32_t getWidthMils() const;

        /** Gets the media height in mils (thousandths of an inch). */
        int32_t getHeightMils() const;

        /** Gets whether this media size is in portrait: height >= width. */
        bool isPortrait() const;

        /**
         * Returns a new media size instance in portrait orientation (the
         * height is the greater dimension), or this one if already portrait.
         */
        MediaSize asPortrait() const;

        /**
         * Returns a new media size instance in landscape orientation (the
         * height is the lesser dimension), or this one if already landscape.
         */
        MediaSize asLandscape() const;

        /** @hide Gets a standard media size given its id, or null. */
        static const MediaSize* getStandardMediaSizeById(const std::string& id);

        /* Upstream equals/hashCode compare the DIMENSIONS ONLY — two sizes
         * with different ids/labels but equal mils are equal. Kept verbatim. */
        bool operator==(const MediaSize& other) const;
        bool operator!=(const MediaSize& other) const;

        int32_t hashCode() const;

        std::string toString() const;

    private:
        std::string mId;
        std::string mLabel;
        std::string mPackageName;
        int32_t mLabelResId;
        int32_t mWidthMils;
        int32_t mHeightMils;
    };

    /**
     * This class specifies a supported resolution in DPI (dots per inch).
     * Resolution defines how many points with different color can be placed
     * on one inch in horizontal or vertical direction of the target media.
     * For example, a printer with 600 DPI can produce higher quality images
     * than one with 300 DPI resolution.
     */
    class Resolution {
    public:
        /**
         * Creates a new instance.
         *
         * @param id The unique resolution id, unique amongst other resolutions
         *        supported by the printer.
         * @param label The <strong>localized</strong> human readable label.
         * @param horizontalDpi The horizontal resolution in DPI (dots per inch).
         * @param verticalDpi The vertical resolution in DPI (dots per inch).
         *
         * @throws std::invalid_argument (Java IllegalArgumentException) if the
         *         id is empty or the label is empty or the horizontalDpi is
         *         less than or equal to zero or the verticalDpi is less than
         *         or equal to zero.
         */
        Resolution(const std::string& id, const std::string& label,
                int32_t horizontalDpi, int32_t verticalDpi);

        /** Gets the unique resolution id (defined by the generating client). */
        const std::string& getId() const;

        /** Gets the resolution human readable label. */
        const std::string& getLabel() const;

        /** Gets the horizontal resolution in DPI (dots per inch). */
        int32_t getHorizontalDpi() const;

        /** Gets the vertical resolution in DPI (dots per inch). */
        int32_t getVerticalDpi() const;

        /* Upstream equals/hashCode compare the DPI values only. Kept verbatim. */
        bool operator==(const Resolution& other) const;
        bool operator!=(const Resolution& other) const;

        int32_t hashCode() const;

        std::string toString() const;

    private:
        std::string mId;
        std::string mLabel;
        int32_t mHorizontalDpi;
        int32_t mVerticalDpi;
    };

    /**
     * This class specifies content margins. Margins define the white space
     * around the content where the left margin defines the amount of white
     * space on the left of the content and so on.
     */
    class Margins {
    public:
        /** Java: public static final Margins NO_MARGINS (a static field). */
        static const Margins NO_MARGINS;

        /**
         * Creates a new instance.
         *
         * @param leftMils The left margin in mils (thousandths of an inch).
         * @param topMils The top margin in mils (thousandths of an inch).
         * @param rightMils The right margin in mils (thousandths of an inch).
         * @param bottomMils The bottom margin in mils (thousandths of an inch).
         */
        Margins(int32_t leftMils, int32_t topMils, int32_t rightMils, int32_t bottomMils);

        /** Gets the left margin in mils (thousandths of an inch). */
        int32_t getLeftMils() const;

        /** Gets the top margin in mils (thousandths of an inch). */
        int32_t getTopMils() const;

        /** Gets the right margin in mils (thousandths of an inch). */
        int32_t getRightMils() const;

        /** Gets the bottom margin in mils (thousandths of an inch). */
        int32_t getBottomMils() const;

        bool operator==(const Margins& other) const;
        bool operator!=(const Margins& other) const;

        int32_t hashCode() const;

        std::string toString() const;

    private:
        int32_t mLeftMils;
        int32_t mTopMils;
        int32_t mRightMils;
        int32_t mBottomMils;
    };

    /**
     * Creates a new empty instance. Java hides this constructor (package
     * private); C++ exposes it — the Builder and asPortrait()/asLandscape()
     * need it and value types are harmless to default-construct.
     */
    PrintAttributes() = default;

    PrintAttributes(const PrintAttributes& other);
    PrintAttributes& operator=(const PrintAttributes& other);
    ~PrintAttributes();

    /** Gets the media size, or null if not set. */
    const MediaSize* getMediaSize() const;

    /** @hide Sets the media size (see clear() to unset). */
    void setMediaSize(const MediaSize& mediaSize);

    /** Gets the resolution, or null if not set. */
    const Resolution* getResolution() const;

    /** @hide Sets the resolution. */
    void setResolution(const Resolution& resolution);

    /**
     * Gets the minimal margins. If the content does not fit these margins it
     * will be clipped. These margins are physically imposed by the printer and
     * they are <em>not</em> rotated, i.e. they are the same for both portrait
     * and landscape. Null if not set.
     */
    const Margins* getMinMargins() const;

    /** @hide Sets the minimal margins. */
    void setMinMargins(const Margins& margins);

    /** Gets the color mode, or zero if not set. */
    int32_t getColorMode() const;

    /** @hide Sets the color mode; enforces a single valid bit (zero throws). */
    void setColorMode(int32_t colorMode);

    /**
     * Gets whether these print attributes are in portrait orientation.
     * Upstream dereferences the media size unconditionally — calling this
     * before setMediaSize() crashes, exactly like the Java NPE.
     *
     * @hide
     */
    bool isPortrait() const;

    /** Gets the duplex mode, or zero if not set. */
    int32_t getDuplexMode() const;

    /** @hide Sets the duplex mode; enforces a single valid bit (zero throws). */
    void setDuplexMode(int32_t duplexMode);

    /** @hide Gets a new instance in portrait orientation. */
    PrintAttributes asPortrait() const;

    /** @hide Gets a new instance in landscape orientation. */
    PrintAttributes asLandscape() const;

    bool operator==(const PrintAttributes& other) const;
    bool operator!=(const PrintAttributes& other) const;

    int32_t hashCode() const;

    std::string toString() const;

    /** @hide */
    void clear();

    /** @hide */
    void copyFrom(const PrintAttributes& other);

    /* Package private upstream; public here for the capabilities code. */
    static std::string colorModeToString(int32_t colorMode);
    static std::string duplexModeToString(int32_t duplexMode);
    static void enforceValidColorMode(int32_t colorMode);
    static void enforceValidDuplexMode(int32_t duplexMode);

    /**
     * Builder for creating a PrintAttributes.
     */
    class Builder {
    public:
        Builder();

        Builder(const Builder& other);
        Builder& operator=(const Builder& other);
        ~Builder();

        /** Sets the media size. */
        Builder& setMediaSize(const MediaSize& mediaSize);

        /** Sets the resolution. */
        Builder& setResolution(const Resolution& resolution);

        /** Sets the minimal margins (content that does not fit is clipped). */
        Builder& setMinMargins(const Margins& margins);

        /** Sets the color mode (a valid mode; zero throws — upstream quirk). */
        Builder& setColorMode(int32_t colorMode);

        /** Sets the duplex mode (a valid mode; zero throws — upstream quirk). */
        Builder& setDuplexMode(int32_t duplexMode);

        /** Creates a new PrintAttributes instance (a value copy of the prototype). */
        PrintAttributes build() const;

    private:
        /* Java: private final PrintAttributes mAttributes = new PrintAttributes();
         * held by pointer — the enclosing type is incomplete inside its own
         * nested class — and owned (deep-copied, deleted here). */
        PrintAttributes* mAttributes;
    };

private:
    /* Java: private static final int VALID_COLOR_MODES / VALID_DUPLEX_MODES. */
    static const int32_t VALID_COLOR_MODES;
    static const int32_t VALID_DUPLEX_MODES;

    /* Pointees are const: upstream never mutates a member after setting it,
     * and clone-on-write keeps the deep-copy semantics of copyFrom(). */
    const MediaSize* mMediaSize = nullptr;
    const Resolution* mResolution = nullptr;
    const Margins* mMinMargins = nullptr;

    int32_t mColorMode = 0;
    int32_t mDuplexMode = 0;
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTATTRIBUTES_H__
