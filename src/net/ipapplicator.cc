/* Shared IP application path (AOSP IpClient apply + teardown halves). */
#include <ipapplicator.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <chrono>
#include <fstream>
#include <ifaddrs.h>
#include <linux/if.h>
#include <map>
#include <mutex>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sstream>
#include <thread>
#include <unistd.h>
#include <vector>

#include <linkaddress.h>
#include <netlinkmonitor.h>

#define IPA_LOGE(...) do { fprintf(stderr, "IpApplicator E: " __VA_ARGS__); fprintf(stderr, "\n"); } while (0)

namespace cdroid {

/* resolv.conf is shared by every consumer on the machine, so only the
 * nameserver lines this library itself wrote for an interface are ever
 * removed — per-interface bookkeeping, applied on re-apply and on clear
 * (fixes the old append-only growth on renewals with changing DNS). */
namespace {

std::mutex gDnsMutex;
std::map<std::string, std::vector<std::string>> gAppliedDnsLines;

/* Rewrite resolv.conf with `remove` (whole lines) dropped and `append`
 * (absent) added; empty append just drops. Returns the stored line list. */
std::vector<std::string> rewriteResolvConf(const std::vector<std::string>& remove,
                                           const std::vector<std::string>& append) {
    std::vector<std::string> stored;
    /* No access() pre-flight: on a read-only rootfs (the SSD2351 image) it
     * failed silently and the DNS half NEVER applied — name resolution died
     * with "bad address" while the lease looked healthy. Write directly and
     * fail LOUDLY instead: when the platform binds a writable resolv.conf
     * over /etc (tmpfs bind mount) the same write succeeds. */
    std::ifstream in("/etc/resolv.conf");
    std::stringstream existing;
    if (in.is_open()) existing << in.rdbuf();
    std::string content = existing.str();
    std::string rebuilt;
    size_t pos = 0;
    while (pos <= content.size()) {
        const size_t nl = content.find('\n', pos);
        const std::string line = content.substr(pos, nl == std::string::npos
                ? std::string::npos : nl - pos);
        bool drop = false;
        for (const std::string& r : remove)
            if (line == r) { drop = true; break; }
        if (!drop) {
            rebuilt += line;
            rebuilt += '\n';
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    for (const std::string& line : append) {
        if (line.empty()) continue;
        if (rebuilt.find(line) == std::string::npos) {
            rebuilt += line;
            rebuilt += '\n';
        }
        stored.push_back(line);
    }
    /* Atomic replace: write a sibling temp file and rename over the target.
     * A truncating open would destroy the machine's DNS config FIRST — a
     * failed/short write (full disk, EROFS surfacing late) would leave 0
     * usable bytes, strictly worse than not writing at all. rename(2) on
     * the same directory is atomic; on failure the original stands. */
    const char* const kTarget = "/etc/resolv.conf";
    const char* const kTemp = "/etc/resolv.conf.cdnet-tmp";
    std::ofstream out(kTemp, std::ios::trunc);
    if (!out.is_open()) {
        IPA_LOGE("resolv.conf: cannot write %s (errno=%d %s) — on a "
                 "read-only rootfs mount a writable file at %s "
                 "(e.g. tmpfs bind) or this interface stays DNS-less",
                 kTemp, errno, strerror(errno), kTarget);
        return std::vector<std::string>();
    }
    out << rebuilt;
    out.flush();
    out.close();
    if (!out.good() || rename(kTemp, kTarget) != 0) {
        IPA_LOGE("resolv.conf: write/rename failed (errno=%d %s); original "
                 "left untouched", errno, strerror(errno));
        unlink(kTemp);
        return std::vector<std::string>();
    }
    return stored;
}

} // namespace

bool bringInterfaceUp(const std::string& iface, bool up) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, iface.c_str(), IFNAMSIZ - 1);
    bool ok = ioctl(fd, SIOCGIFFLAGS, &ifr) == 0;
    if (ok) {
        if (up) ifr.ifr_flags |= IFF_UP;
        else ifr.ifr_flags &= ~IFF_UP;
        ok = ioctl(fd, SIOCSIFFLAGS, &ifr) == 0;
    }
    close(fd);
    return ok;
}

bool applyIpConfiguration(const std::string& iface, const StaticIpConfiguration& config) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        IPA_LOGE("socket: %s", strerror(errno));
        return false;
    }
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, iface.c_str(), IFNAMSIZ - 1);

    bool ok = ioctl(fd, SIOCGIFFLAGS, &ifr) == 0;   /* existence check */
    bool applied = true;
    if (ok) {
        if (!bringInterfaceUp(iface, true))
            IPA_LOGE("SIOCSIFFLAGS(up) %s failed (need root?)", iface.c_str());

        struct sockaddr_in* sin = reinterpret_cast<struct sockaddr_in*>(&ifr.ifr_addr);
        const LinkAddress& address = config.getIpAddress();
        if (!address.getAddress().empty()) {
            sin->sin_family = AF_INET;
            sin->sin_addr.s_addr = inet_addr(address.getAddress().c_str());
            if (ioctl(fd, SIOCSIFADDR, &ifr) != 0) {
                IPA_LOGE("SIOCSIFADDR %s: %s", address.toString().c_str(), strerror(errno));
                applied = false;
            }
            sin->sin_addr.s_addr = inet_addr(
                    LinkAddress::prefixLengthToNetmaskV4(address.getPrefixLength()).c_str());
            if (ioctl(fd, SIOCSIFNETMASK, &ifr) != 0) {
                IPA_LOGE("SIOCSIFNETMASK: %s", strerror(errno));
                applied = false;
            }
        }
    }
    close(fd);
    if (!ok) return false;

    /* default route via rtnetlink (AOSP netd RouteController path) */
    if (!config.getGateway().empty()) {
        if (!NetlinkMonitor::addDefaultRoute(iface, config.getGateway())) {
            IPA_LOGE("RTM_NEWROUTE gw %s on %s failed", config.getGateway().c_str(),
                     iface.c_str());
            applied = false;
        }
    }

    /* DNS: swap this interface's previously written lines for the new set. */
    {
        std::vector<std::string> newLines;
        for (const std::string& dns : config.getDnsServers())
            newLines.push_back("nameserver " + dns);
        std::lock_guard<std::mutex> lock(gDnsMutex);
        std::vector<std::string> old;
        const auto it = gAppliedDnsLines.find(iface);
        if (it != gAppliedDnsLines.end()) old = it->second;
        if (!newLines.empty() || !old.empty())
            gAppliedDnsLines[iface] = rewriteResolvConf(old, newLines);
        if (gAppliedDnsLines[iface].empty()) gAppliedDnsLines.erase(iface);
    }
    return applied;
}

