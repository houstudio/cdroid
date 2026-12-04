/* Port of android.print.PrintAttributes (android-35). */
#include <print/printattributes.h>

#include <porting/cdlog.h>

#include <algorithm>
#include <bitset>
#include <deque>
#include <mutex>
#include <stdexcept>

namespace cdroid {
namespace print {

// Out-of-line definitions for the in-class-initialized constants (odr-safety
// for callers that bind them to references).
const int32_t PrintAttributes::COLOR_MODE_MONOCHROME;
const int32_t PrintAttributes::COLOR_MODE_COLOR;
const int32_t PrintAttributes::DUPLEX_MODE_NONE;
const int32_t PrintAttributes::DUPLEX_MODE_LONG_EDGE;
const int32_t PrintAttributes::DUPLEX_MODE_SHORT_EDGE;
const int32_t PrintAttributes::VALID_COLOR_MODES =
        PrintAttributes::COLOR_MODE_MONOCHROME | PrintAttributes::COLOR_MODE_COLOR;
const int32_t PrintAttributes::VALID_DUPLEX_MODES =
        PrintAttributes::DUPLEX_MODE_NONE | PrintAttributes::DUPLEX_MODE_LONG_EDGE
        | PrintAttributes::DUPLEX_MODE_SHORT_EDGE;

namespace {

// Java: MediaSize.sIdToMediaSizeMap, populated by the predefined constructor at
// class-init time. A deque (not a vector) so a later registration never
// invalidates the pointers already handed out by the accessors below.
struct StandardMediaSizes {
    std::mutex lock;
    std::deque<PrintAttributes::MediaSize> sizes;
    std::map<std::string, size_t> indexById;

