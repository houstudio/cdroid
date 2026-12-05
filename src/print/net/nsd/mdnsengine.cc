/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * The mDNS/DNS-SD engine behind the android.net.nsd.NsdManager port.
 * See mdnsengine.h for the architecture notes; this file is the POSIX
 * wiring around the vendored single-header library src/3rdparty/mdns/mdns.h.
 *********************************************************************************/
#include <net/nsd/mdnsengine.h>

#include <arpa/inet.h>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <system_error>
#include <algorithm>

namespace cdroid {
namespace net {
namespace nsd {

namespace {

/* Resolve timeout: several retransmits fit in; slow Wi-Fi still answers. */
constexpr long long kResolveTimeoutMs = 5000;
constexpr long long kResolveRetryMs = 1000;
/* Below this a PTR ttl is treated as noise, not as an expiry deadline. */
constexpr long long kMinInstanceTtlMs = 1000;
/* Query pacing: two quick repeats, then a slow keep-alive (RFC 6762 5.2). */
constexpr long long kBrowseIdleQueryMs = 60000;

void logw(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "MdnsEngine: ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

long long monotonicMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

std::string lowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](char c) {
        return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    });
    return out;
}

/* Drop one trailing dot, the form mdns_string_extract produces. */
std::string stripTrailingDot(const std::string& s) {
    if (!s.empty() && s[s.size() - 1] == '.') return s.substr(0, s.size() - 1);
    return s;
}

bool endsWithLocal(const std::string& s) {
    static const char kLocal[] = ".local";
    size_t n = sizeof(kLocal) - 1;
    if (s.size() < n) return false;
    return lowerAscii(s.substr(s.size() - n)) == kLocal;
}

/* "_ipp._tcp" / "_ipp._tcp.local." -> "_ipp._tcp.local." (wire form). */
std::string serviceTypeToQueryName(const std::string& serviceType) {
    std::string base = stripTrailingDot(serviceType);
    if (endsWithLocal(base)) return base + ".";
    return base + ".local.";
}

/* "HP LaserJet._ipp._tcp.local." -> "HP LaserJet" (the DNS-SD instance
 * label Android reports as the service name). */
std::string firstLabel(const std::string& wireName) {
    size_t dot = wireName.find('.');
    return dot == std::string::npos ? wireName : wireName.substr(0, dot);
}

/* "printer.local." -> "printer" (NsdServiceInfo omits the .local domain). */
std::string hostWireToHostname(const std::string& wire) {
    std::string base = stripTrailingDot(wire);
    if (endsWithLocal(base)) {
        base = base.substr(0, base.size() - sizeof(".local") + 1);
        base = stripTrailingDot(base);
    }
    return base;
}

/* DNS names compare case-insensitively (RFC 6762 16). */
bool ciEqualWire(const std::string& lhs, const std::string& rhs) {
    return lowerAscii(stripTrailingDot(lhs)) == lowerAscii(stripTrailingDot(rhs));
}

std::string defaultRouteInterface() {
    /* Multi-homed/lab seam: an explicit interface override for hosts whose
     * default route is not the mDNS segment (e.g. driving the local
     * ippeveprinter verification over loopback). */
    const char* forced = getenv("CDROID_MDNS_IFACE");
    if (forced && *forced) return forced;
    /* No subprocess: /proc/net/route is the kernel's IPv4 FIB dump
     * ("Iface Destination Gateway Flags RefCnt Use Metric Mask ...", hex). */
    FILE* f = fopen("/proc/net/route", "r");
    if (!f) return std::string();
    char line[512];
    if (!fgets(line, sizeof(line), f)) { /* header */
        fclose(f);
        return std::string();
    }
    std::string best;
    unsigned bestMetric = 0xffffffffu;
    while (fgets(line, sizeof(line), f)) {
        char iface[IFNAMSIZ + 1];
        unsigned dest = 1, flags = 0, metric = 0;
        if (sscanf(line, "%16s %x %*x %x %*u %*u %u", iface, &dest, &flags, &metric) != 4)
            continue;
        if (dest != 0 || !(flags & 0x1 /* RTF_UP */)) continue;
        if (metric < bestMetric) {
            bestMetric = metric;
            best = iface;
        }
    }
    fclose(f);
    return best;
}

bool defaultRouteInterfaceAddress(struct sockaddr_in* out) {
    std::string routeIface = defaultRouteInterface();
    struct ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return false;
    bool found = false;
    bool haveFallback = false;
    struct sockaddr_in fallback;
    memset(&fallback, 0, sizeof(fallback));
    for (struct ifaddrs* ifa = ifs; ifa && !found; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        const bool forcedLoopback = (ifa->ifa_flags & IFF_LOOPBACK)
                && !routeIface.empty() && ifa->ifa_name == routeIface;
        if (!(ifa->ifa_flags & IFF_UP)) continue;
        if ((ifa->ifa_flags & IFF_LOOPBACK) && !forcedLoopback) continue;
        struct sockaddr_in* addr = (struct sockaddr_in*)ifa->ifa_addr;
        if (!routeIface.empty() && ifa->ifa_name == routeIface) {
            memcpy(out, addr, sizeof(*out));
            found = true;
        } else if (!haveFallback) {
            memcpy(&fallback, addr, sizeof(fallback));
            haveFallback = true;
        }
    }
    freeifaddrs(ifs);
    if (!found && haveFallback) { /* named iface lost its IPv4: any other */
        memcpy(out, &fallback, sizeof(*out));
        found = true;
    }
    return found;
}

} // namespace

MdnsEngine& MdnsEngine::getInstance() {
    static MdnsEngine sInstance;
    return sInstance;
}

MdnsEngine::MdnsEngine() : mSock(-1), mRunning(false), mNextBrowseId(1) {
    mPipe[0] = mPipe[1] = -1;
}

MdnsEngine::~MdnsEngine() { shutdown(); }

void MdnsEngine::setEventDispatcher(const EventDispatcher& dispatcher) {
    std::lock_guard<std::mutex> lock(mMutex);
    mDispatcher = dispatcher;
}

void MdnsEngine::post(const std::function<void()>& f) {
    EventDispatcher dispatcher;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        dispatcher = mDispatcher;
    }
    if (dispatcher)
        dispatcher(f);
    else
        f();
}