bool clearIpConfiguration(const std::string& iface) {
    /* Teardown counterpart of apply: drop every IPv4 address, the default
     * route, and the resolv.conf lines written for this interface. */
    bool ok = true;
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd >= 0) {
        struct ifaddrs* ifap = nullptr;
        if (getifaddrs(&ifap) == 0) {
            for (struct ifaddrs* ifa = ifap; ifa; ifa = ifa->ifa_next) {
                if (iface != ifa->ifa_name || !ifa->ifa_addr) continue;
                if (ifa->ifa_addr->sa_family != AF_INET) continue;
                struct ifreq ifr;
                memset(&ifr, 0, sizeof(ifr));
                strncpy(ifr.ifr_name, iface.c_str(), IFNAMSIZ - 1);
                memcpy(&ifr.ifr_addr, ifa->ifa_addr, sizeof(struct sockaddr_in));
                if (ioctl(fd, SIOCDIFADDR, &ifr) != 0) {
                    IPA_LOGE("SIOCDIFADDR %s: %s", iface.c_str(), strerror(errno));
                    ok = false;
                }
            }
            freeifaddrs(ifap);
        } else {
            ok = false;
        }
        close(fd);
    } else {
        ok = false;
    }
    if (!NetlinkMonitor::deleteDefaultRoute(iface)) {
        IPA_LOGE("RTM_DELROUTE default on %s failed", iface.c_str());
        ok = false;
    }
    {
        std::lock_guard<std::mutex> lock(gDnsMutex);
        std::vector<std::string> old;
        const auto it = gAppliedDnsLines.find(iface);
        if (it != gAppliedDnsLines.end()) old = it->second;
        if (!old.empty())
            rewriteResolvConf(old, std::vector<std::string>());   /* drop the lines */
        gAppliedDnsLines.erase(iface);
    }
    return ok;
}

bool interfaceHasIpv4Address(const std::string& iface, std::string* dotted) {
    struct ifaddrs* ifap = nullptr;
    if (getifaddrs(&ifap) != 0) return false;
    bool found = false;
    for (struct ifaddrs* ifa = ifap; ifa; ifa = ifa->ifa_next) {
        if (iface != ifa->ifa_name || !ifa->ifa_addr) continue;
        if (ifa->ifa_addr->sa_family != AF_INET) continue;
        char buf[INET_ADDRSTRLEN] = {0};
        const auto* sin = reinterpret_cast<const struct sockaddr_in*>(ifa->ifa_addr);
        if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) {
            found = true;
            if (dotted) *dotted = buf;
            break;
        }
    }
    freeifaddrs(ifap);
    return found;
}

StaticIpConfiguration toStaticIpConfiguration(const DhcpClient::Lease& lease) {
    StaticIpConfiguration staticIp;
    staticIp.setIpAddress(LinkAddress(lease.ipAddress,
            LinkAddress::netmaskToPrefixLengthV4(lease.netmask)))
            .setGateway(lease.gateway)
            .setDnsServers(lease.dnsServers);
    return staticIp;
}

void runLeaseRenewalLoop(DhcpClient* client, DhcpClient::Lease& lease,
                         const std::function<void(const DhcpClient::Lease&)>& applyLease,
                         const std::atomic<bool>& stop,
                         const std::function<void()>& onRenewalFailure) {
    /* renewal loop shared by both managers: T1 (or half the lease, the RFC
     * default), renew, fall back to a fresh DISCOVER on failure. */
    while (!stop.load()) {
        uint32_t waitSec = lease.t1Sec ? lease.t1Sec : lease.leaseDurationSec / 2;
        if (!waitSec) break;                     /* infinite lease */
        for (uint32_t waited = 0; waited < waitSec && !stop.load(); waited++)
            std::this_thread::sleep_for(std::chrono::seconds(1));
        if (stop.load()) break;
        DhcpClient::Lease renewed;
        /* stop propagates INTO the engine: a renewal in flight must yield
         * promptly so a disconnect-side join never waits out the window. */
        if (client->renewLease(lease, renewed, 5000, &stop)) {
            lease = renewed;
            applyLease(lease);
        } else if (stop.load()) {
            break;
        } else if (client->requestLease(lease, 20000, &stop)) {
            applyLease(lease);
        } else if (stop.load()) {
            break;
        } else if (onRenewalFailure) {
            onRenewalFailure();
        }
    }
}

} // namespace cdroid
