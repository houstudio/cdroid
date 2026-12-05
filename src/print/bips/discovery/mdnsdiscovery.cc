/* Port of com.android.bips.discovery.MdnsDiscovery. */
#include <bips/discovery/mdnsdiscovery.h>

#include <cctype>
#include <stdexcept>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

namespace {

// Prepend this to a UUID to create a proper URN
const char PREFIX_URN_UUID[] = "urn:uuid:";

// Keys for expected txtRecord attributes
const char ATTRIBUTE_RP[] = "rp";
const char ATTRIBUTE_UUID[] = "UUID";
const char ATTRIBUTE_NOTE[] = "note";
const char ATTRIBUTE_PRINT_WFDS[] = "print_wfds";
const char VALUE_PRINT_WFDS_OPT_OUT[] = "F";

// Service names of interest
const char SERVICE_IPP[] = "_ipp._tcp";
const char SERVICE_IPPS[] = "_ipps._tcp";

std::string toLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

/** True when the textual host address is an IPv4 dotted quad (Java: Inet4Address). */
bool isIPv4Address(const std::string& host) {
    if (host.empty() || host.find(':') != std::string::npos) {
        return false;
    }
    unsigned int dots = 0;
    unsigned int digits = 0;
    long value = 0;
    for (char c : host) {
        if (c == '.') {
            if (digits == 0 || value > 255) {
                return false;
            }
            dots++;
            digits = 0;
            value = 0;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            digits++;
            value = value * 10 + (c - '0');
            if (digits > 3) {
                return false;
            }
        } else {
            return false;
        }
    }
    return dots == 3 && digits > 0 && value <= 255;
}

/** Return the value of an attribute or "" if not present (case-insensitive key). */
std::string getStringAttribute(const cdroid::net::nsd::NsdServiceInfo& info,
        const std::string& key) {
    const std::string wanted = toLower(key);
    for (const auto& entry : info.getAttributes()) {
        if (toLower(entry.first) == wanted) {
            return entry.second;
        }
    }
    return std::string();
}

} // namespace

MdnsDiscovery::MdnsDiscovery(BuiltInPrintService* printService, const std::string& scheme)
    : Discovery(printService)
    , mNsdResolveQueue(printService->getNsdResolveQueue())
{
    if (scheme == SCHEME_IPP) {
        mServiceName = SERVICE_IPP;
    } else if (scheme == SCHEME_IPPS) {
        mServiceName = SERVICE_IPPS;
    } else {
        throw std::invalid_argument("unrecognized scheme " + scheme);
    }
}

DiscoveredPrinter* MdnsDiscovery::toNetworkPrinter(
        const cdroid::net::nsd::NsdServiceInfo& info) {
    // Honor printers that deliberately opt-out
    if (getStringAttribute(info, ATTRIBUTE_PRINT_WFDS) == VALUE_PRINT_WFDS_OPT_OUT) {
        return nullptr;
    }

    // Collect resource path
    std::string resourcePath = getStringAttribute(info, ATTRIBUTE_RP);
    if (resourcePath.empty()) {
        return nullptr;
    }
    if (!resourcePath.empty() && resourcePath[0] == '/') {
        resourcePath = resourcePath.substr(1);
    }

    // Hopefully has a UUID
    std::string uuid = getStringAttribute(info, ATTRIBUTE_UUID);
    std::string uuidUri;
    if (!uuid.empty()) {
        uuidUri = std::string(PREFIX_URN_UUID) + uuid;
    }

    // Must be IPv4 (the host is a textual address in this port)
    const std::string& host = info.getHost();
    if (!isIPv4Address(host)) {
        return nullptr;
    }

    const std::string scheme = info.getServiceType().find(SERVICE_IPPS) != std::string::npos
            ? std::string(SCHEME_IPPS)
            : std::string(SCHEME_IPP);
    const std::string path = DiscoveredPrinter::buildUri(scheme, host, info.getPort(),
            resourcePath);
    const std::string location = getStringAttribute(info, ATTRIBUTE_NOTE);

    return new DiscoveredPrinter(uuidUri, info.getServiceName(), path, location);
}

