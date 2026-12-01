/*********************************************************************************
 * Port of android.print.PrinterId (android-35). The unique id of a printer:
 * the ComponentName of the managing print service plus an id unique within
 * that service. Header-only value type; the Parcelable marshalling is not
 * ported.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTERID_H__
#define __CDROID_PRINT_PRINTERID_H__

#include <content/componentname.h>

#include <cstdint>
#include <functional>
#include <string>

namespace cdroid {
namespace print {

class PrinterId {
public:
    /**
     * Creates a new instance.
     *
     * @param serviceName The managing print service.
     * @param localId The locally unique id within the managing service.
     *
     * @hide
     */
    PrinterId(const ComponentName& serviceName, const std::string& localId)
        : mServiceName(serviceName), mLocalId(localId) {
    }

    /** @hide The id of the print service this printer is managed by. */
    const ComponentName& getServiceName() const {
        return mServiceName;
    }

    /** Gets the id of this printer, unique within the managing service. */
    const std::string& getLocalId() const {
        return mLocalId;
    }

    bool operator==(const PrinterId& other) const {
        return mServiceName == other.mServiceName && mLocalId == other.mLocalId;
    }
    bool operator!=(const PrinterId& other) const {
        return !(*this == other);
    }

    /** Java hashCode: 31-prime formula over the service name and local id. */
    int32_t hashCode() const {
        const std::hash<std::string> hash;
        int32_t result = 1;
        result = 31 * result + static_cast<int32_t>(hash(mServiceName.getPackageName()));
        result = 31 * result + static_cast<int32_t>(hash(mServiceName.getClassName()));
        result = 31 * result + static_cast<int32_t>(hash(mLocalId));
        return result;
    }

    std::string toString() const {
        std::string s = "PrinterId{serviceName=";
        s += mServiceName.flattenToString();
        s += ", localId=";
        s += mLocalId;
        s += "}";
        return s;
    }

private:
    ComponentName mServiceName;
    std::string mLocalId;
};

} // namespace print
} // namespace cdroid

namespace std {

// CDROID seam: Java's hashCode/equals pair maps to a std::hash specialization
// so PrinterId can key unordered containers.
template<> struct hash<cdroid::print::PrinterId> {
    size_t operator()(const cdroid::print::PrinterId& id) const {
        return static_cast<size_t>(id.hashCode());
    }
};

} // namespace std

#endif // __CDROID_PRINT_PRINTERID_H__
