/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * C++ port of android.net.nsd.NsdServiceInfo (android-35). See
 * nsdserviceinfo.h for the string-model notes.
 *********************************************************************************/
#include <net/nsd/nsdserviceinfo.h>

#include <cstdarg>
#include <cstdio>

namespace cdroid {
namespace net {
namespace nsd {

namespace {

void logw(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "NsdServiceInfo: ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

} // namespace

NsdServiceInfo::NsdServiceInfo() : mPort(0) {}

NsdServiceInfo::NsdServiceInfo(const std::string& sn, const std::string& rt)
    : mServiceName(sn), mServiceType(rt), mPort(0) {}

std::string NsdServiceInfo::getServiceName() const { return mServiceName; }

void NsdServiceInfo::setServiceName(const std::string& s) { mServiceName = s; }

std::string NsdServiceInfo::getServiceType() const { return mServiceType; }

void NsdServiceInfo::setServiceType(const std::string& s) { mServiceType = s; }

std::string NsdServiceInfo::getHost() const {
    return mHostAddresses.empty() ? std::string() : mHostAddresses.front();
}

void NsdServiceInfo::setHost(const std::string& s) {
    mHostAddresses.clear();
    if (!s.empty()) mHostAddresses.push_back(s);
}

std::vector<std::string> NsdServiceInfo::getHostAddresses() const { return mHostAddresses; }

void NsdServiceInfo::setHostAddresses(const std::vector<std::string>& addresses) {
    mHostAddresses = addresses;
}

std::string NsdServiceInfo::getHostname() const { return mHostname; }

void NsdServiceInfo::setHostname(const std::string& hostname) { mHostname = hostname; }

int NsdServiceInfo::getPort() const { return mPort; }

void NsdServiceInfo::setPort(int p) { mPort = p; }

void NsdServiceInfo::setTxtRecords(const uint8_t* txtRecordsRawBytes, size_t length) {
    // NsdServiceInfo.java:267. Each record is [len][key[=value]] with the
    // length byte excluded from len; corrupt lengths clamp to what is left,
    // empty and duplicate keys are dropped with a log (RFC 6763 6.4).
    size_t pos = 0;
    while (pos < length) {
        // recordLen is an unsigned 8 bit value
        size_t recordLen = txtRecordsRawBytes[pos];
        pos += 1;

        if (recordLen == 0) {
            logw("While parsing txt records (pos = %zu): zero sized txt record", pos);
            continue;
        }
        if (pos + recordLen > length) {
            logw("Corrupt record length (pos = %zu): %zu", pos, recordLen);
            recordLen = length - pos;
        }

        // Decode key-value records
        size_t separator = (size_t)-1;
        for (size_t i = pos; i < pos + recordLen; ++i) {
            if (txtRecordsRawBytes[i] == '=') {
                separator = i;
                break;
            }
        }

        std::string key;
        std::string value;
        if (separator != (size_t)-1) {
            key.assign(reinterpret_cast<const char*>(txtRecordsRawBytes) + pos, separator - pos);
            value.assign(reinterpret_cast<const char*>(txtRecordsRawBytes) + separator + 1,
                         recordLen - (separator - pos) - 1);
        } else {
            // If '=' was not found we have a boolean record
            key.assign(reinterpret_cast<const char*>(txtRecordsRawBytes) + pos, recordLen);
        }

        if (key.empty()) {
            // Empty keys are not allowed (RFC6763 6.4)
            logw("While parsing txt records (pos = %zu): key is empty", pos);
        } else if (mTxtRecord.find(key) != mTxtRecord.end()) {
            // Duplicate records: the later ones are ignored (RFC6763 6.4)
            logw("While parsing txt records (pos = %zu): duplicate key \"%s\"", pos, key.c_str());
        } else {
            setAttribute(key, value);
        }

        pos += recordLen;
    }
}

void NsdServiceInfo::setAttribute(const std::string& key, const std::string& value) {
    // NsdServiceInfo.java:347. Java throws IllegalArgumentException; the
    // port rejects the attribute with a log instead (see header).
    if (key.empty()) {
        logw("Key cannot be empty");
        return;
    }

    // Key must be printable US-ASCII, excluding '='.
    for (size_t i = 0; i < key.size(); ++i) {
        char character = key[i];
        if (character < 0x20 || character > 0x7E) {
            logw("Key strings must be printable US-ASCII");
            return;
        }
        if (character == 0x3D) {
            logw("Key strings must not include '='");
            return;
        }
    }

    // Key length + value length must be < 255.
    if (key.size() + value.size() >= 255) {
        logw("Key length + value length must be < 255 bytes");
        return;
    }

    // Check against total TXT record size limits (RFC 6763 section 6.2).
    size_t txtRecordSize = getTxtRecordSize();
    size_t futureSize = txtRecordSize + key.size() + value.size() + 2;
    if (futureSize > 1300) {
        logw("Total length of attributes must be < 1300 bytes");
        return;
    }
    if (futureSize > 400) {
        logw("Total length of all attributes exceeds 400 bytes; truncation may occur");
    }

    mTxtRecord[key] = value;
}

void NsdServiceInfo::removeAttribute(const std::string& key) { mTxtRecord.erase(key); }

std::string NsdServiceInfo::getAttribute(const std::string& key) const {
    auto it = mTxtRecord.find(key);
    return it == mTxtRecord.end() ? std::string() : it->second;
}

const std::map<std::string, std::string>& NsdServiceInfo::getAttributes() const {
    return mTxtRecord;
}

size_t NsdServiceInfo::getTxtRecordSize() const {
    size_t txtRecordSize = 0;
    for (const auto& entry : mTxtRecord) {
        txtRecordSize += 2; /* one length byte, one '=' between key and value */
        txtRecordSize += entry.first.size();
        txtRecordSize += entry.second.size();
    }
    return txtRecordSize;
}

std::string NsdServiceInfo::toString() const {
    std::string sb;
    sb += "name: ";
    sb += mServiceName;
    sb += ", type: ";
    sb += mServiceType;
    sb += ", hostAddresses: ";
    for (size_t i = 0; i < mHostAddresses.size(); ++i) {
        if (i) sb += ", ";
        sb += mHostAddresses[i];
    }
    sb += ", hostname: ";
    sb += mHostname;
    sb += ", port: ";
    sb += std::to_string(mPort);
    sb += ", txtRecord: {";
    bool first = true;
    for (const auto& entry : mTxtRecord) {
        if (!first) sb += ", ";
        first = false;
        sb += entry.first;
        sb += "=";
        sb += entry.second;
    }
    sb += "}";
    return sb;
}

} // namespace nsd
} // namespace net
} // namespace cdroid
