/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * C++ port of android.net.nsd.NsdServiceInfo.
 * Reference: frameworks/base/core/java/android/net/nsd/NsdServiceInfo.java
 * (android-35).
 *
 * String model: the Java byte[] TXT values and the InetAddress host list
 * become std::string (UTF-8 / textual dotted addresses). An absent
 * attribute reads as an empty string, so a "key=" record with an empty
 * value and a boolean "key" record collapse to the same empty value;
 * nothing in the print stack needs to tell them apart. Not ported:
 * subtypes, Network, interface index, expiration timestamp and the KEY RR
 * publicKey (Thread-only) -- discovery and resolution never read them, and
 * Parcelable has no counterpart here.
 *********************************************************************************/
#ifndef __CDROID_NET_NSD_NSDSERVICEINFO_H__
#define __CDROID_NET_NSD_NSDSERVICEINFO_H__

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace cdroid {
namespace net {
namespace nsd {

class NsdServiceInfo {
public:
    NsdServiceInfo();
    /** @hide upstream: NsdService builds an info with name and type set. */
    NsdServiceInfo(const std::string& sn, const std::string& rt);

    /** Get the service name */
    std::string getServiceName() const;
    /** Set the service name */
    void setServiceName(const std::string& s);
    /** Get the service type */
    std::string getServiceType() const;
    /** Set the service type */
    void setServiceType(const std::string& s);

    /**
     * Get the host address, as a textual IP. Valid for a resolved service;
     * empty when unresolved (the Java null InetAddress).
     * @deprecated Use getHostAddresses() to get every address of the host.
     */
    std::string getHost() const;
    /**
     * Set the host address (textual IP).
     * @deprecated Use setHostAddresses() to set multiple addresses.
     */
    void setHost(const std::string& s);

    /** All host addresses of the resolved service; they share the port. */
    std::vector<std::string> getHostAddresses() const;
    void setHostAddresses(const std::vector<std::string>& addresses);

    /**
     * Hostname of the resolved service with the ".local." domain omitted
     * (returns "MyHost" for "MyHost.local."). @hide upstream.
     */
    std::string getHostname() const;
    void setHostname(const std::string& hostname);

    /** Port number, valid for a resolved service. */
    int getPort() const;
    void setPort(int p);

    /**
     * Unpack TXT information from raw record bytes (RFC 6763 6.3 length-
     * prefixed key[=value] entries, exactly the wire format). @hide
     * upstream; called by the mDNS engine on resolved services.
     */
    void setTxtRecords(const uint8_t* txtRecordsRawBytes, size_t length);

    /**
     * Add a service attribute as a key/value pair. The key must be
     * printable US-ASCII excluding '='; total key + value length must be
     * < 255 bytes. Java throws IllegalArgumentException on violations;
     * the C++ port logs and drops the attribute (no exceptions across
     * the module seam). A repeated key overwrites the first value.
     */
    void setAttribute(const std::string& key, const std::string& value);

    /** Remove an attribute by key */
    void removeAttribute(const std::string& key);

    /**
     * Retrieve an attribute; an empty string means the key is absent.
     * Only valid for a resolved service.
     */
    std::string getAttribute(const std::string& key) const;

    /** The attribute map (unmodifiable view upstream; const ref here). */
    const std::map<std::string, std::string>& getAttributes() const;

    std::string toString() const;

private:
    /** Serialized size of the TXT map (2 bytes overhead per entry). */
    size_t getTxtRecordSize() const;

    std::string mServiceName;
    std::string mServiceType;
    std::map<std::string, std::string> mTxtRecord;
    std::vector<std::string> mHostAddresses;
    std::string mHostname;
    int mPort;
};

} // namespace nsd
} // namespace net
} // namespace cdroid

#endif /* __CDROID_NET_NSD_NSDSERVICEINFO_H__ */
