/*
 * C++ port of com.android.bips.LocalPrinter: a session-specific printer
 * record. Encapsulates logic for getting the latest printer capabilities
 * as necessary.
 *
 * The P2P branches (P2pPrinterConnection tracking, isP2p fast paths) are
 * not ported -- no Wi-Fi Direct in this cluster.
 *
 * Media sizes: upstream LocalPrinterCapabilities.buildCapabilities()
 * consulted the jni MediaSizes instance (context-resolved labels); the
 * pwg-name <-> PrintAttributes::MediaSize bridge lives here as statics
 * (toMediaSize/toMediaCode), joining through
 * PrintAttributes::MediaSize::getStandardMediaSizeById where a standard
 * registry size matches and constructing the same custom sizes Java did.
 */
#ifndef __CDROID_BIPS_LOCALPRINTER_H__
#define __CDROID_BIPS_LOCALPRINTER_H__

#include <bips/discoveredprinter.h>
#include <bips/ipp/capabilitiescache.h>
#include <net/ipp/localprintercapabilities.h>
#include <print/printattributes.h>
#include <print/printercapabilitiesinfo.h>
#include <print/printerid.h>
#include <print/printerinfo.h>

#include <memory>
#include <string>

namespace cdroid {
namespace bips {

class BuiltInPrintService;
class LocalDiscoverySession;

class LocalPrinter final {
public:
    LocalPrinter(BuiltInPrintService* printService, LocalDiscoverySession* session,
            const DiscoveredPrinter& discoveredPrinter);

    ~LocalPrinter();

    /** Return the host of the printer or "" if not known. */
    std::string getAddress() const;

    /** Return true if this printer should be aged out. */
    bool isExpired() const;

    /** Return capabilities or nullptr if not present. */
    const cdroid::net::ipp::LocalPrinterCapabilities* getCapabilities() const;

    /**
     * Create a PrinterInfo from this record.
     *
     * @param knownGood whether the printer may be reported without
     *        capabilities (upstream: persisted known-good set)
     * @return the built record, or nullptr when none is possible
     *         (PrinterInfo has no default constructor, so the Java null
     *         return maps to an empty unique_ptr)
     */
    std::unique_ptr<cdroid::print::PrinterInfo> createPrinterInfo(bool knownGood);

    /**
     * Capabilities arrived (non-owning; nullptr = failure). Removes or
     * republishes the printer through the session like upstream.
     */
    void onCapabilities(const cdroid::net::ipp::LocalPrinterCapabilities* capabilities);

    const cdroid::print::PrinterId& getPrinterId() const;

    /** Return true if the printer is in a "found" state according to discoveries. */
    bool isFound() const;

    /** Indicate the printer was found and gather capabilities if we don't have them. */
    void found(const DiscoveredPrinter& printer);

    /** Begin tracking (getting latest capabilities) for this printer. */
    void track();

    /** Stop tracking this printer. */
    void stopTracking();

    /** Mark this printer as not found (will eventually expire). */
    void notFound();

    /** Return the UUID for this printer if it is known ("" when not). */
    std::string getUuid() const;

    const DiscoveredPrinter& getDiscoveredPrinter() const;

    std::string toString() const;

    /*
     * Media bridge (jni MediaSizes.toMediaSize / toMediaCode): map a pwg
     * media name ("iso_a4_210x297mm") to the standard MediaSize registry
     * instance (nullptr when the name is unknown), and a MediaSize back to
     * the backend code (0 when unknown).
     */
    static const cdroid::print::PrintAttributes::MediaSize* toMediaSize(
            const std::string& pwgName);
    static int toMediaCode(const cdroid::print::PrintAttributes::MediaSize& mediaSize);

    /** CDROID seam: fill PrinterCapabilitiesInfo from net capabilities. */
    static void buildCapabilities(const cdroid::net::ipp::LocalPrinterCapabilities& capabilities,
            cdroid::print::PrinterCapabilitiesInfo::Builder& builder);

private:
    BuiltInPrintService* mPrintService;
    LocalDiscoverySession* mSession;
    cdroid::print::PrinterId mPrinterId;
    int64_t mLastSeenTime = 0; // SystemClock.uptimeMillis analog
    bool mFound = true;
    bool mTracking = false;
    cdroid::net::ipp::LocalPrinterCapabilities mCapabilities;
    bool mHasCapabilities = false;
    DiscoveredPrinter mDiscoveredPrinter;

    /** Outstanding capabilities request (cancelled on destruction). */
    std::shared_ptr<CapabilitiesCache::RequestHandle> mRequestHandle;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_LOCALPRINTER_H__ */
