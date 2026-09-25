/* Port of com.android.bips.discovery.DiscoveredPrinter. */
#include <bips/discoveredprinter.h>

#include <cstdint>
#include <functional>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

DiscoveredPrinter::DiscoveredPrinter(const std::string& uuid, const std::string& name,
        const std::vector<std::string>& paths, const std::string& location)
    : mUuid(uuid)
    , mName(name)
    , mPaths(paths)
    , mLocation(location)
{
    if (mPaths.empty()) {
        LOGW("DiscoveredPrinter: constructed without a path");
        mPaths.push_back(std::string());
    }
}

DiscoveredPrinter::DiscoveredPrinter(const std::string& uuid, const std::string& name,
        const std::string& path, const std::string& location)
    : DiscoveredPrinter(uuid, name, std::vector<std::string>{path}, location)
{
}

DiscoveredPrinter DiscoveredPrinter::fromManualEntry(const std::string& uri) {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!parseUri(uri, &scheme, &host, &port, &path)) {
        LOGW("DiscoveredPrinter: malformed manual uri %s", uri.c_str());
    }
    return DiscoveredPrinter(std::string(), host, uri, std::string());
}

const std::string& DiscoveredPrinter::getUuid() const {
    return mUuid;
}

const std::string& DiscoveredPrinter::getName() const {
    return mName;
}

const std::string& DiscoveredPrinter::getLocation() const {
    return mLocation;
}

const std::string& DiscoveredPrinter::getPath() const {
    return mPaths[0];
}

const std::vector<std::string>& DiscoveredPrinter::getPaths() const {
    return mPaths;
}

std::string DiscoveredPrinter::getUri() const {
    return !mUuid.empty() ? mUuid : getPath();
}

bool DiscoveredPrinter::isSecure() const {
    for (const auto& path : mPaths) {
        if (getScheme(path) == "ipps") {
            return true;
        }
    }
    return false;
}

std::string DiscoveredPrinter::getHost() const {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!parseUri(getPath(), &scheme, &host, &port, &path)) {
        return getPath();
    }
    return host;
}

int DiscoveredPrinter::getPort() const {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!parseUri(getPath(), &scheme, &host, &port, &path)) {
        return -1;
    }
    return port;
}

cdroid::print::PrinterId DiscoveredPrinter::getId(BuiltInPrintService* printService) const {
    // Java memoizes mPrinterId; the computation is pure, so recompute.
    return printService->generatePrinterId(getUri());
}

bool DiscoveredPrinter::operator==(const DiscoveredPrinter& other) const {
    return mUuid == other.mUuid && mName == other.mName && mPaths == other.mPaths
            && mLocation == other.mLocation;
}

bool DiscoveredPrinter::operator!=(const DiscoveredPrinter& other) const {
    return !(*this == other);
}

int32_t DiscoveredPrinter::hashCode() const {
    const std::hash<std::string> hash;
    int32_t result = 17;
    result = 31 * result + static_cast<int32_t>(hash(mName));
    result = 31 * result + static_cast<int32_t>(hash(mUuid));
    for (const auto& path : mPaths) {
        result = 31 * result + static_cast<int32_t>(hash(path));
    }
    result = 31 * result + static_cast<int32_t>(hash(mLocation));
    return result;
}

std::string DiscoveredPrinter::toString() const {
    std::string s = "DiscoveredPrinter{name=";
    s += mName;
    s += ", path=";
    s += getPath();
    s += ", uuid=";
    s += mUuid;
    s += ", location=";
    s += mLocation;
    s += "}";
    return s;
}

bool DiscoveredPrinter::parseUri(const std::string& uri, std::string* scheme, std::string* host,
        int* port, std::string* path) {
    const size_t schemeEnd = uri.find("://");
    if (schemeEnd == std::string::npos) {
        return false;
    }
    if (scheme) {
        *scheme = uri.substr(0, schemeEnd);
    }

    const size_t authorityStart = schemeEnd + 3;
    size_t authorityEnd = uri.find('/', authorityStart);
    if (authorityEnd == std::string::npos) {
        authorityEnd = uri.size();
    }
    const std::string authority = uri.substr(authorityStart, authorityEnd - authorityStart);

    // authority = host[:port]; an IPv6 literal would need bracket parsing but
    // the print port deals in IPv4 hosts only (see MdnsDiscovery).
    const size_t colon = authority.rfind(':');
    std::string hostPart = authority;
    int portPart = -1;
    if (colon != std::string::npos) {
        hostPart = authority.substr(0, colon);
        try {
            portPart = std::stoi(authority.substr(colon + 1));
        } catch (const std::exception&) {
            portPart = -1;
        }
    }
    if (host) {
        *host = hostPart;
    }
    if (port) {
        *port = portPart;
    }
    if (path) {
        *path = authorityEnd < uri.size() ? uri.substr(authorityEnd) : std::string("/");
    }
    return true;
}

std::string DiscoveredPrinter::buildUri(const std::string& scheme, const std::string& host,
        int port, const std::string& path) {
    std::string uri = scheme;
    uri += "://";
    uri += host;
    if (port > 0) {
        uri += ":";
        uri += std::to_string(port);
    }
    if (path.empty() || path[0] != '/') {
        uri += "/";
    }
    uri += path;
    return uri;
}

std::string DiscoveredPrinter::getScheme(const std::string& uri) {
    const size_t schemeEnd = uri.find("://");
    return schemeEnd == std::string::npos ? std::string() : uri.substr(0, schemeEnd);
}

std::string DiscoveredPrinter::resolvedIdentity(const std::string& uri) {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!parseUri(uri, &scheme, &host, &port, &path)) {
        return uri;
    }
    std::string identity = host;
    identity += ":";
    identity += std::to_string(port);
    identity += path;
    return identity;
}

} // namespace bips
} // namespace cdroid