    StandardMediaSizes() {
        // Declaration order, dimensions and labels follow PrintAttributes.java
        // and the framework-res default strings (values/strings.xml, English).
        add("UNKNOWN_PORTRAIT", "Unknown portrait", 1, INT32_MAX);
        add("UNKNOWN_LANDSCAPE", "Unknown landscape", INT32_MAX, 1);
        // ISO sizes.
        add("ISO_A0", "ISO A0", 33110, 46810);
        add("ISO_A1", "ISO A1", 23390, 33110);
        add("ISO_A2", "ISO A2", 16540, 23390);
        add("ISO_A3", "ISO A3", 11690, 16540);
        add("ISO_A4", "ISO A4", 8270, 11690);
        add("ISO_A5", "ISO A5", 5830, 8270);
        add("ISO_A6", "ISO A6", 4130, 5830);
        add("ISO_A7", "ISO A7", 2910, 4130);
        add("ISO_A8", "ISO A8", 2050, 2910);
        add("ISO_A9", "ISO A9", 1460, 2050);
        add("ISO_A10", "ISO A10", 1020, 1460);
        add("ISO_B0", "ISO B0", 39370, 55670);
        add("ISO_B1", "ISO B1", 27830, 39370);
        add("ISO_B2", "ISO B2", 19690, 27830);
        add("ISO_B3", "ISO B3", 13900, 19690);
        add("ISO_B4", "ISO B4", 9840, 13900);
        add("ISO_B5", "ISO B5", 6930, 9840);
        add("ISO_B6", "ISO B6", 4920, 6930);
        add("ISO_B7", "ISO B7", 3460, 4920);
        add("ISO_B8", "ISO B8", 2440, 3460);
        add("ISO_B9", "ISO B9", 1730, 2440);
        add("ISO_B10", "ISO B10", 1220, 1730);
        add("ISO_C0", "ISO C0", 36100, 51060);
        add("ISO_C1", "ISO C1", 25510, 36100);
        add("ISO_C2", "ISO C2", 18030, 25510);
        add("ISO_C3", "ISO C3", 12760, 18030);
        add("ISO_C4", "ISO C4", 9020, 12760);
        add("ISO_C5", "ISO C5", 6380, 9020);
        add("ISO_C6", "ISO C6", 4490, 6380);
        add("ISO_C7", "ISO C7", 3190, 4490);
        add("ISO_C8", "ISO C8", 2240, 3190);
        add("ISO_C9", "ISO C9", 1570, 2240);
        add("ISO_C10", "ISO C10", 1100, 1570);
        // North America.
        add("NA_LETTER", "Letter", 8500, 11000);
        add("NA_GOVT_LETTER", "Government Letter", 8000, 10500);
        add("NA_LEGAL", "Legal", 8500, 14000);
        add("NA_JUNIOR_LEGAL", "Junior Legal", 8000, 5000);
        add("NA_LEDGER", "Ledger", 17000, 11000);
        add("NA_TABLOID", "Tabloid", 11000, 17000);
        add("NA_INDEX_3X5", "Index Card 3x5", 3000, 5000);
        add("NA_INDEX_4X6", "Index Card 4x6", 4000, 6000);
        add("NA_INDEX_5X8", "Index Card 5x8", 5000, 8000);
        add("NA_MONARCH", "Monarch", 7250, 10500);
        add("NA_QUARTO", "Quarto", 8000, 10000);
        add("NA_FOOLSCAP", "Foolscap", 8000, 13000);
        add("ANSI_C", "ANSI C", 17000, 22000);
        add("ANSI_D", "ANSI D", 22000, 34000);
        add("ANSI_E", "ANSI E", 34000, 44000);
        add("ANSI_F", "ANSI F", 28000, 40000);
        add("NA_ARCH_A", "Arch A", 9000, 12000);
        add("NA_ARCH_B", "Arch B", 12000, 18000);
        add("NA_ARCH_C", "Arch C", 18000, 24000);
        add("NA_ARCH_D", "Arch D", 24000, 36000);
        add("NA_ARCH_E", "Arch E", 36000, 48000);
        add("NA_ARCH_E1", "Arch E1", 30000, 42000);
        add("NA_SUPER_B", "Super B", 13000, 19000);
        // Chinese.
        add("ROC_8K", "ROC 8K", 10629, 15354);
        add("ROC_16K", "ROC 16K", 7677, 10629);
        add("PRC_1", "PRC 1", 4015, 6496);
        add("PRC_2", "PRC 2", 4015, 6929);
        add("PRC_3", "PRC 3", 4921, 6929);
        add("PRC_4", "PRC 4", 4330, 8189);
        add("PRC_5", "PRC 5", 4330, 8661);
        add("PRC_6", "PRC 6", 4724, 12599);
        add("PRC_7", "PRC 7", 6299, 9055);
        add("PRC_8", "PRC 8", 4724, 12165);
        add("PRC_9", "PRC 9", 9016, 12756);
        add("PRC_10", "PRC 10", 12756, 18032);
        add("PRC_16K", "PRC 16K", 5749, 8465);
        add("OM_PA_KAI", "Pa Kai", 10512, 15315);
        add("OM_DAI_PA_KAI", "Dai Pa Kai", 10827, 15551);
        add("OM_JUURO_KU_KAI", "Jurro Ku Kai", 7796, 10827);
        // Japanese.
        add("JIS_B10", "JIS B10", 1259, 1772);
        add("JIS_B9", "JIS B9", 1772, 2520);
        add("JIS_B8", "JIS B8", 2520, 3583);
        add("JIS_B7", "JIS B7", 3583, 5049);
        add("JIS_B6", "JIS B6", 5049, 7165);
        add("JIS_B5", "JIS B5", 7165, 10118);
        add("JIS_B4", "JIS B4", 10118, 14331);
        add("JIS_B3", "JIS B3", 14331, 20276);
        add("JIS_B2", "JIS B2", 20276, 28661);
        add("JIS_B1", "JIS B1", 28661, 40551);
        add("JIS_B0", "JIS B0", 40551, 57323);
        add("JIS_EXEC", "JIS Exec", 8504, 12992);
        add("JPN_CHOU4", "Chou4", 3543, 8071);
        add("JPN_CHOU3", "Chou3", 4724, 9252);
        add("JPN_CHOU2", "Chou2", 4374, 5748);
        // Upstream res has trailing spaces on Hagaki/Oufuku; kept verbatim.
        add("JPN_HAGAKI", "Hagaki ", 3937, 5827);
        add("JPN_OUFUKU", "Oufuku ", 5827, 7874);
        add("JPN_KAHU", "Kahu", 9449, 12681);
        add("JPN_KAKU2", "Kaku2", 9449, 13071);
        add("JPN_YOU4", "You4", 4134, 9252);
        add("JPN_OE_PHOTO_L", "L", 3500, 5000);
    }