void MdnsDiscovery::onStart() {
    cdroid::net::nsd::NsdManager& nsdManager = mNsdResolveQueue->getNsdManager();
    const std::shared_ptr<std::atomic<bool>> serviceAlive =
            getPrintService()->getAliveToken();
    mServiceListener = cdroid::net::nsd::NsdManager::DiscoveryListener{};
    mServiceListener.onStartDiscoveryFailed =
            [](const std::string& /*serviceType*/, int /*errorCode*/) {
                // Do nothing (upstream NsdServiceListener override)
            };
    mServiceListener.onStopDiscoveryFailed =
            [serviceAlive](const std::string& /*serviceType*/, int errorCode) {
                if (!serviceAlive->load()) {
                    return;
                }
                LOGW("MdnsDiscovery: onStopDiscoveryFailed: %d", errorCode);
            };
    mServiceListener.onDiscoveryStarted = [](const std::string& /*serviceType*/) {
    };
    mServiceListener.onDiscoveryStopped =
            [this, serviceAlive](const std::string& /*serviceType*/) {
                if (!serviceAlive->load()) {
                    return; // Service died; post() itself would be a UAF
                }
                // Notify loss of all known printers on the service thread.
                // The service-alive/generation guard runs INSIDE the posted
                // body (Discovery::post wraps the action with the token
                // check), so a body queued before teardown never touches
                // this dead discovery.
                post([this] { allPrintersLost(); });
            };
    mServiceListener.onServiceFound = [this, serviceAlive](
            const cdroid::net::nsd::NsdServiceInfo& info) {
        if (!serviceAlive->load()) {
            return; // Service died; post() itself would be a UAF
        }
        post([this, info] {
            mResolvers.emplace_back(new Resolver(this, info));
        });
    };
    mServiceListener.onServiceLost = [this, serviceAlive](
            const cdroid::net::nsd::NsdServiceInfo& info) {
        if (!serviceAlive->load()) {
            return; // Service died; post() itself would be a UAF
        }
        // Seek the missing printer by name and notify its loss
        post([this, info] {
            for (const DiscoveredPrinter& printer : getPrinters()) {
                if (printer.getName() == info.getServiceName()) {
                    printerLost(printer.getUri());
                    return;
                }
            }
        });
    };

    nsdManager.discoverServices(mServiceName, cdroid::net::nsd::NsdManager::PROTOCOL_DNS_SD,
            mServiceListener);
    mServiceListenerAdded = true;
}

void MdnsDiscovery::onStop() {
    cdroid::net::nsd::NsdManager& nsdManager = mNsdResolveQueue->getNsdManager();
    if (mServiceListenerAdded) {
        nsdManager.stopServiceDiscovery(mServiceListener);
        mServiceListenerAdded = false;
    }

    for (const std::unique_ptr<Resolver>& resolver : mResolvers) {
        resolver->cancel();
    }
    mResolvers.clear();
}

MdnsDiscovery::Resolver::Resolver(MdnsDiscovery* discovery,
        const cdroid::net::nsd::NsdServiceInfo& info) {
    // The queue marshals completions onto the bips dispatcher; the
    // discovery (service-owned) removes this resolver when the one-shot
    // completion surfaces, exactly like upstream mResolvers.remove(this).
    MdnsDiscovery* outer = discovery;
    Resolver* self = this;
    mResolveAttempt = outer->mNsdResolveQueue->resolve(info,
            NsdResolveQueue::Listener{
                [outer, self](const cdroid::net::nsd::NsdServiceInfo& /*info*/,
                        int /*errorCode*/) {
                    outer->handleResolverDone(self);
                },
                [outer, self](const cdroid::net::nsd::NsdServiceInfo& info) {
                    outer->handleResolverResolved(self, info);
                }});
}

void MdnsDiscovery::Resolver::cancel() {
    if (mResolveAttempt) {
        mResolveAttempt->cancel();
    }
}

void MdnsDiscovery::handleResolverDone(Resolver* resolver) {
    for (auto it = mResolvers.begin(); it != mResolvers.end(); ++it) {
        if (it->get() == resolver) {
            mResolvers.erase(it);
            return;
        }
    }
}

void MdnsDiscovery::handleResolverResolved(Resolver* resolver,
        const cdroid::net::nsd::NsdServiceInfo& info) {
    handleResolverDone(resolver);
    if (!isStarted()) {
        return;
    }

    std::unique_ptr<DiscoveredPrinter> printer(toNetworkPrinter(info));
    if (!printer) {
        return;
    }
    printerFound(*printer);
}

} // namespace bips
} // namespace cdroid