bool MdnsEngine::ensureStarted() {
    std::lock_guard<std::mutex> lock(mMutex);
    if (mSock >= 0) return true;
    if (::pipe(mPipe) != 0) {
        logw("pipe: %s", strerror(errno));
        return false;
    }
    struct sockaddr_in saddr;
    memset(&saddr, 0, sizeof(saddr));
    if (!defaultRouteInterfaceAddress(&saddr)) {
        logw("no usable IPv4 interface for mDNS");
        goto fail;
    }
    saddr.sin_family = AF_INET;
    saddr.sin_port = htons(MDNS_PORT);
    {
        int sock = mdns_socket_open_ipv4(&saddr);
        if (sock < 0) {
            logw("mdns_socket_open_ipv4: %s", strerror(errno));
            goto fail;
        }
        mSock = sock;
    }
    mRunning.store(true);
    try {
        mThread = std::thread(&MdnsEngine::run, this);
    } catch (const std::system_error& e) {
        logw("rx thread: %s", e.what());
        mRunning.store(false);
        mdns_socket_close(mSock);
        mSock = -1;
        goto fail;
    }
    return true;
fail:
    if (mPipe[0] >= 0) ::close(mPipe[0]);
    if (mPipe[1] >= 0) ::close(mPipe[1]);
    mPipe[0] = mPipe[1] = -1;
    return false;
}