    void add(const std::string& id, const std::string& label,
            int32_t widthMils, int32_t heightMils) {
        indexById[id] = sizes.size();
        sizes.push_back(PrintAttributes::MediaSize(id, label, "android", widthMils, heightMils, 0));
    }
};

StandardMediaSizes& standardMediaSizes() {
    static StandardMediaSizes sRegistry;
    return sRegistry;
}

const PrintAttributes::MediaSize& standardSize(const char* id) {
    StandardMediaSizes& registry = standardMediaSizes();
    std::lock_guard<std::mutex> guard(registry.lock);
    return registry.sizes[registry.indexById.at(id)];
}

// Java: sIdToMediaSizeMap.put from the predefined constructor.
void registerStandardMediaSize(const PrintAttributes::MediaSize& size) {
    StandardMediaSizes& registry = standardMediaSizes();
    std::lock_guard<std::mutex> guard(registry.lock);
    std::map<std::string, size_t>::iterator it = registry.indexById.find(size.getId());
    if (it != registry.indexById.end()) {
        registry.sizes[it->second] = size;
    } else {
        registry.indexById[size.getId()] = registry.sizes.size();
        registry.sizes.push_back(size);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// MediaSize
// ---------------------------------------------------------------------------

PrintAttributes::MediaSize::MediaSize(const std::string& id, const std::string& packageName,
        int32_t labelResId, int32_t widthMils, int32_t heightMils)
    : MediaSize(id, std::string(), packageName, widthMils, heightMils, labelResId) {
    // Build this mapping only for predefined media sizes.
    registerStandardMediaSize(*this);
}

PrintAttributes::MediaSize::MediaSize(const std::string& id, const std::string& label,
        int32_t widthMils, int32_t heightMils)
    : MediaSize(id, label, std::string(), widthMils, heightMils, 0) {
}

PrintAttributes::MediaSize::MediaSize(const std::string& id, const std::string& label,
        const std::string& packageName, int32_t widthMils, int32_t heightMils, int32_t labelResId)
    : mId(id), mLabel(label), mPackageName(packageName), mLabelResId(labelResId),
      mWidthMils(widthMils), mHeightMils(heightMils) {
    if (mId.empty()) {
        throw std::invalid_argument("id cannot be empty.");
    }
    if (mWidthMils <= 0) {
        throw std::invalid_argument("widthMils cannot be less than or equal to zero.");
    }
    if (mHeightMils <= 0) {
        throw std::invalid_argument("heightMils cannot be less than or equal to zero.");
    }
    // The label has to be either a string or a StringRes (Java XOR precondition).
    const bool hasLabel = !mLabel.empty();
    const bool hasRes = !mPackageName.empty() && mLabelResId != 0;
    if (hasLabel == hasRes) {
        throw std::invalid_argument("label cannot be empty.");
    }
}

std::vector<const PrintAttributes::MediaSize*> PrintAttributes::MediaSize::getAllPredefinedSizes() {
    StandardMediaSizes& registry = standardMediaSizes();
    std::lock_guard<std::mutex> guard(registry.lock);
    std::vector<const MediaSize*> definedMediaSizes;
    for (size_t i = 0; i < registry.sizes.size(); i++) {
        const std::string& id = registry.sizes[i].getId();
        if (id == "UNKNOWN_PORTRAIT" || id == "UNKNOWN_LANDSCAPE") {
            continue;
        }
        definedMediaSizes.push_back(&registry.sizes[i]);
    }
    return definedMediaSizes;
}

const std::string& PrintAttributes::MediaSize::getId() const {
    return mId;
}

const std::string& PrintAttributes::MediaSize::getLabel() const {
    return mLabel;
}

const std::string& PrintAttributes::MediaSize::getPackageName() const {
    return mPackageName;
}

int32_t PrintAttributes::MediaSize::getLabelResId() const {
    return mLabelResId;
}

int32_t PrintAttributes::MediaSize::getWidthMils() const {
    return mWidthMils;
}

int32_t PrintAttributes::MediaSize::getHeightMils() const {
    return mHeightMils;
}

bool PrintAttributes::MediaSize::isPortrait() const {
    return mHeightMils >= mWidthMils;
}

PrintAttributes::MediaSize PrintAttributes::MediaSize::asPortrait() const {
    if (isPortrait()) {
        return *this;
    }
    return MediaSize(mId, mLabel, mPackageName,
            std::min(mWidthMils, mHeightMils), std::max(mWidthMils, mHeightMils), mLabelResId);
}

PrintAttributes::MediaSize PrintAttributes::MediaSize::asLandscape() const {
    if (!isPortrait()) {
        return *this;
    }
    return MediaSize(mId, mLabel, mPackageName,
            std::max(mWidthMils, mHeightMils), std::min(mWidthMils, mHeightMils), mLabelResId);
}

const PrintAttributes::MediaSize* PrintAttributes::MediaSize::getStandardMediaSizeById(
        const std::string& id) {
    StandardMediaSizes& registry = standardMediaSizes();
    std::lock_guard<std::mutex> guard(registry.lock);
    std::map<std::string, size_t>::const_iterator it = registry.indexById.find(id);
    return (it == registry.indexById.end()) ? nullptr : &registry.sizes[it->second];
}

bool PrintAttributes::MediaSize::operator==(const MediaSize& other) const {
    return mWidthMils == other.mWidthMils && mHeightMils == other.mHeightMils;
}

bool PrintAttributes::MediaSize::operator!=(const MediaSize& other) const {
    return !(*this == other);
}

int32_t PrintAttributes::MediaSize::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mWidthMils;
    result = prime * result + mHeightMils;
    return result;
}

std::string PrintAttributes::MediaSize::toString() const {
    std::string s = "MediaSize{id: ";
    s += mId;
    s += ", label: ";
    s += mLabel;
    s += ", packageName: ";
    s += mPackageName;
    s += ", heightMils: ";
    s += std::to_string(mHeightMils);
    s += ", widthMils: ";
    s += std::to_string(mWidthMils);
    s += ", labelResId: ";
    s += std::to_string(mLabelResId);
    s += "}";
    return s;
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::UNKNOWN_PORTRAIT() {
    return standardSize("UNKNOWN_PORTRAIT");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::UNKNOWN_LANDSCAPE() {
    return standardSize("UNKNOWN_LANDSCAPE");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A0() {
    return standardSize("ISO_A0");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A1() {
    return standardSize("ISO_A1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A2() {
    return standardSize("ISO_A2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A3() {
    return standardSize("ISO_A3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A4() {
    return standardSize("ISO_A4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A5() {
    return standardSize("ISO_A5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A6() {
    return standardSize("ISO_A6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A7() {
    return standardSize("ISO_A7");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A8() {
    return standardSize("ISO_A8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A9() {
    return standardSize("ISO_A9");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_A10() {
    return standardSize("ISO_A10");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B0() {
    return standardSize("ISO_B0");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B1() {
    return standardSize("ISO_B1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B2() {
    return standardSize("ISO_B2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B3() {
    return standardSize("ISO_B3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B4() {
    return standardSize("ISO_B4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B5() {
    return standardSize("ISO_B5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B6() {
    return standardSize("ISO_B6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B7() {
    return standardSize("ISO_B7");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B8() {
    return standardSize("ISO_B8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B9() {
    return standardSize("ISO_B9");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_B10() {
    return standardSize("ISO_B10");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C0() {
    return standardSize("ISO_C0");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C1() {
    return standardSize("ISO_C1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C2() {
    return standardSize("ISO_C2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C3() {
    return standardSize("ISO_C3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C4() {
    return standardSize("ISO_C4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C5() {
    return standardSize("ISO_C5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C6() {
    return standardSize("ISO_C6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C7() {
    return standardSize("ISO_C7");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C8() {
    return standardSize("ISO_C8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C9() {
    return standardSize("ISO_C9");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ISO_C10() {
    return standardSize("ISO_C10");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_LETTER() {
    return standardSize("NA_LETTER");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_GOVT_LETTER() {
    return standardSize("NA_GOVT_LETTER");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_LEGAL() {
    return standardSize("NA_LEGAL");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_JUNIOR_LEGAL() {
    return standardSize("NA_JUNIOR_LEGAL");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_LEDGER() {
    return standardSize("NA_LEDGER");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_TABLOID() {
    return standardSize("NA_TABLOID");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_INDEX_3X5() {
    return standardSize("NA_INDEX_3X5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_INDEX_4X6() {
    return standardSize("NA_INDEX_4X6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_INDEX_5X8() {
    return standardSize("NA_INDEX_5X8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_MONARCH() {
    return standardSize("NA_MONARCH");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_QUARTO() {
    return standardSize("NA_QUARTO");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_FOOLSCAP() {
    return standardSize("NA_FOOLSCAP");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ANSI_C() {
    return standardSize("ANSI_C");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ANSI_D() {
    return standardSize("ANSI_D");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ANSI_E() {
    return standardSize("ANSI_E");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ANSI_F() {
    return standardSize("ANSI_F");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_A() {
    return standardSize("NA_ARCH_A");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_B() {
    return standardSize("NA_ARCH_B");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_C() {
    return standardSize("NA_ARCH_C");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_D() {
    return standardSize("NA_ARCH_D");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_E() {
    return standardSize("NA_ARCH_E");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_ARCH_E1() {
    return standardSize("NA_ARCH_E1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::NA_SUPER_B() {
    return standardSize("NA_SUPER_B");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ROC_8K() {
    return standardSize("ROC_8K");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::ROC_16K() {
    return standardSize("ROC_16K");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_1() {
    return standardSize("PRC_1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_2() {
    return standardSize("PRC_2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_3() {
    return standardSize("PRC_3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_4() {
    return standardSize("PRC_4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_5() {
    return standardSize("PRC_5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_6() {
    return standardSize("PRC_6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_7() {
    return standardSize("PRC_7");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_8() {
    return standardSize("PRC_8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_9() {
    return standardSize("PRC_9");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_10() {
    return standardSize("PRC_10");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::PRC_16K() {
    return standardSize("PRC_16K");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::OM_PA_KAI() {
    return standardSize("OM_PA_KAI");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::OM_DAI_PA_KAI() {
    return standardSize("OM_DAI_PA_KAI");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::OM_JUURO_KU_KAI() {
    return standardSize("OM_JUURO_KU_KAI");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B0() {
    return standardSize("JIS_B0");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B1() {
    return standardSize("JIS_B1");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B2() {
    return standardSize("JIS_B2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B3() {
    return standardSize("JIS_B3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B4() {
    return standardSize("JIS_B4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B5() {
    return standardSize("JIS_B5");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B6() {
    return standardSize("JIS_B6");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B7() {
    return standardSize("JIS_B7");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B8() {
    return standardSize("JIS_B8");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B9() {
    return standardSize("JIS_B9");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_B10() {
    return standardSize("JIS_B10");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JIS_EXEC() {
    return standardSize("JIS_EXEC");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_CHOU4() {
    return standardSize("JPN_CHOU4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_CHOU3() {
    return standardSize("JPN_CHOU3");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_CHOU2() {
    return standardSize("JPN_CHOU2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_HAGAKI() {
    return standardSize("JPN_HAGAKI");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_OUFUKU() {
    return standardSize("JPN_OUFUKU");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_KAHU() {
    return standardSize("JPN_KAHU");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_KAKU2() {
    return standardSize("JPN_KAKU2");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_YOU4() {
    return standardSize("JPN_YOU4");
}

const PrintAttributes::MediaSize& PrintAttributes::MediaSize::JPN_OE_PHOTO_L() {
    return standardSize("JPN_OE_PHOTO_L");
}

// ---------------------------------------------------------------------------
// Resolution
// ---------------------------------------------------------------------------

PrintAttributes::Resolution::Resolution(const std::string& id, const std::string& label,
        int32_t horizontalDpi, int32_t verticalDpi)
    : mId(id), mLabel(label), mHorizontalDpi(horizontalDpi), mVerticalDpi(verticalDpi) {
    if (mId.empty()) {
        throw std::invalid_argument("id cannot be empty.");
    }
    if (mLabel.empty()) {
        throw std::invalid_argument("label cannot be empty.");
    }
    if (mHorizontalDpi <= 0) {
        throw std::invalid_argument("horizontalDpi cannot be less than or equal to zero.");
    }
    if (mVerticalDpi <= 0) {
        throw std::invalid_argument("verticalDpi cannot be less than or equal to zero.");
    }
}

const std::string& PrintAttributes::Resolution::getId() const {
    return mId;
}

const std::string& PrintAttributes::Resolution::getLabel() const {
    return mLabel;
}

int32_t PrintAttributes::Resolution::getHorizontalDpi() const {
    return mHorizontalDpi;
}

int32_t PrintAttributes::Resolution::getVerticalDpi() const {
    return mVerticalDpi;
}

bool PrintAttributes::Resolution::operator==(const Resolution& other) const {
    return mHorizontalDpi == other.mHorizontalDpi && mVerticalDpi == other.mVerticalDpi;
}

bool PrintAttributes::Resolution::operator!=(const Resolution& other) const {
    return !(*this == other);
}

int32_t PrintAttributes::Resolution::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mHorizontalDpi;
    result = prime * result + mVerticalDpi;
    return result;
}

std::string PrintAttributes::Resolution::toString() const {
    std::string s = "Resolution{id: ";
    s += mId;
    s += ", label: ";
    s += mLabel;
    s += ", horizontalDpi: ";
    s += std::to_string(mHorizontalDpi);
    s += ", verticalDpi: ";
    s += std::to_string(mVerticalDpi);
    s += "}";
    return s;
}

// ---------------------------------------------------------------------------
// Margins
// ---------------------------------------------------------------------------

const PrintAttributes::Margins PrintAttributes::Margins::NO_MARGINS(0, 0, 0, 0);

PrintAttributes::Margins::Margins(int32_t leftMils, int32_t topMils,
        int32_t rightMils, int32_t bottomMils)
    : mLeftMils(leftMils), mTopMils(topMils), mRightMils(rightMils), mBottomMils(bottomMils) {
}

int32_t PrintAttributes::Margins::getLeftMils() const {
    return mLeftMils;
}

int32_t PrintAttributes::Margins::getTopMils() const {
    return mTopMils;
}

int32_t PrintAttributes::Margins::getRightMils() const {
    return mRightMils;
}

int32_t PrintAttributes::Margins::getBottomMils() const {
    return mBottomMils;
}

bool PrintAttributes::Margins::operator==(const Margins& other) const {
    return mBottomMils == other.mBottomMils && mLeftMils == other.mLeftMils
            && mRightMils == other.mRightMils && mTopMils == other.mTopMils;
}

bool PrintAttributes::Margins::operator!=(const Margins& other) const {
    return !(*this == other);
}

int32_t PrintAttributes::Margins::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mBottomMils;
    result = prime * result + mLeftMils;
    result = prime * result + mRightMils;
    result = prime * result + mTopMils;
    return result;
}

std::string PrintAttributes::Margins::toString() const {
    std::string s = "Margins{leftMils: ";
    s += std::to_string(mLeftMils);
    s += ", topMils: ";
    s += std::to_string(mTopMils);
    s += ", rightMils: ";
    s += std::to_string(mRightMils);
    s += ", bottomMils: ";
    s += std::to_string(mBottomMils);
    s += "}";
    return s;
}

// ---------------------------------------------------------------------------
// PrintAttributes
// ---------------------------------------------------------------------------

PrintAttributes::PrintAttributes(const PrintAttributes& other)
    : mMediaSize(other.mMediaSize ? new MediaSize(*other.mMediaSize) : nullptr),
      mResolution(other.mResolution ? new Resolution(*other.mResolution) : nullptr),
      mMinMargins(other.mMinMargins ? new Margins(*other.mMinMargins) : nullptr),
      mColorMode(other.mColorMode),
      mDuplexMode(other.mDuplexMode) {
}

PrintAttributes& PrintAttributes::operator=(const PrintAttributes& other) {
    if (this == &other) {
        return *this;
    }
    copyFrom(other);
    return *this;
}

PrintAttributes::~PrintAttributes() {
    delete mMediaSize;
    delete mResolution;
    delete mMinMargins;
}

const PrintAttributes::MediaSize* PrintAttributes::getMediaSize() const {
    return mMediaSize;
}

void PrintAttributes::setMediaSize(const MediaSize& mediaSize) {
    // Copy before releasing: setMediaSize(*getMediaSize()) must stay safe.
    const MediaSize* copy = new MediaSize(mediaSize);
    delete mMediaSize;
    mMediaSize = copy;
}

const PrintAttributes::Resolution* PrintAttributes::getResolution() const {
    return mResolution;
}

void PrintAttributes::setResolution(const Resolution& resolution) {
    const Resolution* copy = new Resolution(resolution);
    delete mResolution;
    mResolution = copy;
}

const PrintAttributes::Margins* PrintAttributes::getMinMargins() const {
    return mMinMargins;
}

void PrintAttributes::setMinMargins(const Margins& margins) {
    const Margins* copy = new Margins(margins);
    delete mMinMargins;
    mMinMargins = copy;
}

int32_t PrintAttributes::getColorMode() const {
    return mColorMode;
}

void PrintAttributes::setColorMode(int32_t colorMode) {
    enforceValidColorMode(colorMode);
    mColorMode = colorMode;
}

bool PrintAttributes::isPortrait() const {
    // Java dereferences straight into an NPE on an unset media size; this
    // port's error style is LOGE + the portrait default (PrintedPdfDocument
    // ctor precedent) — reachable only through the dialog-less print seam,
    // which upstream never produced.
    if (mMediaSize == nullptr) {
        LOGE("PrintAttributes: isPortrait without a media size");
        return true;
    }
    return mMediaSize->isPortrait();
}

int32_t PrintAttributes::getDuplexMode() const {
    return mDuplexMode;
}

void PrintAttributes::setDuplexMode(int32_t duplexMode) {
    enforceValidDuplexMode(duplexMode);
    mDuplexMode = duplexMode;
}

PrintAttributes PrintAttributes::asPortrait() const {
    if (isPortrait()) {
        return *this;
    }

    PrintAttributes attributes;

    // Rotate the media size. (Reaching the rotation means isPortrait() was
    // false, which requires a media size to be set.)
    attributes.setMediaSize(getMediaSize()->asPortrait());

    // Rotate the resolution. An unset resolution stays unset (Java would NPE
    // on it; unset-in/unset-out matches the margins pass-through below).
    const Resolution* oldResolution = getResolution();
    if (oldResolution != nullptr) {
        const Resolution newResolution(oldResolution->getId(), oldResolution->getLabel(),
                oldResolution->getVerticalDpi(), oldResolution->getHorizontalDpi());
        attributes.setResolution(newResolution);
    }

    // Do not rotate the physical margins. Java hands the @Nullable
    // getMinMargins() straight to setMinMargins(), which just assigns the
    // null reference: unset margins stay unset (nothing is dereferenced).
    if (getMinMargins() != nullptr) {
        attributes.setMinMargins(*getMinMargins());
    }

    attributes.setColorMode(getColorMode());
    attributes.setDuplexMode(getDuplexMode());

    return attributes;
}

PrintAttributes PrintAttributes::asLandscape() const {
    if (!isPortrait()) {
        return *this;
    }
    if (getMediaSize() == nullptr) {
        // Unset media size: isPortrait() above reported the portrait
        // default, but there is nothing to rotate (Java NPEs here; LOGE +
        // refusal is this port's style).
        LOGE("PrintAttributes: asLandscape without a media size");
        return *this;
    }

    PrintAttributes attributes;

    // Rotate the media size.
    attributes.setMediaSize(getMediaSize()->asLandscape());

    // Rotate the resolution (unset stays unset, see asPortrait()).
    const Resolution* oldResolution = getResolution();
    if (oldResolution != nullptr) {
        const Resolution newResolution(oldResolution->getId(), oldResolution->getLabel(),
                oldResolution->getVerticalDpi(), oldResolution->getHorizontalDpi());
        attributes.setResolution(newResolution);
    }

    // Do not rotate the physical margins (Java: nullable pass-through, see
    // asPortrait()).
    if (getMinMargins() != nullptr) {
        attributes.setMinMargins(*getMinMargins());
    }

    attributes.setColorMode(getColorMode());
    attributes.setDuplexMode(getDuplexMode());

    return attributes;
}

bool PrintAttributes::operator==(const PrintAttributes& other) const {
    if (this == &other) {
        return true;
    }
    if (mColorMode != other.mColorMode) {
        return false;
    }
    if (mDuplexMode != other.mDuplexMode) {
        return false;
    }
    if (mMinMargins == nullptr) {
        if (other.mMinMargins != nullptr) {
            return false;
        }
    } else if (!(*mMinMargins == *other.mMinMargins)) {
        return false;
    }
    if (mMediaSize == nullptr) {
        if (other.mMediaSize != nullptr) {
            return false;
        }
    } else if (!(*mMediaSize == *other.mMediaSize)) {
        return false;
    }
    if (mResolution == nullptr) {
        if (other.mResolution != nullptr) {
            return false;
        }
    } else if (!(*mResolution == *other.mResolution)) {
        return false;
    }
    return true;
}

bool PrintAttributes::operator!=(const PrintAttributes& other) const {
    return !(*this == other);
}

int32_t PrintAttributes::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mColorMode;
    result = prime * result + mDuplexMode;
    result = prime * result + ((mMinMargins == nullptr) ? 0 : mMinMargins->hashCode());
    result = prime * result + ((mMediaSize == nullptr) ? 0 : mMediaSize->hashCode());
    result = prime * result + ((mResolution == nullptr) ? 0 : mResolution->hashCode());
    return result;
}

std::string PrintAttributes::toString() const {
    std::string s = "PrintAttributes{mediaSize: ";
    s += (mMediaSize != nullptr) ? mMediaSize->toString() : std::string("null");
    if (mMediaSize != nullptr) {
        s += ", orientation: ";
        s += mMediaSize->isPortrait() ? "portrait" : "landscape";
    } else {
        s += ", orientation: null";
    }
    s += ", resolution: ";
    s += (mResolution != nullptr) ? mResolution->toString() : std::string("null");
    s += ", minMargins: ";
    s += (mMinMargins != nullptr) ? mMinMargins->toString() : std::string("null");
    s += ", colorMode: ";
    s += colorModeToString(mColorMode);
    s += ", duplexMode: ";
    s += duplexModeToString(mDuplexMode);
    s += "}";
    return s;
}

void PrintAttributes::clear() {
    delete mMediaSize;
    delete mResolution;
    delete mMinMargins;
    mMediaSize = nullptr;
    mResolution = nullptr;
    mMinMargins = nullptr;
    mColorMode = 0;
    mDuplexMode = 0;
}

void PrintAttributes::copyFrom(const PrintAttributes& other) {
    if (this == &other) {
        return;
    }

    // Allocate before releasing so a throwing clone leaves this intact.
    const MediaSize* mediaSize = other.mMediaSize ? new MediaSize(*other.mMediaSize) : nullptr;
    const Resolution* resolution = other.mResolution ? new Resolution(*other.mResolution) : nullptr;
    const Margins* minMargins = other.mMinMargins ? new Margins(*other.mMinMargins) : nullptr;

    delete mMediaSize;
    delete mResolution;
    delete mMinMargins;

    mMediaSize = mediaSize;
    mResolution = resolution;
    mMinMargins = minMargins;

    mColorMode = other.mColorMode;
    mDuplexMode = other.mDuplexMode;
}

std::string PrintAttributes::colorModeToString(int32_t colorMode) {
    switch (colorMode) {
    case COLOR_MODE_MONOCHROME:
        return "COLOR_MODE_MONOCHROME";
    case COLOR_MODE_COLOR:
        return "COLOR_MODE_COLOR";
    default:
        return "COLOR_MODE_UNKNOWN";
    }
}

std::string PrintAttributes::duplexModeToString(int32_t duplexMode) {
    switch (duplexMode) {
    case DUPLEX_MODE_NONE:
        return "DUPLEX_MODE_NONE";
    case DUPLEX_MODE_LONG_EDGE:
        return "DUPLEX_MODE_LONG_EDGE";
    case DUPLEX_MODE_SHORT_EDGE:
        return "DUPLEX_MODE_SHORT_EDGE";
    default:
        return "DUPLEX_MODE_UNKNOWN";
    }
}

void PrintAttributes::enforceValidColorMode(int32_t colorMode) {
    const int32_t bitCount = static_cast<int32_t>(
            std::bitset<32>(static_cast<uint32_t>(colorMode)).count());
    if ((colorMode & VALID_COLOR_MODES) == 0 || bitCount != 1) {
        throw std::invalid_argument("invalid color mode: " + std::to_string(colorMode));
    }
}

void PrintAttributes::enforceValidDuplexMode(int32_t duplexMode) {
    const int32_t bitCount = static_cast<int32_t>(
            std::bitset<32>(static_cast<uint32_t>(duplexMode)).count());
    if ((duplexMode & VALID_DUPLEX_MODES) == 0 || bitCount != 1) {
        throw std::invalid_argument("invalid duplex mode: " + std::to_string(duplexMode));
    }
}

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

PrintAttributes::Builder::Builder() : mAttributes(new PrintAttributes()) {
}

PrintAttributes::Builder::Builder(const Builder& other)
    : mAttributes(new PrintAttributes(*other.mAttributes)) {
}

PrintAttributes::Builder& PrintAttributes::Builder::operator=(const Builder& other) {
    if (this == &other) {
        return *this;
    }
    PrintAttributes* copy = new PrintAttributes(*other.mAttributes);
    delete mAttributes;
    mAttributes = copy;
    return *this;
}

PrintAttributes::Builder::~Builder() {
    delete mAttributes;
}

PrintAttributes::Builder& PrintAttributes::Builder::setMediaSize(const MediaSize& mediaSize) {
    mAttributes->setMediaSize(mediaSize);
    return *this;
}

PrintAttributes::Builder& PrintAttributes::Builder::setResolution(const Resolution& resolution) {
    mAttributes->setResolution(resolution);
    return *this;
}

PrintAttributes::Builder& PrintAttributes::Builder::setMinMargins(const Margins& margins) {
    mAttributes->setMinMargins(margins);
    return *this;
}

PrintAttributes::Builder& PrintAttributes::Builder::setColorMode(int32_t colorMode) {
    mAttributes->setColorMode(colorMode);
    return *this;
}

PrintAttributes::Builder& PrintAttributes::Builder::setDuplexMode(int32_t duplexMode) {
    mAttributes->setDuplexMode(duplexMode);
    return *this;
}

PrintAttributes PrintAttributes::Builder::build() const {
    return *mAttributes;
}

} // namespace print
} // namespace cdroid
