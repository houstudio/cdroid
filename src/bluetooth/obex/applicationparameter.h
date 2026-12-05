/*********************************************************************************
 * Port of javax.obex.ApplicationParameter: builds the application
 * parameters header of a PBAP request/response as a sequence of
 * (tag, length, value) triplets into a growable byte buffer, starting at
 * 1000 bytes and quadrupling the incoming triplet's length when more room
 * is needed (the original's growth rule, kept verbatim).
 *
 * The nested TRIPLET_* constant sets are the PBAP tag ids, value codes and
 * field lengths from the Bluetooth PBAP specification, byte-exact.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_APPLICATIONPARAMETER_H__
#define __CDROID_BLUETOOTH_OBEX_APPLICATIONPARAMETER_H__

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace cdroid {

class ApplicationParameter {
public:
    class TRIPLET_TAGID {
    public:
        static constexpr uint8_t ORDER_TAGID = 0x01;

        static constexpr uint8_t SEARCH_VALUE_TAGID = 0x02;

        static constexpr uint8_t SEARCH_ATTRIBUTE_TAGID = 0x03;

        // if equals to "0", PSE only reply number of contacts
        static constexpr uint8_t MAXLISTCOUNT_TAGID = 0x04;

        static constexpr uint8_t LISTSTARTOFFSET_TAGID = 0x05;

        static constexpr uint8_t PROPERTY_SELECTOR_TAGID = 0x06;

        static constexpr uint8_t FORMAT_TAGID = 0x07;

        // only used if max list count = 0
        static constexpr uint8_t PHONEBOOKSIZE_TAGID = 0x08;

        // only used in "mch" in response
        static constexpr uint8_t NEWMISSEDCALLS_TAGID = 0x09;

        static constexpr uint8_t SUPPORTEDFEATURE_TAGID = 0x10;

        static constexpr uint8_t PRIMARYVERSIONCOUNTER_TAGID = 0x0A;

        static constexpr uint8_t SECONDARYVERSIONCOUNTER_TAGID = 0x0B;

        static constexpr uint8_t VCARDSELECTOR_TAGID = 0x0C;

        static constexpr uint8_t DATABASEIDENTIFIER_TAGID = 0x0D;

        static constexpr uint8_t VCARDSELECTOROPERATOR_TAGID = 0x0E;

        static constexpr uint8_t RESET_NEW_MISSED_CALLS_TAGID = 0x0F;

    };

    class TRIPLET_VALUE {
    public:
        class ORDER {
        public:
            static constexpr uint8_t ORDER_BY_INDEX = 0x00;

            static constexpr uint8_t ORDER_BY_ALPHANUMERIC = 0x01;

            static constexpr uint8_t ORDER_BY_PHONETIC = 0x02;

        };

        class SEARCHATTRIBUTE {
        public:
            static constexpr uint8_t SEARCH_BY_NAME = 0x00;

            static constexpr uint8_t SEARCH_BY_NUMBER = 0x01;

            static constexpr uint8_t SEARCH_BY_SOUND = 0x02;

        };

        class FORMAT {
        public:
            static constexpr uint8_t VCARD_VERSION_21 = 0x00;

            static constexpr uint8_t VCARD_VERSION_30 = 0x01;

        };

    };

    class TRIPLET_LENGTH {
    public:
        static constexpr uint8_t ORDER_LENGTH = 1;

        static constexpr uint8_t SEARCH_ATTRIBUTE_LENGTH = 1;

        static constexpr uint8_t MAXLISTCOUNT_LENGTH = 2;

        static constexpr uint8_t LISTSTARTOFFSET_LENGTH = 2;

        static constexpr uint8_t PROPERTY_SELECTOR_LENGTH = 8;

        static constexpr uint8_t FORMAT_LENGTH = 1;

        static constexpr uint8_t PHONEBOOKSIZE_LENGTH = 2;

        static constexpr uint8_t NEWMISSEDCALLS_LENGTH = 1;

        static constexpr uint8_t SUPPORTEDFEATURE_LENGTH = 4;

        static constexpr uint8_t PRIMARYVERSIONCOUNTER_LENGTH = 16;

        static constexpr uint8_t SECONDARYVERSIONCOUNTER_LENGTH = 16;

        static constexpr uint8_t VCARDSELECTOR_LENGTH = 8;

        static constexpr uint8_t DATABASEIDENTIFIER_LENGTH = 16;

        static constexpr uint8_t VCARDSELECTOROPERATOR_LENGTH = 1;

        static constexpr uint8_t RESETNEWMISSEDCALLS_LENGTH = 1;

    };

    ApplicationParameter();

    /* Appends one (tag, len, value) triplet, growing the buffer by the
     * original's mLength + 4 * len rule when the remaining capacity is too
     * small. Mirrors Java's implicit array bounds checks: a triplet that
     * still does not fit after growth (possible only with len == 0 when
     * full) or a value shorter than len throws std::runtime_error instead
     * of walking off the buffer. */
    void addAPPHeader(uint8_t tag, uint8_t len, const std::vector<uint8_t>& value);

    /* Returns a copy of the triplets appended so far. */
    std::vector<uint8_t> getAPPparam() const;

private:
    std::vector<uint8_t> mArray;

    int mLength;

    int mMaxLength = 1000;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_APPLICATIONPARAMETER_H__ */