void MdnsEngine::run() {
    /* mdns.h wants 32-bit aligned buffers; mDNS packets cap around 9 KB. */
    alignas(32) char buffer[9000];
    while (mRunning.load(std::memory_order_acquire)) {
        struct pollfd fds[2];
        fds[0].fd = mPipe[0];
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = mSock;
        fds[1].events = POLLIN;
        fds[1].revents = 0;
        int ret = ::poll(fds, 2, 500);
        if (ret < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (fds[0].revents & POLLIN) break; /* shutdown kicked the pipe */
        if (fds[1].revents & (POLLIN | POLLERR)) {
            /* query id 0: accept every response. Multicast replies carry
             * the querier's id and ours is 0 (RFC 6762 6.7); unsolicited
             * announcements parse the same way. */
            mdns_query_recv(mSock, buffer, sizeof(buffer), &MdnsEngine::recordCallback, this, 0);
        }
        sweep(monotonicMs());
    }
}

int MdnsEngine::recordCallback(int sock, const struct sockaddr* from, size_t addrlen,
                               mdns_entry_type_t entry, uint16_t queryId, uint16_t rtype,
                               uint16_t rclass, uint32_t ttl, const void* data, size_t size,
                               size_t nameOffset, size_t nameLength, size_t recordOffset,
                               size_t recordLength, void* userData) {
    (void)sock;
    (void)from;
    (void)addrlen;
    (void)entry;
    (void)queryId;
    (void)rclass;
    (void)nameLength;
    MdnsEngine* self = static_cast<MdnsEngine*>(userData);
    self->handleRecord(rtype, ttl, data, size, nameOffset, recordOffset, recordLength);
    return 0; /* keep parsing: one response carries many records */
}

void MdnsEngine::handleRecord(uint16_t rtype, uint32_t ttl, const void* data, size_t size,
                              size_t nameOffset, size_t recordOffset, size_t recordLength) {
    char namebuffer[256];
    size_t nameOfs = nameOffset;
    mdns_string_t name = mdns_string_extract(data, size, &nameOfs, namebuffer, sizeof(namebuffer));
    if (!name.str || name.length == 0) return;
    std::string recordName(name.str, name.length);

    switch (rtype) {
    case MDNS_RECORDTYPE_PTR: {
        char rdbuf[256];
        mdns_string_t rdata =
            mdns_record_parse_ptr(data, size, recordOffset, recordLength, rdbuf, sizeof(rdbuf));
        if (!rdata.str || rdata.length == 0) return;
        handlePtrRecord(recordName, std::string(rdata.str, rdata.length), ttl);
        break;
    }
    case MDNS_RECORDTYPE_SRV: {
        char srvbuffer[256];
        mdns_record_srv_t srv = mdns_record_parse_srv(data, size, recordOffset, recordLength,
                                                      srvbuffer, sizeof(srvbuffer));
        std::string target(srv.name.str ? srv.name.str : "", srv.name.length);
        if (target.empty()) return;
        handleSrvRecord(recordName, srv.port, target);
        break;
    }
    case MDNS_RECORDTYPE_TXT:
        handleTxtRecord(recordName, static_cast<const uint8_t*>(data) + recordOffset, recordLength);
        break;
    case MDNS_RECORDTYPE_A: {
        struct sockaddr_in addr;
        mdns_record_parse_a(data, size, recordOffset, recordLength, &addr);
        if (addr.sin_addr.s_addr == 0) return; /* failed/zero parse */
        char ip[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip)))
            handleHostRecord(recordName, ip, true /* v4 completes a resolve */);
        break;
    }
    case MDNS_RECORDTYPE_AAAA: {
        struct sockaddr_in6 addr6;
        mdns_record_parse_aaaa(data, size, recordOffset, recordLength, &addr6);
        if (memcmp(&addr6.sin6_addr, &in6addr_any, sizeof(in6_addr)) == 0) return;
        char ip[INET6_ADDRSTRLEN];
        if (inet_ntop(AF_INET6, &addr6.sin6_addr, ip, sizeof(ip)))
            handleHostRecord(recordName, ip, false);
        break;
    }
    default:
        break;
    }
}

