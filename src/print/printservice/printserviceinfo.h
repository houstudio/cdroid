/*
 * C++ port of android.printservice.PrintServiceInfo (android-35, @hide):
 * describes an installed print service.
 *
 * CDROID seam: upstream carries a ResolveInfo and re-parses the
 * print-service XML meta-data via PackageManager/Resources. Resolution
 * is in-process here -- the framework fills the component name and the
 * activity-name strings directly, so create(Context, ResolveInfo) and
 * the Parcelable plumbing are dropped.
 */
#ifndef __CDROID_PRINTSERVICE_PRINTSERVICEINFO_H__
#define __CDROID_PRINTSERVICE_PRINTSERVICEINFO_H__

#include <string>

#include <content/componentname.h>

namespace cdroid {
namespace printservice {

class PrintServiceInfo {
public:
    /**
     * @param componentName The service component (upstream: rebuilt from
     *        the ResolveInfo).
     * @param settingsActivityName Optional settings activity ("" = none).
     * @param addPrintersActivityName Optional add-printers activity.
     * @param advancedPrintOptionsActivityName Optional advanced options activity.
     */
    PrintServiceInfo(const cdroid::ComponentName& componentName,
            const std::string& settingsActivityName,
            const std::string& addPrintersActivityName,
            const std::string& advancedPrintOptionsActivityName);

    /** The component name for this print service. */
    cdroid::ComponentName getComponentName() const;

    /** The print service id (the flattened component name; system-generated). */
    const std::string& getId() const;

    /** If the service was enabled when it was read from the system. */
    bool isEnabled() const;

    /** Marks the service enabled or not. */
    void setIsEnabled(bool isEnabled);

    const std::string& getSettingsActivityName() const;
    const std::string& getAddPrintersActivityName() const;
    const std::string& getAdvancedOptionsActivityName() const;

    /** Upstream equals(): identity by id. */
    bool operator==(const PrintServiceInfo& other) const;
    bool operator!=(const PrintServiceInfo& other) const;

    std::string toString() const;

private:
    std::string mId;
    bool mIsEnabled;
    cdroid::ComponentName mComponentName;
    std::string mSettingsActivityName;
    std::string mAddPrintersActivityName;
    std::string mAdvancedPrintOptionsActivityName;
};

} // namespace printservice
} // namespace cdroid

#endif /* __CDROID_PRINTSERVICE_PRINTSERVICEINFO_H__ */
