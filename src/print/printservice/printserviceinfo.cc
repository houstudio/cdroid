/* Port of android.printservice.PrintServiceInfo (android-35). */
#include <printservice/printserviceinfo.h>

namespace cdroid {
namespace printservice {

PrintServiceInfo::PrintServiceInfo(const cdroid::ComponentName& componentName,
            const std::string& settingsActivityName,
            const std::string& addPrintersActivityName,
            const std::string& advancedPrintOptionsActivityName)
    : mId(componentName.flattenToString())
    , mIsEnabled(false)
    , mComponentName(componentName)
    , mSettingsActivityName(settingsActivityName)
    , mAddPrintersActivityName(addPrintersActivityName)
    , mAdvancedPrintOptionsActivityName(advancedPrintOptionsActivityName)
{
}

cdroid::ComponentName PrintServiceInfo::getComponentName() const
{
    return mComponentName;
}

const std::string& PrintServiceInfo::getId() const
{
    return mId;
}

bool PrintServiceInfo::isEnabled() const
{
    return mIsEnabled;
}

void PrintServiceInfo::setIsEnabled(bool isEnabled)
{
    mIsEnabled = isEnabled;
}

const std::string& PrintServiceInfo::getSettingsActivityName() const
{
    return mSettingsActivityName;
}

const std::string& PrintServiceInfo::getAddPrintersActivityName() const
{
    return mAddPrintersActivityName;
}

const std::string& PrintServiceInfo::getAdvancedOptionsActivityName() const
{
    return mAdvancedPrintOptionsActivityName;
}

bool PrintServiceInfo::operator==(const PrintServiceInfo& other) const
{
    return mId == other.mId;
}

bool PrintServiceInfo::operator!=(const PrintServiceInfo& other) const
{
    return !(*this == other);
}

std::string PrintServiceInfo::toString() const
{
    return "PrintServiceInfo{id=" + mId
            + ", isEnabled=" + (mIsEnabled ? "true" : "false")
            + ", settingsActivityName=" + mSettingsActivityName
            + ", addPrintersActivityName=" + mAddPrintersActivityName
            + ", advancedPrintOptionsActivityName=" + mAdvancedPrintOptionsActivityName
            + "}";
}

} // namespace printservice
} // namespace cdroid