void MdnsEngine::handlePtrRecord(const std::string& recordName, const std::string& instanceFull,
                                 uint32_t ttl) {
    long long now = monotonicMs();
    struct FoundLostEvent {
        ServiceCallbacks callbacks;
        NsdServiceInfo info;
        bool lost;
    };
    std::vector<FoundLostEvent> events;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        const std::string typeKey = lowerAscii(stripTrailingDot(recordName));
        const std::string instKey = lowerAscii(stripTrailingDot(instanceFull));
        for (auto& kv : mSessions) {
            BrowseSession& session = kv.second;
            if (lowerAscii(stripTrailingDot(session.queryName)) != typeKey) continue;
            if (ttl == 0) {
                /* goodbye packet (RFC 6762 10.1) */
                auto it = session.instances.find(instKey);
                if (it != session.instances.end()) {
                    FoundLostEvent e;
                    e.callbacks = session.callbacks;
                    e.info = NsdServiceInfo(it->second.label, session.serviceType);
                    e.lost = true;
                    events.push_back(e);
                    session.instances.erase(it);
                }
            } else {
                auto it = session.instances.find(instKey);
                if (it == session.instances.end()) {
                    InstanceEntry entry;
                    entry.label = firstLabel(instanceFull);
                    entry.fullName = instanceFull;
                    entry.expiryMs =
                        now + std::max<long long>((long long)ttl * 1000, kMinInstanceTtlMs);
                    session.instances[instKey] = entry;
                    FoundLostEvent e;
                    e.callbacks = session.callbacks;
                    e.info = NsdServiceInfo(entry.label, session.serviceType);
                    e.lost = false;
                    events.push_back(e);
                } else {
                    it->second.expiryMs =
                        now + std::max<long long>((long long)ttl * 1000, kMinInstanceTtlMs);
                }
            }
        }
    }
    for (const FoundLostEvent& e : events) {
        if (e.lost) {
            if (e.callbacks.onServiceLost) {
                auto cb = e.callbacks.onServiceLost;
                NsdServiceInfo info = e.info;
                post([cb, info]() { cb(info); });
            }
        } else {
            if (e.callbacks.onServiceFound) {
                auto cb = e.callbacks.onServiceFound;
                NsdServiceInfo info = e.info;
                post([cb, info]() { cb(info); });
            }
        }
    }
}

void MdnsEngine::handleSrvRecord(const std::string& recordName, int port,
                                 const std::string& target) {
    std::lock_guard<std::mutex> lock(mMutex);
    if (!mActiveResolve) return;
    if (!ciEqualWire(recordName, mActiveResolve->fullName)) return;
    mActiveResolve->info.setPort(port);
    mActiveResolve->info.setHostname(hostWireToHostname(target));
    mActiveResolve->hostnameWire = target;
    mActiveResolve->gotSrv = true;
    /* Chase the host address now. In the common case the A/AAAA records
     * ride along as additional data in this very response; the explicit
     * query covers the rest and doubles as a retransmit. */
    sendHostQueryLocked(target);
}

void MdnsEngine::handleTxtRecord(const std::string& recordName, const uint8_t* rdata,
                                 size_t size) {
    std::lock_guard<std::mutex> lock(mMutex);
    if (!mActiveResolve) return;
    if (!ciEqualWire(recordName, mActiveResolve->fullName)) return;
    /* NsdServiceInfo does the RFC 6763 key[=value] parsing, exactly like
     * the daemon reply path upstream. */
    mActiveResolve->info.setTxtRecords(rdata, size);
}

void MdnsEngine::handleHostRecord(const std::string& recordName, const std::string& ip,
                                  bool complete) {
    bool finish = false;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (!mActiveResolve || !mActiveResolve->gotSrv) return;
        if (!ciEqualWire(recordName, mActiveResolve->hostnameWire)) return;
        std::vector<std::string> addresses = mActiveResolve->info.getHostAddresses();
        if (std::find(addresses.begin(), addresses.end(), ip) == addresses.end())
            addresses.push_back(ip);
        mActiveResolve->info.setHostAddresses(addresses);
        finish = complete;
    }
    if (finish) finishActiveResolve(true);
}

