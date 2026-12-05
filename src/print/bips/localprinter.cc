/* Port of com.android.bips.LocalPrinter. */
#include <bips/localprinter.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <utility>
#include <vector>

#include <bips/builtinprintservice.h>
#include <bips/localdiscoverysession.h>
#include <net/ipp/mediasizes.h>
#include <porting/cdlog.h>
#include <print/printercapabilitiesinfo.h>
#include <print/printerinfo.h>

namespace cdroid {
namespace bips {

namespace {

int64_t nowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count();
}

/**
 * pwg name -> standard MediaSize registry id (Java MediaSizes
 * mNameToSizeMap rows that resolve to framework constants).
 */
const std::pair<const char*, const char*> kStandardMediaSizes[] = {
    { "na_letter_8.5x11in", "NA_LETTER" },
    { "na_legal_8.5x14in", "NA_LEGAL" },
    { "iso_a3_297x420mm", "ISO_A3" },
    { "iso_a4_210x297mm", "ISO_A4" },
    { "iso_a5_148x210mm", "ISO_A5" },
    { "jpn_hagaki_100x148mm", "JPN_HAGAKI" },
    { "jis_b4_257x364mm", "JIS_B4" },
    { "jis_b5_182x257mm", "JIS_B5" },
    { "na_ledger_11x17in", "NA_TABLOID" },
    { "iso_a0_841x1189mm", "ISO_A0" },
    { "iso_a1_594x841mm", "ISO_A1" },
    { "iso_a2_420x594mm", "ISO_A2" },
    { "na_c_17x22in", "ANSI_C" },
    { "na_d_22x34in", "ANSI_D" },
    { "na_e_34x44in", "ANSI_E" },
    { "asme_f_28x40in", "ANSI_F" },
    { "na_arch-a_9x12in", "NA_ARCH_A" },
    { "na_arch-b_12x18in", "NA_ARCH_B" },
    { "na_arch-c_18x24in", "NA_ARCH_C" },
    { "na_arch-d_24x36in", "NA_ARCH_D" },
    { "na_arch-e_36x48in", "NA_ARCH_E" },
    { "na_wide-format_30x42in", "NA_ARCH_E1" },
    { "na_super-b_13x19in", "NA_SUPER_B" },
};

/**
 * pwg name -> custom MediaSize (Java constructs these with
 * context-resolved labels; the English defaults stand in -- framework
 * string resources are not extended for this port).
 */
struct CustomMediaSize {
    const char* pwgName;
    const char* label;
    int32_t widthMils;
    int32_t heightMils;
};

const CustomMediaSize kCustomMediaSizes[] = {
    { "na_index-4x6_4x6in", "4x6 in", 4000, 6000 },
    { "na_govt-letter_8x10in", "8x10 in", 8000, 10000 },
    { "na_5x7_5x7in", "5x7 in", 5000, 7000 },
    { "om_dsc-photo_89x119mm", "89x119 mm", 3504, 4685 },
    { "om_card_54x86mm", "54x86 mm", 2126, 3386 },
    { "oe_photo-l_3.5x5in", "Photo L", 3500, 5000 },
    // Envelopes the stock ippeveprinter advertises; framework MediaSize has
    // no constants for them, so they ride the custom-size path.
    { "na_number-10_4.125x9.5in", "#10 Envelope", 4125, 9500 },
    { "iso_dl_110x220mm", "DL Envelope", 4331, 8661 },
};

const char* standardIdForPwg(const std::string& pwgName) {
    for (const auto& entry : kStandardMediaSizes) {
        if (pwgName == entry.first) {
            return entry.second;
        }
    }
    return nullptr;
}

const CustomMediaSize* customForPwg(const std::string& pwgName) {
    for (const CustomMediaSize& entry : kCustomMediaSizes) {
        if (pwgName == entry.pwgName) {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace

LocalPrinter::LocalPrinter(BuiltInPrintService* printService, LocalDiscoverySession* session,
        const DiscoveredPrinter& discoveredPrinter)
    : mPrintService(printService)
    , mSession(session)
    , mPrinterId(discoveredPrinter.getId(printService))
    , mLastSeenTime(nowMillis())
    , mDiscoveredPrinter(discoveredPrinter)
{
}

LocalPrinter::~LocalPrinter() {
    // Outstanding capability requests must not fire into a dead record.
    mPrintService->getCapabilitiesCache()->cancel(mRequestHandle);
}

std::string LocalPrinter::getAddress() const {
    if (mHasCapabilities) {
        const std::string& uri = mCapabilities.printerUri.empty()
                ? mDiscoveredPrinter.getPath()
                : mCapabilities.printerUri;
        std::string scheme;
        std::string host;
        int port = -1;
        std::string path;
        if (DiscoveredPrinter::parseUri(uri, &scheme, &host, &port, &path)) {
            return host;
        }
    }
    return std::string();
}

bool LocalPrinter::isExpired() const {
    return !mFound
            && (nowMillis() - mLastSeenTime)
                    > LocalDiscoverySession::PRINTER_EXPIRATION_MILLIS;
}

const cdroid::net::ipp::LocalPrinterCapabilities* LocalPrinter::getCapabilities() const {
    return mHasCapabilities ? &mCapabilities : nullptr;
}

std::unique_ptr<cdroid::print::PrinterInfo> LocalPrinter::createPrinterInfo(bool knownGood) {
    if (!mHasCapabilities) {
        if (!knownGood) {
            // Ignore unknown LAN printers with no caps
            return nullptr;
        }
    } else if (!mCapabilities.isSupported) {
        // Fail out if capabilities indicate not-supported.
        return nullptr;
    }

    // Get the most recently discovered version of this printer
    const DiscoveredPrinter* printer = mPrintService->getDiscovery()->getPrinter(
            mDiscoveredPrinter.getUri());
    if (printer == nullptr) {
        return nullptr;
    }
    /* A uuid-only placeholder (a saved canonical line replayed before mDNS
     * reported the printer) carries no name and no connect path; it is not
     * a usable printer yet. Builder(id, "") would throw below -- wait for
     * the mDNS/caps completion to re-handle this printer instead. */
    if (printer->getName().empty() && printer->getPath().empty()) {
        return nullptr;
    }

    const bool idle = mFound && mHasCapabilities;
    cdroid::print::PrinterInfo::Builder builder(mPrinterId, printer->getName(),
            idle ? cdroid::print::PrinterInfo::STATUS_IDLE
                 : cdroid::print::PrinterInfo::STATUS_UNAVAILABLE);
    builder.setDescription(mPrintService->getDescription(mDiscoveredPrinter));

    if (mHasCapabilities) {
        // Add capabilities if we have them
        cdroid::print::PrinterCapabilitiesInfo::Builder capabilitiesBuilder(mPrinterId);
        buildCapabilities(mCapabilities, capabilitiesBuilder);
        builder.setCapabilities(capabilitiesBuilder.build());
    }

    return std::unique_ptr<cdroid::print::PrinterInfo>(
            new cdroid::print::PrinterInfo(builder.build()));
}

void LocalPrinter::onCapabilities(
        const cdroid::net::ipp::LocalPrinterCapabilities* capabilities) {
    if (mSession->isDestroyed() || !mSession->isKnown(mPrinterId)) {
        return;
    }

    if (capabilities == nullptr) {
        mSession->removePrinters(std::vector<cdroid::print::PrinterId>{mPrinterId});
    } else {
        mCapabilities = *capabilities;
        mHasCapabilities = true;
        mSession->handlePrinter(this);
    }
}

const cdroid::print::PrinterId& LocalPrinter::getPrinterId() const {
    return mPrinterId;
}

bool LocalPrinter::isFound() const {
    return mFound;
}

void LocalPrinter::found(const DiscoveredPrinter& printer) {
    mDiscoveredPrinter = printer;
    mLastSeenTime = nowMillis();
    mFound = true;

    // Check for cached capabilities
    const cdroid::net::ipp::LocalPrinterCapabilities* capabilities =
            mPrintService->getCapabilitiesCache()->get(mDiscoveredPrinter);

    if (capabilities != nullptr) {
        // Report current capabilities
        onCapabilities(capabilities);
    } else {
        // Announce printer and fetch capabilities immediately if possible
        mSession->handlePrinter(this);
        mPrintService->getCapabilitiesCache()->cancel(mRequestHandle);
        LocalPrinter* self = this;
        mRequestHandle = mPrintService->getCapabilitiesCache()->request(mDiscoveredPrinter,
                mSession->isPriority(mPrinterId),
                [self](cdroid::net::ipp::LocalPrinterCapabilities* owned) {
                    // Runs on the service thread; self is the session-owned
                    // record (the request is cancelled in ~LocalPrinter).
                    if (owned == nullptr) {
                        self->onCapabilities(nullptr);
                    } else {
                        const cdroid::net::ipp::LocalPrinterCapabilities copy = *owned;
                        delete owned;
                        self->onCapabilities(&copy);
                    }
                });
    }
}

void LocalPrinter::track() {
    // CDROID seam (module plan): upstream track() only maintained a P2P
    // connection; here tracking unconditionally forces a fresh capabilities
    // fetch and a republish, so state tracking actually refreshes printer
    // state. (The old `!mHasCapabilities || mTracking` condition was always
    // true — mTracking had just been set — and is gone.)
    mTracking = true;
    mPrintService->getCapabilitiesCache()->remove(mDiscoveredPrinter.getPath());
    found(mDiscoveredPrinter);
}

void LocalPrinter::stopTracking() {
    mTracking = false;
}

void LocalPrinter::notFound() {
    mFound = false;
    mLastSeenTime = nowMillis();
}

std::string LocalPrinter::getUuid() const {
    return mDiscoveredPrinter.getUuid();
}

const DiscoveredPrinter& LocalPrinter::getDiscoveredPrinter() const {
    return mDiscoveredPrinter;
}

std::string LocalPrinter::toString() const {
    return mDiscoveredPrinter.toString();
}

const cdroid::print::PrintAttributes::MediaSize* LocalPrinter::toMediaSize(
        const std::string& pwgName) {
    const char* standardId = standardIdForPwg(pwgName);
    if (standardId != nullptr) {
        return cdroid::print::PrintAttributes::MediaSize::getStandardMediaSizeById(standardId);
    }
    return nullptr; // custom sizes are constructed per call (see buildCapabilities)
}

int LocalPrinter::toMediaCode(const cdroid::print::PrintAttributes::MediaSize& mediaSize) {
    // Note: the media size may be oriented and not match, so check by ID
    // (upstream comment).
    for (const auto& entry : kStandardMediaSizes) {
        const cdroid::print::PrintAttributes::MediaSize* size =
                cdroid::print::PrintAttributes::MediaSize::getStandardMediaSizeById(entry.second);
        if (size != nullptr && size->getId() == mediaSize.getId()) {
            return cdroid::net::ipp::toMediaCode(entry.first);
        }
    }
    for (const CustomMediaSize& entry : kCustomMediaSizes) {
        if (mediaSize.getId() == entry.pwgName) {
            return cdroid::net::ipp::toMediaCode(entry.pwgName);
        }
    }
    return 0;
}

void LocalPrinter::buildCapabilities(
        const cdroid::net::ipp::LocalPrinterCapabilities& capabilities,
        cdroid::print::PrinterCapabilitiesInfo::Builder& builder) {
    using cdroid::print::PrintAttributes;

    builder.setColorModes(
            PrintAttributes::COLOR_MODE_MONOCHROME
                    | (capabilities.color ? PrintAttributes::COLOR_MODE_COLOR : 0),
            capabilities.color ? PrintAttributes::COLOR_MODE_COLOR
                               : PrintAttributes::COLOR_MODE_MONOCHROME);

    std::string defaultMediaName = capabilities.mediaDefault;
    if (defaultMediaName.empty()
            || cdroid::net::ipp::toMediaCode(defaultMediaName) == 0) {
        defaultMediaName = cdroid::net::ipp::defaultMediaName();
    }

    // Known media names (upstream: supportedMediaSizes codes -> names;
    // here the net capabilities already carry pwg names).
    std::vector<std::string> mediaNames;
    for (const std::string& name : capabilities.supportedMediaNames) {
        const bool known = standardIdForPwg(name) != nullptr || customForPwg(name) != nullptr;
        if (known && std::find(mediaNames.begin(), mediaNames.end(), name)
                        == mediaNames.end()) {
            mediaNames.push_back(name);
        }
    }

    if (mediaNames.empty()) {
        for (const std::string& name : cdroid::net::ipp::defaultMediaNames()) {
            mediaNames.push_back(name);
        }
    }

    if (std::find(mediaNames.begin(), mediaNames.end(), defaultMediaName)
            == mediaNames.end()) {
        defaultMediaName = mediaNames[0];
    }

    // Add media sizes without duplicates
    for (const std::string& mediaName : mediaNames) {
        const PrintAttributes::MediaSize* standard = toMediaSize(mediaName);
        if (standard != nullptr) {
            builder.addMediaSize(*standard, mediaName == defaultMediaName);
            continue;
        }
        const CustomMediaSize* custom = customForPwg(mediaName);
        if (custom != nullptr) {
            builder.addMediaSize(
                    PrintAttributes::MediaSize(custom->pwgName, custom->label,
                            custom->widthMils, custom->heightMils),
                    mediaName == defaultMediaName);
        }
    }

    builder.addResolution(PrintAttributes::Resolution("300dpi", "300 dpi", 300, 300), true);

    if (capabilities.duplex) {
        builder.setDuplexModes(
                PrintAttributes::DUPLEX_MODE_NONE | PrintAttributes::DUPLEX_MODE_LONG_EDGE
                        | PrintAttributes::DUPLEX_MODE_SHORT_EDGE,
                PrintAttributes::DUPLEX_MODE_NONE);
    }

    if (capabilities.borderless) {
        builder.setMinMargins(PrintAttributes::Margins(0, 0, 0, 0));
    }
}

} // namespace bips
} // namespace cdroid
