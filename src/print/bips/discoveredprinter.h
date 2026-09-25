/*
 * C++ port of com.android.bips.discovery.DiscoveredPrinter: represents a
 * network-visible printer. Value type; the Java Uri members become plain
 * "ipp://host:port/path" strings (empty string = the Java null uri).
 *
 * The Java JSON read/write persistence is not ported here (SavedDiscovery's
 * persistence is a line-based file in this cluster; see saveddiscovery.h).
 */
#ifndef __CDROID_BIPS_DISCOVEREDPRINTER_H__
#define __CDROID_BIPS_DISCOVEREDPRINTER_H__

#include <print/printerid.h>

#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class BuiltInPrintService;

class DiscoveredPrinter final {
public:
    /**
     * Construct minimal information about a network printer.
     *
     * @param uuid     Unique identification of the network printer ("urn:uuid:..."
     *                 form), or "" if not reported
     * @param name     Self-identified printer or service name
     * @param paths    One or more network paths ("ipp://host:port/path") at
     *                 which the printer is currently available
     * @param location Self-advertised location of the printer, or ""
     */
    DiscoveredPrinter(const std::string& uuid, const std::string& name,
            const std::vector<std::string>& paths, const std::string& location);

    /** Single-path convenience overload (Java's 4-arg constructor). */
    DiscoveredPrinter(const std::string& uuid, const std::string& name,
            const std::string& path, const std::string& location);

    /**
     * CDROID seam for manual entry: a printer whose only knowledge is its
     * "ipp://host:port/path" uri; the name defaults to the host.
     */
    static DiscoveredPrinter fromManualEntry(const std::string& uri);

    /** UUID uniquely identifying the print service, or "" if not reported. */
    const std::string& getUuid() const;

    /** User-visible name for the print service. */
    const std::string& getName() const;

    /** Location of the device or "" if not reported. */
    const std::string& getLocation() const;

    /** Resource path at which the print service can be reached (paths[0]). */
    const std::string& getPath() const;

    /** All paths at which this printer can be reached. Includes "path". */
    const std::vector<std::string>& getPaths() const;

    /**
     * The best URI describing this printer: from the UUID (if present) or
     * from the path (if UUID is missing). This is the printer identity used
     * by the discovery maps.
     */
    std::string getUri() const;

    /** Return true if this printer has a secure (encrypted) path. */
    bool isSecure() const;

    /** Host string for the user to see (hostname without port number). */
    std::string getHost() const;

    /** Port of the primary path, or -1 when the uri carries none. */
    int getPort() const;

    /**
     * A generated printer ID based on uuid or (if uuid is missing) its path.
     * Unlike Java (which memoizes a private mPrinterId), the id is
     * recomputed -- it is a pure function of getUri() plus the service
     * component name.
     *
     * Takes the bips service type: PrintService::generatePrinterId is
     * protected upstream (package-private access from bips in Java);
     * BuiltInPrintService re-exposes it with a using-declaration.
     */
    cdroid::print::PrinterId getId(BuiltInPrintService* printService) const;

    /** Upstream equals(): all fields (uuid, name, paths, location). */
    bool operator==(const DiscoveredPrinter& other) const;
    bool operator!=(const DiscoveredPrinter& other) const;

    /** Upstream hashCode(): 31-prime formula over the fields. */
    int32_t hashCode() const;

    std::string toString() const;

    /*
     * Uri helpers shared across the cluster (Java leaned on android.net.Uri
     * for these). parseUri splits "scheme://host[:port][/path]" -- a missing
     * port yields -1, a missing path yields "/"; returns false for uris
     * without a "//" authority.
     */
    static bool parseUri(const std::string& uri, std::string* scheme, std::string* host,
            int* port, std::string* path);
    /** Assemble "scheme://host:port/path" (path must carry its own '/'). */
    static std::string buildUri(const std::string& scheme, const std::string& host, int port,
            const std::string& path);
    /** Scheme part of a uri, or "" when none. */
    static std::string getScheme(const std::string& uri);
    /**
     * Resolved endpoint identity "host:port/path" of a network path uri,
     * dropping the scheme so the ipp:// and ipps:// spellings of one
     * printer collapse to a single key (a missing port yields -1; a uri
     * without a "//" authority falls back to the raw string). Shared by the
     * saved-printer lists to dedup entries by printer, not by uri text.
     */
    static std::string resolvedIdentity(const std::string& uri);

private:
    std::string mUuid;
    std::string mName;
    std::vector<std::string> mPaths;
    std::string mLocation;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVEREDPRINTER_H__ */