int MdnsEngine::browse(const std::string& serviceType, const ServiceCallbacks& callbacks) {
    if (!ensureStarted()) return -1;
    long long now = monotonicMs();
    std::lock_guard<std::mutex> lock(mMutex);
    BrowseSession session;
    session.id = mNextBrowseId++;
    session.serviceType = serviceType;
    session.queryName = serviceTypeToQueryName(serviceType);
    session.callbacks = callbacks;
    session.nextQueryMs = now;
    session.queryCount = 0;
    mSessions[session.id] = session;
    sendBrowseQueryLocked(mSessions[session.id], now);
    return session.id;
}

bool MdnsEngine::stopBrowse(int browseId) {
    std::lock_guard<std::mutex> lock(mMutex);
    return mSessions.erase(browseId) > 0;
}

void MdnsEngine::resolve(const NsdServiceInfo& service, const ResolveCallback& callback) {
    if (!callback) return;
    if (!ensureStarted()) {
        ResolveCallback cb = callback;
        NsdServiceInfo info = service;
        post([cb, info]() { cb(false, info); });
        return;
    }
    std::lock_guard<std::mutex> lock(mMutex);
    ResolveRequest request;
    request.fullName =
        stripTrailingDot(service.getServiceName()) + "." +
        serviceTypeToQueryName(service.getServiceType());
    request.info = service; /* keep the client-visible name/type */
    request.callback = callback;
    request.deadlineMs = 0;
    request.lastQueryMs = 0;
    request.gotSrv = false;
    mResolveQueue.push_back(request);
    pumpResolvesLocked(monotonicMs());
}

void MdnsEngine::shutdown() {
    std::thread rxThread;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mSock < 0) return;
        mRunning.store(false);
        rxThread = std::move(mThread);
        /* Drop pending state without firing callbacks. */
        mSessions.clear();
        mResolveQueue.clear();
        mActiveResolve.reset();
    }
    char kick = 1;
    ssize_t unused = ::write(mPipe[1], &kick, 1);
    (void)unused;
    if (rxThread.joinable()) rxThread.join();
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mSock >= 0) {
            mdns_socket_close(mSock);
            mSock = -1;
        }
        if (mPipe[0] >= 0) ::close(mPipe[0]);
        if (mPipe[1] >= 0) ::close(mPipe[1]);
        mPipe[0] = mPipe[1] = -1;
    }
}

void MdnsEngine::sweep(long long now) {
    struct LostEvent {
        ServiceCallbacks callbacks;
        NsdServiceInfo info;
    };
    std::vector<LostEvent> lostEvents;
    bool resolveTimedOut = false;
    bool timedOutGotSrv = false;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (auto& kv : mSessions) {
            BrowseSession& session = kv.second;
            for (auto it = session.instances.begin(); it != session.instances.end();) {
                if (now >= it->second.expiryMs) {
                    LostEvent e;
                    e.callbacks = session.callbacks;
                    e.info = NsdServiceInfo(it->second.label, session.serviceType);
                    lostEvents.push_back(e);
                    it = session.instances.erase(it);
                } else {
                    ++it;
                }
            }
            if (now >= session.nextQueryMs) sendBrowseQueryLocked(session, now);
        }
        if (mActiveResolve) {
            if (now >= mActiveResolve->deadlineMs) {
                resolveTimedOut = true;
                timedOutGotSrv = mActiveResolve->gotSrv;
            } else if (now >= mActiveResolve->lastQueryMs + kResolveRetryMs) {
                sendResolveQueryLocked(*mActiveResolve, now);
            }
        }
    }
    for (const LostEvent& e : lostEvents) {
        if (e.callbacks.onServiceLost) {
            auto cb = e.callbacks.onServiceLost;
            NsdServiceInfo info = e.info;
            post([cb, info]() { cb(info); });
        }
    }
    /* No SRV by the deadline is a failed resolve; SRV without an address
     * resolves with an empty host (the caller may retry). */
    if (resolveTimedOut) finishActiveResolve(timedOutGotSrv);
}

void MdnsEngine::sendBrowseQueryLocked(BrowseSession& session, long long now) {
    alignas(32) char querybuf[1024];
    const std::string& name = session.queryName;
    if (mdns_query_send(mSock, MDNS_RECORDTYPE_PTR, name.c_str(), name.size(), querybuf,
                        sizeof(querybuf), 0) < 0)
        logw("browse query send failed: %s", strerror(errno));
    session.queryCount += 1;
    long long gap = session.queryCount < 3 ? (1000LL << (session.queryCount - 1))
                                           : kBrowseIdleQueryMs;
    session.nextQueryMs = now + gap;
}

void MdnsEngine::sendResolveQueryLocked(ResolveRequest& request, long long now) {
    alignas(32) char querybuf[2048];
    mdns_query_t queries[4];
    size_t count = 0;
    queries[count].type = MDNS_RECORDTYPE_SRV;
    queries[count].name = request.fullName.c_str();
    queries[count].length = request.fullName.size();
    ++count;
    queries[count].type = MDNS_RECORDTYPE_TXT;
    queries[count].name = request.fullName.c_str();
    queries[count].length = request.fullName.size();
    ++count;
    if (request.gotSrv && !request.hostnameWire.empty()) {
        queries[count].type = MDNS_RECORDTYPE_A;
        queries[count].name = request.hostnameWire.c_str();
        queries[count].length = request.hostnameWire.size();
        ++count;
        queries[count].type = MDNS_RECORDTYPE_AAAA;
        queries[count].name = request.hostnameWire.c_str();
        queries[count].length = request.hostnameWire.size();
        ++count;
    }
    if (mdns_multiquery_send(mSock, queries, count, querybuf, sizeof(querybuf), 0) < 0)
        logw("resolve query send failed: %s", strerror(errno));
    request.lastQueryMs = now;
}

void MdnsEngine::sendHostQueryLocked(const std::string& hostnameWire) {
    alignas(32) char querybuf[2048];
    mdns_query_t queries[2];
    queries[0].type = MDNS_RECORDTYPE_A;
    queries[0].name = hostnameWire.c_str();
    queries[0].length = hostnameWire.size();
    queries[1].type = MDNS_RECORDTYPE_AAAA;
    queries[1].name = hostnameWire.c_str();
    queries[1].length = hostnameWire.size();
    if (mdns_multiquery_send(mSock, queries, 2, querybuf, sizeof(querybuf), 0) < 0)
        logw("host query send failed: %s", strerror(errno));
}

void MdnsEngine::pumpResolvesLocked(long long now) {
    if (mActiveResolve || mResolveQueue.empty()) return;
    /* Only one resolve in flight: Android parity (bips' NsdResolveQueue
     * depends on the daemon serializing, and so does our engine). */
    mActiveResolve.reset(new ResolveRequest(mResolveQueue.front()));
    mResolveQueue.pop_front();
    mActiveResolve->deadlineMs = now + kResolveTimeoutMs;
    sendResolveQueryLocked(*mActiveResolve, now);
}

void MdnsEngine::finishActiveResolve(bool ok) {
    ResolveRequest request;
    bool had = false;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mActiveResolve) {
            request = *mActiveResolve;
            mActiveResolve.reset();
            had = true;
            pumpResolvesLocked(monotonicMs());
        }
    }
    if (had && request.callback) {
        ResolveCallback cb = request.callback;
        NsdServiceInfo info = request.info;
        post([cb, ok, info]() { cb(ok, info); });
    }
}

} // namespace nsd
} // namespace net
} // namespace cdroid
