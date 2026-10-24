/*
 * C++ re-face of the bips jni/ipphelper layer over vendored libcups 2.2.9.
 * Behavior authority (ported function by function):
 *   - ipphelper.c: ipp_cups_connect, ipp_server_cert_cb, set_ipp_version,
 *     determine_ipp_version, test_and_set_ipp_version, parse_IPPVersions,
 *     parse_getMediaSupported, parse_printerUris, parse_printerAttributes,
 *     ippSendRequest, ipp_doCupsRequest, getResourceFromURI
 *   - ippstatus_capabilities.c: _get_capabilities
 *   - ipp_print.c: _fill_job, _validate_job, _start_job, _send_data, _end_job
 *   - ippstatus_monitor.c: _cancel (IPP_CANCEL_JOB half), _start/_get_status
 *     loop reshaped into the single-job monitorJobs
 *
 * Logging: bips LOGD/LOGE map onto stderr, compiled in only with
 * -DNET_IPP_DEBUG (the cdprintnet invariant forbids porting/cdlog.h).
 */
#include <net/ipp/ipphelper.h>

#include <net/ipp/mediasizes.h>




#include <cups/array.h>
#include <cups/cups.h>
#include <cups/http.h>
#include <cups/ipp.h>

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdroid {
namespace net {
namespace ipp {

/* Internal (was public in ipphelper.h until the cups headers became an
   ipphelper.cc implementation detail): http session plumbing used only by
   the exchanges below. */
http_t* connect(const std::string& host, int port, bool useSecure = false);
Status setIppVersion(ipp_t* request, const std::string& printerUri, http_t* http,
        IppVersionState useExistingVersion);


#ifdef NET_IPP_DEBUG
#define LOG(...) do { std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
#else
#define LOG(...) do {} while (0)
#endif

namespace {

/* ipp_t ownership: cupsDoRequest/cupsGetResponse results are ours to delete */
typedef std::unique_ptr<ipp_t, void (*)(ipp_t*)> IppPtr;

IppPtr adopt(ipp_t* response) {
    return IppPtr(response, &ippDelete);
}

/* RAII http session (httpClose) */
struct HttpGuard {
    http_t* http;
    explicit HttpGuard(http_t* h) : http(h) {}
    ~HttpGuard() {
        if (http) httpClose(http);
    }
    HttpGuard(const HttpGuard&) = delete;
    HttpGuard& operator=(const HttpGuard&) = delete;
};

bool startsWith(const char* text, const char* prefix) {
    return std::strncmp(text, prefix, std::strlen(prefix)) == 0;
}

/* bips module-static negotiated version (process-global like upstream).
 * Unlike bips this face is called from several worker threads at once
 * (discovery + job backends), so every access goes through gIppVersionLock:
 * the (major, minor) pair must never be read or written torn. */
int gIppVersionMajor = 2;
int gIppVersionMinor = 0;
std::mutex gIppVersionLock;

/* TLS server-certificate seam (bips ipp_server_cert_cb sat here) */
ServerCertValidator gServerCertValidator;

int serverCertCb(http_t* /*http*/, void* /*tls*/, cups_array_t* certs, void* /*user_data*/) {
    if (gServerCertValidator) {
        http_credential_t* credential = (http_credential_t*)cupsArrayFirst(certs);
        if (credential) {
            LOG("serverCertCb: validate certificate (len=%zu)", credential->datalen);
            return gServerCertValidator((const unsigned char*)credential->data,
                    credential->datalen);
        }
    }
    return 0;
}

int normalizedIppPort(int port) {
    return (port == IPP_PORT) ? ippPort() : port;
}

}  // namespace

void setServerCertValidator(const ServerCertValidator& validator) {
    gServerCertValidator = validator;
}

http_t* connect(const std::string& host, int port, bool useSecure) {
    // Install the cert callback only for the handshake window, like bips
    // wraps cupsSetServerCertCB in ipp_cups_connect.
    if (gServerCertValidator) cupsSetServerCertCB(&serverCertCb, nullptr);

    const int ippPortNumber = normalizedIppPort(port);
    http_t* http = nullptr;
    if (useSecure) {
        http = httpConnect2(host.c_str(), ippPortNumber, nullptr, AF_UNSPEC,
                HTTP_ENCRYPTION_ALWAYS, 1, HTTP_TIMEOUT_MILLIS, nullptr);
        // If ALWAYS doesn't work, fall back to REQUIRED
        if (http == nullptr) {
            http = httpConnect2(host.c_str(), ippPortNumber, nullptr, AF_UNSPEC,
                    HTTP_ENCRYPTION_REQUIRED, 1, HTTP_TIMEOUT_MILLIS, nullptr);
        }
    } else {
        http = httpConnect2(host.c_str(), ippPortNumber, nullptr, AF_UNSPEC,
                HTTP_ENCRYPTION_IF_REQUESTED, 1, HTTP_TIMEOUT_MILLIS, nullptr);
    }

    if (http) {
        httpSetTimeout(http, (double)DEFAULT_IPP_TIMEOUT / 1000, nullptr, 0);
    } else {
        LOG("connect failed addr=%s port=%d", host.c_str(), ippPortNumber);
    }

    if (gServerCertValidator) cupsSetServerCertCB(nullptr, nullptr);
    return http;
}

std::string assemblePrinterUri(const std::string& scheme, const std::string& host,
        int port, const std::string& path) {
    char uri[1024];  // bips MAX_URI_LENGTH
    httpAssembleURIf(HTTP_URI_CODING_ALL, uri, sizeof(uri), scheme.c_str(), nullptr,
            host.c_str(), port, "%s", path.c_str());
    return std::string(uri);
}

std::string getResourceFromURI(const std::string& uri) {
    char scheme[1024];
    char username[1024];
    char host[1024];
    char resource[1024];
    int port = 0;
    httpSeparateURI(HTTP_URI_CODING_ALL, uri.c_str(), scheme, sizeof(scheme), username,
            sizeof(username), host, sizeof(host), &port, resource, sizeof(resource));
    return std::string(resource);
}

namespace {

/* parse_IPPVersions port */
void parseIppVersions(ipp_t* response, IppVersionSupported* ippVersions) {
    if (!ippVersions) return;
    ippVersions->supportsIpp10 = false;
    ippVersions->supportsIpp11 = false;
    ippVersions->supportsIpp20 = false;
    ipp_attribute_t* attrptr = ippFindAttribute(response, "ipp-versions-supported",
            IPP_TAG_KEYWORD);
    if (attrptr) {
        for (int i = 0; i < ippGetCount(attrptr); ++i) {
            const char* value = ippGetString(attrptr, i, nullptr);
            if (std::strcmp("1.0", value) == 0) {
                ippVersions->supportsIpp10 = true;
            } else if (std::strcmp("1.1", value) == 0) {
                ippVersions->supportsIpp11 = true;
            } else if (std::strcmp("2.0", value) == 0) {
                ippVersions->supportsIpp20 = true;
            }
        }
    }
}

/* test_and_set_ipp_version port */
Status testAndSetIppVersion(const std::string& printerUri, http_t* http, int major,
        int minor) {
    Status returnValue = ERROR;
    int serviceUnavailableRetryCount = 0;
    int badRequestRetryCount = 0;
    const std::string httpResource = getResourceFromURI(printerUri);
    static const char* kRequestedAttributes[] = {"ipp-versions-supported"};

    do {
        ipp_t* request = ippNewRequest(IPP_GET_PRINTER_ATTRIBUTES);
        ippSetVersion(request, major, minor);
        ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
                printerUri.c_str());
        ippAddStrings(request, IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes",
                static_cast<int>(sizeof(kRequestedAttributes) / sizeof(kRequestedAttributes[0])),
                nullptr, kRequestedAttributes);
        ipp_t* response = cupsDoRequest(http, request, httpResource.c_str());
        if (response == nullptr) {
            ipp_status_t ippStatus = cupsLastError();
            LOG("testAndSetIppVersion: response is null: ipp_status %d %s", ippStatus,
                    ippErrorString(ippStatus));
            if (ippStatus == IPP_INTERNAL_ERROR) {
                break;
            } else if ((ippStatus == IPP_SERVICE_UNAVAILABLE)
                    && (serviceUnavailableRetryCount < IPP_SERVICE_ERROR_MAX_RETRIES)) {
                serviceUnavailableRetryCount++;
                continue;
            } else if (ippStatus == IPP_BAD_REQUEST) {
                if (badRequestRetryCount > IPP_BAD_REQUEST_MAX_RETRIES) {
                    break;
                }
                badRequestRetryCount++;
                continue;
            } else if (ippStatus == IPP_NOT_FOUND) {
                break;
            }
            returnValue = ERROR;
        } else {
            ipp_status_t ippStatus = cupsLastError();
            LOG("ipp CUPS last ERROR: %d, %s", ippStatus, ippErrorString(ippStatus));
            if (ippStatus == IPP_BAD_REQUEST) {
                if (badRequestRetryCount > IPP_BAD_REQUEST_MAX_RETRIES) {
                    ippDelete(response);
                    break;
                }
                badRequestRetryCount++;
                ippDelete(response);
                continue;
            }

            IppVersionSupported ippVersions;
            parseIppVersions(response, &ippVersions);
            {
                std::lock_guard<std::mutex> guard(gIppVersionLock);
                if (ippVersions.supportsIpp20) {
                    gIppVersionMajor = 2;
                    gIppVersionMinor = 0;
                    returnValue = OK;
                } else if (ippVersions.supportsIpp11) {
                    gIppVersionMajor = 1;
                    gIppVersionMinor = 1;
                    returnValue = OK;
                } else if (ippVersions.supportsIpp10) {
                    gIppVersionMajor = 1;
                    gIppVersionMinor = 0;
                    returnValue = OK;
                } else {
                    returnValue = ERROR;
                }
            }
        }
        if (response != nullptr) ippDelete(response);
        break;
    } while (true);
    return returnValue;
}

/* determine_ipp_version port */
Status determineIppVersion(const std::string& printerUri, http_t* http) {
    if (http == nullptr) {
        LOG("determineIppVersion: http is null cannot continue");
        return ERROR;
    }
    if ((testAndSetIppVersion(printerUri, http, 1, 1) == OK)
            || (testAndSetIppVersion(printerUri, http, 1, 0) == OK)
            || (testAndSetIppVersion(printerUri, http, 2, 0) == OK)) {
        LOG("successfully set ipp version.");
    } else {
        LOG("could not get ipp version using any known ipp version.");
        return ERROR;
    }
    return OK;
}

/*
 * ippSendRequest port: send via cupsSendRequest(), loop on NULL+CONTINUE.
 * Does not delete the request; the response (may be null) belongs to the
 * caller.
 */
ipp_t* sendRequest(http_t* http, ipp_t* request, const std::string& resource) {
    ipp_t* response = nullptr;
    http_status_t result;
    bool retry;

    do {
        retry = false;
        result = cupsSendRequest(http, request, resource.c_str(), ippLength(request));
        if (result != HTTP_ERROR) {
            response = cupsGetResponse(http, resource.c_str());
            result = httpGetStatus(http);
        }

        if (result == HTTP_CONTINUE && response == nullptr) {
            // We need to retry when this happens.
            LOG("sendRequest: (Continue with NULL response) Retry");
            retry = true;
        } else if (result == HTTP_ERROR || result >= HTTP_BAD_REQUEST) {
            break;
        }

        // http_t is opaque in the public headers; upstream read http->state
        if (httpGetState(http) != HTTP_WAITING) {
            httpFlush(http);
        }
    } while (retry);

    return response;
}

/*
 * ipp_doCupsRequest port: sendRequest with the bips retry ladder and the
 * IPP version renegotiation on IPP_VERSION_NOT_SUPPORTED. Does not free the
 * request; returns an owned response (or null). bips gives up when wprint
 * has shut down; there is no wprint runtime here.
 */
ipp_t* doCupsRequest(http_t* http, ipp_t* request, const std::string& httpResource,
        const std::string& printerUri) {
    ipp_t* response = nullptr;
    int serviceUnavailableRetryCount = 0;
    int badRequestRetryCount = 0;
    int internalErrorRetryCount = 0;
    IppVersionState ippVersionSupported = IPP_VERSION_RESOLVED;

    if (http == nullptr || request == nullptr) {
        return nullptr;
    }

    do {
        if (setIppVersion(request, printerUri, http, ippVersionSupported) != OK) {
            LOG("doCupsRequest: setIppVersion failed, version not set");
            break;
        }

        response = sendRequest(http, request, httpResource);
        if (response == nullptr) {
            ipp_status_t ippStatus = cupsLastError();
            if (ippStatus == IPP_INTERNAL_ERROR || ippStatus == (ipp_status_t)HTTP_ERROR) {
                internalErrorRetryCount++;
                if (internalErrorRetryCount > IPP_INTERNAL_ERROR_MAX_RETRIES) {
                    break;
                }
                LOG("doCupsRequest: %s %d received, retry %d of %d", printerUri.c_str(),
                        ippStatus, internalErrorRetryCount, IPP_INTERNAL_ERROR_MAX_RETRIES);
                continue;
            } else if (ippStatus == IPP_SERVICE_UNAVAILABLE) {
                serviceUnavailableRetryCount++;
                if (serviceUnavailableRetryCount > IPP_SERVICE_ERROR_MAX_RETRIES) {
                    break;
                }
                LOG("doCupsRequest: %s IPP_SERVICE_UNAVAILABLE received, retrying %d of %d",
                        printerUri.c_str(), serviceUnavailableRetryCount,
                        IPP_SERVICE_ERROR_MAX_RETRIES);
                continue;
            } else if (ippStatus == IPP_BAD_REQUEST) {
                badRequestRetryCount++;
                if (badRequestRetryCount > IPP_BAD_REQUEST_MAX_RETRIES) {
                    break;
                }
                LOG("doCupsRequest: %s IPP_BAD_REQUEST received. retry (%d) of (%d)",
                        printerUri.c_str(), badRequestRetryCount, IPP_BAD_REQUEST_MAX_RETRIES);
                continue;
            } else if (ippStatus == IPP_NOT_FOUND) {
                LOG("doCupsRequest: %s IPP_NOT_FOUND received.", printerUri.c_str());
                break;
            }
        } else {
            ipp_status_t ippStatus = cupsLastError();
            if (ippStatus == IPP_BAD_REQUEST) {
                badRequestRetryCount++;
                LOG("doCupsRequest: %s IPP_BAD_REQUEST received. retry (%d) of (%d)",
                        printerUri.c_str(), badRequestRetryCount, IPP_BAD_REQUEST_MAX_RETRIES);
                if (badRequestRetryCount > IPP_BAD_REQUEST_MAX_RETRIES) {
                    ippDelete(response);
                    response = nullptr;
                    break;
                }
                ippDelete(response);
                response = nullptr;
                continue;
            } else if (ippStatus == IPP_VERSION_NOT_SUPPORTED) {
                ippVersionSupported = IPP_VERSION_UNSUPPORTED;
                ippDelete(response);
                response = nullptr;
                continue;
            }
        }
        break;
    } while (true);

    return response;
}

/* addMediaIfNotDuplicate port (idx-keyed, over parallel code/index vectors) */
void addMediaIfNotDuplicate(int idx, std::vector<int>* sizesIdxCodes,
        std::vector<int>* sizesIdxTable, int mediaSize) {
    if (idx >= 0) {
        for (size_t j = 0; j < sizesIdxTable->size(); ++j) {
            if ((*sizesIdxTable)[j] == idx) {
                return;  // already added
            }
        }
        sizesIdxCodes->push_back(mediaSize);
        sizesIdxTable->push_back(idx);
    }
}

/* addRollSupportedSizes port: add known sizes that fit on the roll */
void addRollSupportedSizes(unsigned int width, unsigned int minHeight, unsigned int maxHeight,
        std::vector<int>* sizesIdxCodes, std::vector<int>* sizesIdxTable) {
    const MediaSizeTableElement* table = supportedMediaSizes();
    const size_t count = supportedMediaSizeCount();
    for (size_t i = 0; i < count; ++i) {
        if (static_cast<unsigned int>(table[i].widthInMicrometers) / 10 <= width
                && static_cast<unsigned int>(table[i].heightInMicrometers) / 10 >= minHeight
                && static_cast<unsigned int>(table[i].heightInMicrometers) / 10 <= maxHeight) {
            addMediaIfNotDuplicate(static_cast<int>(i), sizesIdxCodes, sizesIdxTable,
                    table[i].mediaSize);
        }
    }
}

/*
 * parse_getMediaSupported port: media-col-ready first (with roll sources),
 * then media-ready, then media-supported. Fills the pwg names of every
 * matched table row.
 *
 * Upstream stopped at the first source that yielded any entry, which starves
 * media-supported when the ready collections only partially match the known
 * table (stock ippeveprinter: media-col-ready letter + number-10 vs a
 * 5-entry media-supported -> 1 of 5 landed). Keep the upstream precedence
 * order — earlier sources are entered first and addMediaIfNotDuplicate keeps
 * their rows on duplicates — but let every source contribute, so the
 * advertised sizes all reach LocalPrinterCapabilities.supportedMediaNames.
 */
void parseMediaSupported(ipp_t* response, std::vector<std::string>* mediaNames) {
    std::vector<int> sizesIdxCodes;
    std::vector<int> sizesIdxTable;
    ipp_attribute_t* attrptr;

    // Check for media-col-ready first
    if ((attrptr = ippFindAttribute(response, "media-col-ready", IPP_TAG_BEGIN_COLLECTION))
            != nullptr) {
        for (int i = 0; i < ippGetCount(attrptr); ++i) {
            ipp_t* collection = ippGetCollection(attrptr, i);
            unsigned int xDimension = 0;
            unsigned int yDimension = 0;
            char mediaTrayTag[257] = {0};  // bips MAX_STRING
            int minHeight = 0;
            int maxHeight = 0;
            for (ipp_attribute_t* attrptr2 = ippFirstAttribute(collection); attrptr2 != nullptr;
                    attrptr2 = ippNextAttribute(collection)) {
                const char* name = ippGetName(attrptr2);
                if (name == nullptr) continue;
                if (std::strcmp("media-size", name) == 0) {
                    ipp_t* collectionSec = ippGetCollection(attrptr2, 0);
                    for (ipp_attribute_t* attrptr3 = ippFirstAttribute(collectionSec);
                            attrptr3 != nullptr; attrptr3 = ippNextAttribute(collectionSec)) {
                        const char* name3 = ippGetName(attrptr3);
                        if (name3 == nullptr) continue;
                        if (std::strcmp("x-dimension", name3) == 0) {
                            xDimension = ippGetInteger(attrptr3, 0);
                        } else if (std::strcmp("y-dimension", name3) == 0) {
                            if (ippGetValueTag(attrptr3) == IPP_TAG_RANGE) {
                                minHeight = ippGetRange(attrptr3, 0, &maxHeight);
                                yDimension = static_cast<unsigned int>(minHeight);
                            } else if (ippGetValueTag(attrptr3) == IPP_TAG_INTEGER) {
                                yDimension = ippGetInteger(attrptr3, 0);
                            }
                        }
                    }
                } else if (std::strcmp("media-source", name) == 0) {
                    const char* source = ippGetString(attrptr2, 0, nullptr);
                    if (source) {
                        std::strncpy(mediaTrayTag, source, sizeof(mediaTrayTag) - 1);
                    }
                }
            }
            if (minHeight > 0 && maxHeight > 0 && std::strstr(mediaTrayTag, "roll") != nullptr) {
                // Roll source: add supported sizes that would fit on the roll
                addRollSupportedSizes(xDimension, static_cast<unsigned int>(minHeight),
                        static_cast<unsigned int>(maxHeight), &sizesIdxCodes, &sizesIdxTable);
            } else {
                int mediaSize = 0;
                const int idx = getMediaSizeNameFromDimens(xDimension, yDimension, &mediaSize);
                addMediaIfNotDuplicate(idx, &sizesIdxCodes, &sizesIdxTable, mediaSize);
            }
        }
    }
    // Check media-ready next in precedence order (duplicates of the
    // media-col-ready rows are dropped by addMediaIfNotDuplicate)
    if ((attrptr = ippFindAttribute(response, "media-ready", IPP_TAG_KEYWORD)) != nullptr) {
        for (int i = 0; i < ippGetCount(attrptr); ++i) {
            const char* tag = ippGetString(attrptr, i, nullptr);
            const int idx = tag ? ippFindMediaSize(tag) : -1;
            int mediaSize = 0;
            if (idx >= 0) mediaSize = supportedMediaSizes()[idx].mediaSize;
            addMediaIfNotDuplicate(idx, &sizesIdxCodes, &sizesIdxTable, mediaSize);
        }
    }
    // Last in precedence: media-supported carries everything the printer
    // advertises, so any size the ready sources missed still lands
    if ((attrptr = ippFindAttribute(response, "media-supported", IPP_TAG_KEYWORD)) != nullptr) {
        for (int i = 0; i < ippGetCount(attrptr); ++i) {
            const char* keyword = ippGetString(attrptr, i, nullptr);
            const int idx = keyword ? ippFindMediaSize(keyword) : -1;
            if (idx >= 0) {
                addMediaIfNotDuplicate(idx, &sizesIdxCodes, &sizesIdxTable,
                        supportedMediaSizes()[idx].mediaSize);
            }
        }
    }

    for (size_t i = 0; i < sizesIdxTable.size(); ++i) {
        mediaNames->push_back(supportedMediaSizes()[sizesIdxTable[i]].pwgName);
    }
    if (sizesIdxTable.empty()) {
        LOG("No supported media found");
    }
}

/* parse_printerUris port */
void parsePrinterUris(ipp_t* response, LocalPrinterCapabilities* capabilities) {
    const int kMaxUris = 10;
    const char* uris[kMaxUris] = {nullptr};
    bool valid[kMaxUris] = {false};
    ipp_attribute_t* attrptr;

    if ((attrptr = ippFindAttribute(response, "printer-uri-supported", IPP_TAG_URI)) != nullptr) {
        for (int i = 0; i < ippGetCount(attrptr) && i < kMaxUris; ++i) {
            uris[i] = ippGetString(attrptr, i, nullptr);
            valid[i] = true;
        }
    }

    // If authentication is required by any URI, mark it invalid
    if ((attrptr = ippFindAttribute(response, "uri-authentication-supported", IPP_TAG_KEYWORD))
            != nullptr) {
        for (int i = 0; i < ippGetCount(attrptr) && i < kMaxUris; ++i) {
            const char* auth = ippGetString(attrptr, i, nullptr);
            // Allow "none" and "requesting-user-name" only
            if (auth != nullptr && std::strcmp("none", auth) != 0
                    && std::strcmp("requesting-user-name", auth) != 0) {
                valid[i] = false;
            }
        }
    }

    // Find a valid URI and copy it into place.
    for (int i = 0; i < kMaxUris; ++i) {
        // Copy if the URI is valid and we haven't yet discovered ipps
        if (valid[i] && capabilities->printerUri.compare(0, 7, "ipps://") != 0) {
            capabilities->printerUri = uris[i];
        }
    }
}

/*
 * parse_printerAttributes port (PDF-direct subset): uris, media, identity,
 * feature switches, pdl list and marker supplies.
 */
void parsePrinterAttributes(ipp_t* response, LocalPrinterCapabilities* capabilities) {
    ipp_attribute_t* attrptr;
    int i;

    parseMediaSupported(response, &capabilities->supportedMediaNames);
    parsePrinterUris(response, capabilities);

    if ((attrptr = ippFindAttribute(response, "printer-dns-sd-name", IPP_TAG_NAME)) != nullptr) {
        capabilities->name = ippGetString(attrptr, 0, nullptr);
    }
    if (capabilities->name.empty()) {
        if ((attrptr = ippFindAttribute(response, "printer-info", IPP_TAG_TEXT)) != nullptr) {
            capabilities->name = ippGetString(attrptr, 0, nullptr);
        }
    }
    if (capabilities->name.empty()) {
        if ((attrptr = ippFindAttribute(response, "printer-name", IPP_TAG_TEXT)) != nullptr) {
            capabilities->name = ippGetString(attrptr, 0, nullptr);
        }
    }

    if ((attrptr = ippFindAttribute(response, "printer-make-and-model", IPP_TAG_TEXT)) != nullptr) {
        capabilities->make = ippGetString(attrptr, 0, nullptr);
    }
    if ((attrptr = ippFindAttribute(response, "printer-uuid", IPP_TAG_URI)) != nullptr) {
        capabilities->uuid = ippGetString(attrptr, 0, nullptr);
    }
    if ((attrptr = ippFindAttribute(response, "printer-location", IPP_TAG_TEXT)) != nullptr) {
        capabilities->location = ippGetString(attrptr, 0, nullptr);
    }
    if ((attrptr = ippFindAttribute(response, "media-default", IPP_TAG_KEYWORD)) != nullptr) {
        capabilities->mediaDefault = ippGetString(attrptr, 0, nullptr);
    }
    if (ippFindAttribute(response, "media-col-default", IPP_TAG_BEGIN_COLLECTION) != nullptr
            || ippFindAttribute(response, "media-col-ready", IPP_TAG_BEGIN_COLLECTION) != nullptr
            || ippFindAttribute(response, "media-col-database", IPP_TAG_BEGIN_COLLECTION) != nullptr) {
        capabilities->mediaColSupported = true;
    }
    if ((attrptr = ippFindAttribute(response, "printer-resolution-default",
             IPP_TAG_RESOLUTION)) != nullptr) {
        int yres = 0;
        ipp_res_t units = IPP_RES_PER_INCH;
        const int xres = ippGetResolution(attrptr, 0, &yres, &units);
        capabilities->resolutionDpi = units == IPP_RES_PER_CM ? (xres * 254) / 100 : xres;
    } else if ((attrptr = ippFindAttribute(response, "printer-resolution-supported",
                      IPP_TAG_RESOLUTION)) != nullptr) {
        int yres = 0;
        ipp_res_t units = IPP_RES_PER_INCH;
        const int xres = ippGetResolution(attrptr, 0, &yres, &units);
        capabilities->resolutionDpi = units == IPP_RES_PER_CM ? (xres * 254) / 100 : xres;
    }

    if ((attrptr = ippFindAttribute(response, "color-supported", IPP_TAG_BOOLEAN)) != nullptr) {
        if (ippGetBoolean(attrptr, 0)) {
            capabilities->color = true;
        }
    }
    if ((attrptr = ippFindAttribute(response, "copies-supported", IPP_TAG_RANGE)) != nullptr) {
        int upper = 0;
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            ippGetRange(attrptr, i, &upper);
        }
        if (upper > 1) {
            capabilities->canCopy = true;
        }
    }
    if ((attrptr = ippFindAttribute(response, "print-color-mode-supported", IPP_TAG_KEYWORD))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            if (std::strcmp("color", ippGetString(attrptr, i, nullptr)) == 0) {
                capabilities->color = true;
            }
        }
    }

    if ((attrptr = ippFindAttribute(response, "document-format-supported", IPP_TAG_MIMETYPE))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            const char* format = ippGetString(attrptr, i, nullptr);
            capabilities->supportedDocumentFormats.push_back(format);
            if (std::strcmp("image/pdf", format) == 0
                    || std::strcmp("application/pdf", format) == 0) {
                capabilities->canPrintPdf = true;
            }
        }
    }
    // PDF-direct: PDF is the only PDL this module can send
    capabilities->isSupported = capabilities->canPrintPdf;

    if ((attrptr = ippFindAttribute(response, "sides-supported", IPP_TAG_KEYWORD)) != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            const char* sides = ippGetString(attrptr, i, nullptr);
            if (std::strcmp(IPP_SIDES_TWO_SIDED_SHORT_EDGE, sides) == 0
                    || std::strcmp(IPP_SIDES_TWO_SIDED_LONG_EDGE, sides) == 0) {
                capabilities->duplex = true;
            }
        }
    }

    // Marker supplies
    if ((attrptr = ippFindAttribute(response, "marker-names", IPP_TAG_NAME)) != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            capabilities->markerNames.push_back(ippGetString(attrptr, i, nullptr));
        }
    }
    if ((attrptr = ippFindAttribute(response, "marker-levels", IPP_TAG_INTEGER)) != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            capabilities->markerLevels.push_back(ippGetInteger(attrptr, i));
        }
    }
    if ((attrptr = ippFindAttribute(response, "marker-colors", IPP_TAG_KEYWORD)) != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            capabilities->markerColors.push_back(ippGetString(attrptr, i, nullptr));
        }
    }

    if ((attrptr = ippFindAttribute(response, "ipp-versions-supported", IPP_TAG_KEYWORD)) != nullptr) {
        bool supportsIpp20 = false;
        bool supportsIpp11 = false;
        bool supportsIpp10 = false;
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            const char* version = ippGetString(attrptr, i, nullptr);
            if (std::strcmp("1.0", version) == 0) {
                supportsIpp10 = true;
            } else if (std::strcmp("1.1", version) == 0) {
                supportsIpp11 = true;
            } else if (std::strcmp("2.0", version) == 0) {
                supportsIpp20 = true;
            }
            // upstream assigns inside the loop; keep the same shape
            if (supportsIpp20) {
                capabilities->ippVersionMajor = 2;
                capabilities->ippVersionMinor = 0;
            } else if (supportsIpp11) {
                capabilities->ippVersionMajor = 1;
                capabilities->ippVersionMinor = 1;
            } else if (supportsIpp10) {
                capabilities->ippVersionMajor = 1;
                capabilities->ippVersionMinor = 0;
            } else {
                // default to 1.0
                capabilities->ippVersionMajor = 1;
                capabilities->ippVersionMinor = 0;
            }
        }
    }

    // Full-bleed: all four margins report a 0 option
    bool topsupported = false, bottomsupported = false, rightsupported = false,
            leftsupported = false;
    if ((attrptr = ippFindAttribute(response, "media-top-margin-supported", IPP_TAG_INTEGER))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            if (ippGetInteger(attrptr, i) == 0) {
                topsupported = true;
                break;
            }
        }
    }
    if ((attrptr = ippFindAttribute(response, "media-bottom-margin-supported", IPP_TAG_INTEGER))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            if (ippGetInteger(attrptr, i) == 0) {
                bottomsupported = true;
                break;
            }
        }
    }
    if ((attrptr = ippFindAttribute(response, "media-right-margin-supported", IPP_TAG_INTEGER))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            if (ippGetInteger(attrptr, i) == 0) {
                rightsupported = true;
                break;
            }
        }
    }
    if ((attrptr = ippFindAttribute(response, "media-left-margin-supported", IPP_TAG_INTEGER))
            != nullptr) {
        for (i = 0; i < ippGetCount(attrptr); ++i) {
            if (ippGetInteger(attrptr, i) == 0) {
                leftsupported = true;
                break;
            }
        }
    }
    if (topsupported && bottomsupported && rightsupported && leftsupported) {
        capabilities->borderless = true;
    }
}

}  // namespace

Status setIppVersion(ipp_t* request, const std::string& printerUri, http_t* http,
        IppVersionState useExistingVersion) {
    LOG("setIppVersion(): enter %d", static_cast<int>(useExistingVersion));
    if (request == nullptr) {
        return ERROR;
    }
    switch (useExistingVersion) {
        case NEW_REQUEST_SEQUENCE: {
            std::lock_guard<std::mutex> guard(gIppVersionLock);
            gIppVersionMajor = 2;
            gIppVersionMinor = 0;
            break;
        }
        case IPP_VERSION_RESOLVED:
            break;
        case IPP_VERSION_UNSUPPORTED:
            // determineIppVersion re-probes (1.1, then 1.0, then 2.0) and
            // takes the lock itself inside testAndSetIppVersion; holding it
            // here would self-deadlock, so it must NOT span this call.
            if (determineIppVersion(printerUri, http) != OK) {
                return ERROR;
            }
            break;
    }
    int major;
    int minor;
    {
        std::lock_guard<std::mutex> guard(gIppVersionLock);
        major = gIppVersionMajor;
        minor = gIppVersionMinor;
    }
    ippSetVersion(request, major, minor);
    return OK;
}

LocalPrinterCapabilities* getCapabilities(const std::string& host, int port,
        const std::string& path) {
    // Requested printer attributes (ippstatus_capabilities.c pattrs, plus the
    // marker supplies this port reports)
    static const char* kPattrs[] = {
        "ipp-versions-supported",
        "printer-make-and-model",
        "printer-info",
        "printer-dns-sd-name",
        "printer-name",
        "printer-location",
        "printer-uuid",
        // requested-attributes is authoritative for printers that honor it
        // (ippeveprinter, RFC 8011): an unrequested printer-state is omitted
        // and the enum parse below would find nothing.
        "printer-state",
        "printer-uri-supported",
        "uri-security-supported",
        "uri-authentication-supported",
        "color-supported",
        "copies-supported",
        "document-format-supported",
        "media-col-default",
        "media-default",
        "media-left-margin-supported",
        "media-right-margin-supported",
        "media-top-margin-supported",
        "media-bottom-margin-supported",
        "media-supported",
        "media-type-supported",
        "output-bin-supported",
        "print-color-mode-supported",
        "print-quality-supported",
        "printer-output-tray",
        "printer-resolution-supported",
        "sides-supported",
        "printer-device-id",
        "epcl-version-supported",
        "pclm-raster-back-side",
        "pclm-strip-height-preferred",
        "pclm-compression-method-preferred",
        "pclm-source-resolution-supported",
        "pwg-raster-document-sheet-back",
        "document-format-details-supported",
        "media-ready",
        "media-col-ready",
        "marker-names",
        "marker-levels",
        "marker-colors",
    };

    const std::string uriPath = path.empty() ? std::string(DEFAULT_IPP_URI_RESOURCE) : path;
    const int ippPortNumber = normalizedIppPort(port);

    http_t* http = connect(host, ippPortNumber);
    if (http == nullptr) {
        LOG("getCapabilities: http is null");
        return nullptr;
    }
    HttpGuard httpGuard(http);

    const std::string printerUri = assemblePrinterUri(IPP_PREFIX, host, ippPortNumber, uriPath);
    const std::string httpResource = getResourceFromURI(printerUri);

    LocalPrinterCapabilities capabilities;
    capabilities.port = ippPortNumber;

    IppPtr request(ippNewRequest(IPP_GET_PRINTER_ATTRIBUTES), &ippDelete);
    if (!request) return nullptr;
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
            printerUri.c_str());
    ippAddStrings(request.get(), IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes",
            static_cast<int>(sizeof(kPattrs) / sizeof(kPattrs[0])), nullptr, kPattrs);

    IppPtr response(doCupsRequest(http, request.get(), httpResource, printerUri), &ippDelete);
    if (!response) {
        ipp_status_t ippStatus = cupsLastError();
        (void)ippStatus;
        LOG("getCapabilities: %s response is null: ipp_status %d %s", printerUri.c_str(),
                ippStatus, ippErrorString(ippStatus));
        return nullptr;
    }

    ipp_status_t ippStatus = cupsLastError();
    parsePrinterAttributes(response.get(), &capabilities);

    ipp_attribute_t* attrptr = ippFindAttribute(response.get(), "printer-state", IPP_TAG_ENUM);
    if (attrptr == nullptr) {
        LOG("printer-state: null");
    } else {
        capabilities.printerState = ippGetInteger(attrptr, 0);
    }

    if (ippStatus >= IPP_OK && ippStatus < IPP_REDIRECTION_OTHER_SITE) {
        capabilities.httpResource = httpResource;
        capabilities.path = uriPath;
        debugListPrinterCapabilities(capabilities);
        return new LocalPrinterCapabilities(capabilities);
    }
    LOG("getCapabilities: ipp_status %d out of range", ippStatus);
    return nullptr;
}

namespace {

/*
 * _fill_job port (PDF-direct). ippNewRequest seeds attributes-charset (utf-8)
 * and attributes-natural-language, which is what the bips version relied on;
 * the PCLm/PWG raster branches are out of scope for this module.
 */
ipp_t* fillJob(ipp_op_t ippOp, const std::string& printerUri, const LocalJobParams& params) {
    ipp_t* request = ippNewRequest(ippOp);
    if (request == nullptr) {
        return nullptr;
    }
    if (setIppVersion(request, printerUri, nullptr, IPP_VERSION_RESOLVED) != OK) {
        ippDelete(request);
        return nullptr;
    }
    const bool is20Capable = params.ipp20Supported;

    ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
            printerUri.c_str());
    ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name", nullptr,
            params.jobOriginatingUserName.c_str());
    ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_NAME, "job-name", nullptr,
            params.jobName.c_str());

    ippAddString(request, IPP_TAG_OPERATION, IPP_TAG_MIMETYPE, "document-format", nullptr,
            PRINT_FORMAT_PDF);

    if (params.epclIppSupported && (params.renderFlags & RENDER_FLAG_AUTO_SCALE)) {
        ippAddBoolean(request, IPP_TAG_JOB, "pdf-fit-to-page", 1);
    }
    // Fix Orientation bug for PDF printers only.
    if (params.renderFlags & RENDER_FLAG_PORTRAIT_MODE) {
        ippAddInteger(request, IPP_TAG_JOB, IPP_TAG_ENUM, "orientation-requested",
                IPP_PRINT_ORIENTATION_PORTRAIT);
    }
    if (params.renderFlags & RENDER_FLAG_LANDSCAPE_MODE) {
        ippAddInteger(request, IPP_TAG_JOB, IPP_TAG_ENUM, "orientation-requested",
                IPP_PRINT_ORIENTATION_LANDSCAPE);
    }

    // Add copies support if required and allowed. Printers reject copies=0
    // (RFC 8011 bounds "copies" at 1..MAX) and PrintJobInfo.getCopies() is 0
    // when unset (PrintJobInfo.java:179 leaves the field at the Java int
    // default), so a non-positive count sends NO attribute and the printer
    // default (one copy) applies — never zero.
    if (params.copiesSupported && params.printFormat == PRINT_FORMAT_PDF
            && params.numCopies > 0) {
        ippAddInteger(request, IPP_TAG_JOB, IPP_TAG_INTEGER, "copies", params.numCopies);
    }

    // Add print quality if requested
    if (params.printQuality) {
        ippAddInteger(request, IPP_TAG_JOB, IPP_TAG_ENUM, "print-quality", params.printQuality);
    }

    // Hardening: only send a resolution the printer advertised (upstream
    // assumed a fully-populated caps struct; minimal devices reject 300dpi).
    if (params.resolutionSupported) {
        ippAddResolution(request, IPP_TAG_JOB, "printer-resolution", IPP_RES_PER_INCH,
                static_cast<int>(params.pixelUnits), static_cast<int>(params.pixelUnits));
    }
    if (params.duplex == DUPLEX_MODE_BOOK) {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, IPP_SIDES_TAG, nullptr,
                IPP_SIDES_TWO_SIDED_LONG_EDGE);
    } else if (params.duplex == DUPLEX_MODE_TABLET) {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, IPP_SIDES_TAG, nullptr,
                IPP_SIDES_TWO_SIDED_SHORT_EDGE);
    } else {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, IPP_SIDES_TAG, nullptr,
                IPP_SIDES_ONE_SIDED);
    }

    if (params.colorSpace == COLOR_SPACE_MONO) {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, IPP_OUTPUT_MODE_TAG, nullptr,
                IPP_OUTPUT_MODE_MONO);
    } else {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, IPP_OUTPUT_MODE_TAG, nullptr,
                IPP_OUTPUT_MODE_COLOR);
    }

    if (is20Capable && params.mediaColSupported) {
        // Not friendly to 1.1 devices.
        ipp_t* col[2];
        int colIndex = -1;

        if (params.mediaTray != TRAY_SRC_AUTO_SELECT) {
            if (params.mediaTray == TRAY_SOURCE_PHOTO_TRAY
                    || params.mediaTray == TRAY_SOURCE_TRAY_1) {
                col[++colIndex] = ippNew();
                ippAddString(col[colIndex], IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-source",
                        nullptr, "main-tray");
            }
        }

        // MEDIA-Type is IPP 2.0 only; margins ride along in the collection
        col[++colIndex] = ippNew();

        // Negative margins => full-bleed (bips renders this as borderless)
        if (params.borderless) {
            ippAddInteger(col[colIndex], IPP_TAG_JOB, IPP_TAG_INTEGER, "media-bottom-margin", 0);
            ippAddInteger(col[colIndex], IPP_TAG_JOB, IPP_TAG_INTEGER, "media-top-margin", 0);
            ippAddInteger(col[colIndex], IPP_TAG_JOB, IPP_TAG_INTEGER, "media-left-margin", 0);
            ippAddInteger(col[colIndex], IPP_TAG_JOB, IPP_TAG_INTEGER, "media-right-margin", 0);
        }

        switch (params.mediaType) {
            case MEDIA_AUTO:
                ippAddString(col[colIndex], IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-type", nullptr,
                        "auto");
                break;
            case MEDIA_PHOTO_GLOSSY:
                ippAddString(col[colIndex], IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-type", nullptr,
                        "photographic-glossy");
                break;
            case MEDIA_PHOTO:
            case MEDIA_ADVANCED_PHOTO:
            case MEDIA_PHOTO_MATTE:
            case MEDIA_PREMIUM_PHOTO:
            case MEDIA_OTHER_PHOTO:
                ippAddString(col[colIndex], IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-type", nullptr,
                        "photographic");
                break;
            default:
                ippAddString(col[colIndex], IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-type", nullptr,
                        "stationery");
                break;
        }

        float mediaWidth = 0.0f;
        float mediaHeight = 0.0f;
        const char* mediaSizeName = nullptr;
        getPwgMediaSize(params.mediaSize, &mediaWidth, &mediaHeight, &mediaSizeName);
        ipp_t* mediaSize = ippNew();

        if (params.mediaSizeName && mediaSizeName != nullptr) {
            ippAddString(mediaSize, IPP_TAG_JOB, IPP_TAG_KEYWORD, "media-size-name", nullptr,
                    mediaSizeName);
        } else {
            ippAddInteger(mediaSize, IPP_TAG_JOB, IPP_TAG_INTEGER, "x-dimension",
                    static_cast<int>(mediaWidth));
            ippAddInteger(mediaSize, IPP_TAG_JOB, IPP_TAG_INTEGER, "y-dimension",
                    static_cast<int>(mediaHeight));
        }
        ippAddCollection(col[colIndex], IPP_TAG_JOB, "media-size", mediaSize);

        // can either set media or media-col; if both sent the device should
        // return client-error-bad-request
        ippAddCollections(request, IPP_TAG_JOB, "media-col", colIndex + 1,
                (const ipp_t**)col);
        while (colIndex >= 0) {
            ippDelete(col[colIndex--]);
        }
        ippDelete(mediaSize);
    } else {
        ippAddString(request, IPP_TAG_JOB, IPP_TAG_KEYWORD, "media", nullptr,
                mapDFMediaToIPPKeyword(params.mediaSize));
    }

    return request;
}

int orientationFromRenderFlags(int renderFlags) {
    if (renderFlags & RENDER_FLAG_PORTRAIT_MODE) return IPP_PRINT_ORIENTATION_PORTRAIT;
    if (renderFlags & RENDER_FLAG_LANDSCAPE_MODE) return IPP_PRINT_ORIENTATION_LANDSCAPE;
    return 0;
}

}  // namespace

Status startJob(const std::string& host, int port, const std::string& path,
        LocalJobParams& params, const std::string& pdfPath, JobCallback cb,
        const CancelProbe& cancelled) {
    // _init port: uri + connection
    const std::string uriPath = path.empty() ? std::string(DEFAULT_IPP_URI_RESOURCE) : path;
    const int ippPortNumber = normalizedIppPort(port);
    const std::string printerUri = assemblePrinterUri(IPP_PREFIX, host, ippPortNumber, uriPath);
    const std::string httpResource = getResourceFromURI(printerUri);

    http_t* http = connect(host, ippPortNumber);
    if (http == nullptr) {
        LOG("startJob: connect failed for %s", printerUri.c_str());
        // Connect-level failure, not a job rejection: the caller may fall
        // back to raw 9100 delivery (never the other way around).
        return UNREACHABLE;
    }
    HttpGuard httpGuard(http);

    // Keep the send buffer near one chunk: with the kernel default (send
    // autotuning reaches megabytes) the whole document would sit in the
    // socket buffer, every cupsWriteRequestData would return immediately
    // and the cooperative cancel probe below would never get a chance to
    // abort a stalled transfer mid-document. A small buffer restores
    // per-chunk backpressure from the printer.
    {
        const int fd = httpGetFd(http);
        if (fd >= 0) {
            const int sndbuf = 65536;  // one document chunk
            ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof(sndbuf));
        }
    }

    if (!params.userAgent.empty()) {
        httpSetDefaultField(http, HTTP_FIELD_USER_AGENT, params.userAgent.c_str());
    }

    JobCallbackParams callbackParams;
    callbackParams.printOrientation = orientationFromRenderFlags(params.renderFlags);

    if (cancelled && cancelled()) {
        LOG("startJob: cancelled before validate_job");
        if (cb) {
            callbackParams.jobState = JOB_STATE_DONE;
            callbackParams.jobDoneResult = JOB_DONE_CANCELLED;
            cb(callbackParams);
        }
        return CANCELLED;
    }

    // _validate_job port
    {
        IppPtr request(fillJob(IPP_VALIDATE_JOB, printerUri, params), &ippDelete);
        if (!request) return ERROR;
        IppPtr response(doCupsRequest(http, request.get(), httpResource, printerUri),
                &ippDelete);
        const char* okString = ippErrorString(IPP_OK);
        if (!response
                || std::strncmp(ippErrorString(cupsLastError()), okString,
                        std::strlen(okString)) != 0) {
            const ipp_status_t ippStatus = cupsLastError();
            LOG("startJob: validate_job failed: ipp_status %d %s", ippStatus,
                    ippErrorString(ippStatus));
            if (ippStatus == IPP_PRINTER_BUSY) {
                // Occupied printer (single-task devices): block-and-retry
                // territory, not a failure.
                if (cb) {
                    callbackParams.jobState = JOB_STATE_BLOCKED;
                    callbackParams.blockedReasons.push_back(BLOCKED_REASON__BUSY);
                    callbackParams.httpState = static_cast<int>(httpGetStatus(http));
                    cb(callbackParams);
                }
                return BUSY;
            }
            if (cb) {
                callbackParams.jobState = JOB_STATE_DONE;
                callbackParams.jobDoneResult = JOB_DONE_ERROR;
                callbackParams.httpState = static_cast<int>(httpGetStatus(http));
                cb(callbackParams);
            }
            return ERROR;
        }
    }

    // _start_job port: chunked Print-Job with a single reconnect retry
    http_status_t status = HTTP_ERROR;
    int failedCount = 0;
    bool retry;
    do {
        retry = false;
        IppPtr request(fillJob(IPP_PRINT_JOB, printerUri, params), &ippDelete);
        if (!request) {
            return ERROR;
        }
        status = cupsSendRequest(http, request.get(), httpResource.c_str(), 0);
        if (status != HTTP_CONTINUE) {
            failedCount++;
            if (failedCount == 1 && (status == HTTP_ERROR || status >= HTTP_BAD_REQUEST)) {
                // We will retry once: we could have just lost our connection
                // and cups will not always attempt a reconnect for us.
                LOG("start_job retry due to internal error");
                retry = true;
                continue;
            }
        }
    } while (retry);

    if (status != HTTP_CONTINUE) {
        LOG("startJob: cupsSendRequest status %d", status);
        if (cb) {
            callbackParams.jobState = JOB_STATE_DONE;
            callbackParams.jobDoneResult = JOB_DONE_ERROR;
            callbackParams.httpState = static_cast<int>(status);
            cb(callbackParams);
        }
        return ERROR;
    }

    // Document accepted; report RUNNING before streaming (bips emits it from
    // the page pipeline, which this face replaces with raw file streaming).
    if (cb) {
        callbackParams.jobState = JOB_STATE_RUNNING;
        callbackParams.httpState = static_cast<int>(status);
        cb(callbackParams);
    }

    // _send_data port: stream the PDF file in chunks
    std::FILE* fp = std::fopen(pdfPath.c_str(), "rb");
    if (fp == nullptr) {
        LOG("startJob: cannot open %s", pdfPath.c_str());
        if (cb) {
            callbackParams.jobState = JOB_STATE_DONE;
            callbackParams.jobDoneResult = JOB_DONE_ERROR;
            cb(callbackParams);
        }
        return ERROR;
    }
    char buffer[65536];
    size_t length;
    while ((length = std::fread(buffer, 1, sizeof(buffer), fp)) != 0) {
        if (cancelled && cancelled()) {
            std::fclose(fp);
            LOG("startJob: cancelled mid-stream, aborting document transfer");
            if (cb) {
                callbackParams.jobState = JOB_STATE_DONE;
                callbackParams.jobDoneResult = JOB_DONE_CANCELLED;
                cb(callbackParams);
            }
            // Closing the http session (httpGuard) truncates the chunked
            // request, so the printer discards the partial job.
            return CANCELLED;
        }
        if (!params.userAgent.empty()) {
            httpSetDefaultField(http, HTTP_FIELD_USER_AGENT, params.userAgent.c_str());
        }
        status = cupsWriteRequestData(http, buffer, length);
        if (status != HTTP_CONTINUE) {
            std::fclose(fp);
            LOG("startJob: cupsWriteRequestData status %d", status);
            if (cb) {
                callbackParams.jobState = JOB_STATE_DONE;
                callbackParams.jobDoneResult = JOB_DONE_ERROR;
                callbackParams.httpState = static_cast<int>(status);
                cb(callbackParams);
            }
            return ERROR;
        }
    }
    std::fclose(fp);

    // _end_job port: zero-length chunk terminates the request
    status = cupsWriteRequestData(http, "", 0);
    Status result = ERROR;
    if (status != HTTP_CONTINUE) {
        LOG("end_job: error from cupsWriteRequestData: status %d", status);
    } else {
        ipp_t* rawResponse = cupsGetResponse(http, httpResource.c_str());
        IppPtr response(adopt(rawResponse));
        // The final IPP status rides on the response, not on the HTTP
        // continue: a printer accepts the transfer (HTTP 200) and may still
        // reject the job (server-error-busy on single-task devices, etc.).
        // Reporting OK without this check marks unprinted jobs COMPLETED.
        const ipp_status_t ippStatus = cupsLastError();
        if (rawResponse == nullptr || ippStatus != IPP_OK) {
            LOG("end_job: Print-Job rejected: ipp_status %d %s", ippStatus,
                    ippErrorString(ippStatus));
            if (ippStatus == IPP_PRINTER_BUSY) {
                // The transfer was accepted but the printer will not take
                // the job (occupied): the job is blocked, not failed.
                result = BUSY;
            }
        } else {
            result = OK;
        }
        ipp_attribute_t* attrptr = rawResponse
                ? ippFindAttribute(rawResponse, "job-id", IPP_TAG_INTEGER) : nullptr;
        if (attrptr == nullptr) {
            LOG("end_job: job id is null; received");
        } else {
            params.jobId = ippGetInteger(attrptr, 0);
            LOG("end_job: job_id %d received", params.jobId);
        }

        if (rawResponse != nullptr && result == OK) {
            for (attrptr = ippFirstAttribute(rawResponse); attrptr;
                    attrptr = ippNextAttribute(rawResponse)) {
                const char* name = ippGetName(attrptr);
                if (name == nullptr) continue;  // group separator
                if (std::strcmp(name, "job-state-reasons") == 0) {
                    for (int i = 0; i < ippGetCount(attrptr); ++i) {
                        if (std::strcmp(ippGetString(attrptr, i, nullptr),
                                    "job-canceled-at-device") == 0) {
                            result = CANCELLED;
                            break;
                        }
                    }
                }
            }
        }
    }

    if (cb) {
        callbackParams.jobId = params.jobId;
        callbackParams.jobState = JOB_STATE_DONE;
        callbackParams.httpState = static_cast<int>(status);
        if (result == OK) {
            callbackParams.jobDoneResult = JOB_DONE_OK;
        } else if (result == CANCELLED) {
            callbackParams.jobDoneResult = JOB_DONE_CANCELLED;
        } else if (result == BUSY) {
            // Busy is not a completion: report BLOCKED with the busy reason
            // (lib_wprint's BLOCKED_REASONS_PRINTER_BUSY mapping) so the job
            // settles in the framework's blocked state, waiting for a retry.
            callbackParams.jobState = JOB_STATE_BLOCKED;
            callbackParams.blockedReasons.push_back(BLOCKED_REASON__BUSY);
        } else {
            callbackParams.jobDoneResult = JOB_DONE_ERROR;
        }
        cb(callbackParams);
    }
    return result;
}

Status cancelJob(const std::string& host, int port, const std::string& path, int jobId,
        const std::string& requestingUser) {
    const std::string uriPath = path.empty() ? std::string(DEFAULT_IPP_URI_RESOURCE) : path;
    const int ippPortNumber = normalizedIppPort(port);
    const std::string printerUri = assemblePrinterUri(IPP_PREFIX, host, ippPortNumber, uriPath);
    const std::string httpResource = getResourceFromURI(printerUri);

    http_t* http = connect(host, ippPortNumber);
    if (http == nullptr) {
        LOG("cancelJob: connect failed for %s", printerUri.c_str());
        return ERROR;
    }
    HttpGuard httpGuard(http);

    IppPtr request(ippNewRequest(IPP_CANCEL_JOB), &ippDelete);
    if (!request) return ERROR;
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
            printerUri.c_str());
    ippAddInteger(request.get(), IPP_TAG_OPERATION, IPP_TAG_INTEGER, "job-id", jobId);
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name",
            nullptr, requestingUser.c_str());

    IppPtr response(doCupsRequest(http, request.get(), httpResource, printerUri), &ippDelete);
    if (!response) {
        ipp_status_t ippStatus = cupsLastError();
        (void)ippStatus;
        LOG("cancelJob: response is null: ipp_status %d %s", ippStatus,
                ippErrorString(ippStatus));
        return ERROR;
    }

    ipp_status_t ippStatus = cupsLastError();
    (void)ippStatus;
    if (ippStatus >= IPP_STATUS_ERROR_BAD_REQUEST) {
        // An error status (e.g. client-error-not-authorized on a
        // user-checked cancel, or not-possible with no matching job id)
        // means the job was NOT canceled on the device — report it instead
        // of a silent OK.
        LOG("cancelJob: cancel refused, IPP status %d %s", ippStatus,
                ippErrorString(ippStatus));
        return ERROR;
    }
    LOG("cancelJob: IPP_Status for cancel request was %d %s", ippStatus,
            ippErrorString(ippStatus));
    return OK;
}

namespace {

/* File descriptor RAII for rawPrint (plain ::close). */
struct FdGuard {
    int fd;
    explicit FdGuard(int f) : fd(f) {}
    ~FdGuard() {
        if (fd >= 0) ::close(fd);
    }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;
};

/* Open a blocking TCP connection to host:port with a bounded connect phase
 * (non-blocking connect + select, HTTP_TIMEOUT_MILLIS) so an unreachable
 * host cannot pin the worker thread for the kernel default. Returns -1 on
 * failure. */
int connectRaw(const std::string& host, int port) {
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* results = nullptr;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &results) != 0) {
        LOG("rawPrint: cannot resolve %s", host.c_str());
        return -1;
    }

    int fd = -1;
    for (struct addrinfo* ai = results; ai != nullptr && fd < 0; ai = ai->ai_next) {
        fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) {
            continue;
        }

        // Non-blocking connect so the attempt is bounded by select() below.
        const int flags = ::fcntl(fd, F_GETFL, 0);
        if (flags >= 0) {
            ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        }
        const int rc = ::connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc != 0 && errno != EINPROGRESS) {
            ::close(fd);
            fd = -1;
            continue;
        }
        if (rc != 0) {
            fd_set writeFds;
            FD_ZERO(&writeFds);
            FD_SET(fd, &writeFds);
            struct timeval timeout;
            timeout.tv_sec = HTTP_TIMEOUT_MILLIS / 1000;
            timeout.tv_usec = (HTTP_TIMEOUT_MILLIS % 1000) * 1000;
            if (::select(fd + 1, nullptr, &writeFds, nullptr, &timeout) <= 0) {
                LOG("rawPrint: connect to %s:%d timed out", host.c_str(), port);
                ::close(fd);
                fd = -1;
                continue;
            }
            int socketError = 0;
            socklen_t errorLen = sizeof(socketError);
            if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &socketError, &errorLen) != 0
                    || socketError != 0) {
                LOG("rawPrint: connect to %s:%d failed: %s", host.c_str(), port,
                        std::strerror(socketError != 0 ? socketError : errno));
                ::close(fd);
                fd = -1;
                continue;
            }
        }

        // Back to blocking I/O with a send timeout for the streaming phase.
        if (flags >= 0) {
            ::fcntl(fd, F_SETFL, flags);
        }
        struct timeval sendTimeout;
        sendTimeout.tv_sec = DEFAULT_IPP_TIMEOUT / 1000;
        sendTimeout.tv_usec = (DEFAULT_IPP_TIMEOUT % 1000) * 1000;
        ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &sendTimeout, sizeof(sendTimeout));
    }
    ::freeaddrinfo(results);
    return fd;
}

}  // namespace

Status rawPrint(const std::string& host, const std::string& pdfPath, int port) {
    const int effectivePort = port > 0 ? port : RAW_PRINT_PORT;

    int fd = connectRaw(host, effectivePort);
    if (fd < 0) {
        return ERROR;
    }
    FdGuard fdGuard(fd);

    std::FILE* fp = std::fopen(pdfPath.c_str(), "rb");
    if (fp == nullptr) {
        LOG("rawPrint: cannot open %s", pdfPath.c_str());
        return ERROR;
    }

    Status result = OK;
    char buffer[65536];
    size_t length;
    while ((length = std::fread(buffer, 1, sizeof(buffer), fp)) != 0) {
        size_t sent = 0;
        while (sent < length) {
            // MSG_NOSIGNAL: a printer closing early must not raise SIGPIPE.
            const ssize_t n = ::send(fd, buffer + sent, length - sent, MSG_NOSIGNAL);
            if (n < 0) {
                if (errno == EINTR) continue;
                LOG("rawPrint: send to %s:%d failed: %s", host.c_str(), effectivePort,
                        std::strerror(errno));
                result = ERROR;
                break;
            }
            sent += static_cast<size_t>(n);
        }
        if (result != OK) {
            break;
        }
    }
    std::fclose(fp);

    // Closing the stream is the end-of-job signal a JetDirect listener
    // prints on; ~FdGuard issues it.
    if (result == OK) {
        LOG("rawPrint: streamed %s to %s:%d", pdfPath.c_str(), host.c_str(), effectivePort);
    }
    return result;
}

namespace {

/* job-state-reasons keyword -> BackendConstants vocabulary; nullptr when the
 * reason is benign. Prefix match: RFC 2911 allows -error/-warning/-report
 * suffixes (same treatment as get_PrinterStateReason). */
const char* mapJobStateReason(const char* reason) {
    if (startsWith(reason, "media-needed") || startsWith(reason, "media-empty")) {
        return BLOCKED_REASON__OUT_OF_PAPER;
    }
    if (startsWith(reason, "media-jam")) {
        return BLOCKED_REASON__JAMMED;
    }
    if (startsWith(reason, "toner-low")) {
        return BLOCKED_REASON__LOW_ON_TONER;
    }
    if (startsWith(reason, "marker-supply-low")) {
        return BLOCKED_REASON__LOW_ON_INK;
    }
    if (startsWith(reason, "toner-empty")) {
        return BLOCKED_REASON__OUT_OF_TONER;
    }
    if (startsWith(reason, "marker-supply-empty")) {
        return BLOCKED_REASON__OUT_OF_INK;
    }
    if (startsWith(reason, "cover-open") || startsWith(reason, "door-open")) {
        return BLOCKED_REASON__DOOR_OPEN;
    }
    if (startsWith(reason, "job-canceled-at-device")
            || startsWith(reason, "job-canceled-by-user")) {
        return BLOCKED_REASON__CANCELLED;
    }
    if (startsWith(reason, "printer-stopped") || startsWith(reason, "other")) {
        return BLOCKED_REASON__SERVICE_REQUEST;
    }
    return nullptr;
}

/* ipp_jstate_t -> JobCallbackParams job state; returns true when terminal */
bool mapJobState(ipp_jstate_t state, JobCallbackParams* params) {
    params->jobDoneResult.clear();
    switch (state) {
        case IPP_JOB_PENDING:
        case IPP_JOB_HELD:
            params->jobState = JOB_STATE_QUEUED;
            return false;
        case IPP_JOB_PROCESSING:
            params->jobState = JOB_STATE_RUNNING;
            return false;
        case IPP_JOB_STOPPED:
            params->jobState = JOB_STATE_BLOCKED;
            return false;
        case IPP_JOB_CANCELED:
            params->jobState = JOB_STATE_DONE;
            params->jobDoneResult = JOB_DONE_CANCELLED;
            return true;
        case IPP_JOB_ABORTED:
            params->jobState = JOB_STATE_DONE;
            params->jobDoneResult = JOB_DONE_ERROR;
            return true;
        case IPP_JOB_COMPLETED:
            params->jobState = JOB_STATE_DONE;
            params->jobDoneResult = JOB_DONE_OK;
            return true;
        default:
            params->jobState = JOB_STATE_OTHER;
            return false;
    }
}

/* Scan a Get-Jobs response for one job; true when the job was found. */
bool findJobState(ipp_t* response, int jobId, ipp_jstate_t* state,
        std::vector<std::string>* reasons) {
    int groupJobId = -1;
    bool haveState = false;
    bool found = false;
    for (ipp_attribute_t* attr = ippFirstAttribute(response); attr;
            attr = ippNextAttribute(response)) {
        const char* name = ippGetName(attr);
        if (name == nullptr) continue;  // group separator
        if (std::strcmp(name, "job-id") == 0) {
            groupJobId = ippGetInteger(attr, 0);
            haveState = false;
            continue;
        }
        if (groupJobId != jobId) continue;
        if (std::strcmp(name, "job-state") == 0) {
            *state = (ipp_jstate_t)ippGetInteger(attr, 0);
            haveState = true;
            found = true;
        } else if (std::strcmp(name, "job-state-reasons") == 0) {
            for (int i = 0; i < ippGetCount(attr); ++i) {
                reasons->push_back(ippGetString(attr, i, nullptr));
            }
        }
    }
    return found && haveState;
}

}  // namespace

void monitorJobs(const std::string& host, int port, const std::string& path, int jobId,
        JobCallback cb, std::atomic<bool>& stop) {
    // Requested job attributes (ippstatus_monitor.c _cancel)
    static const char* kPattrs[] = {"job-id", "job-state", "job-state-reasons"};

    const std::string uriPath = path.empty() ? std::string(DEFAULT_IPP_URI_RESOURCE) : path;
    const int ippPortNumber = normalizedIppPort(port);
    const std::string printerUri = assemblePrinterUri(IPP_PREFIX, host, ippPortNumber, uriPath);
    const std::string httpResource = getResourceFromURI(printerUri);

    http_t* http = connect(host, ippPortNumber);
    if (http == nullptr) {
        // bips posts UNABLE_TO_CONNECT and waits; this face reports offline and
        // returns, leaving retry policy to the caller.
        if (cb) {
            JobCallbackParams params;
            params.jobId = jobId;
            params.jobState = JOB_STATE_OTHER;
            params.blockedReasons.push_back(BLOCKED_REASON__OFFLINE);
            cb(params);
        }
        return;
    }
    HttpGuard httpGuard(http);

    JobCallbackParams lastParams;
    bool haveLast = false;

    while (!stop.load()) {
        bool terminal = false;
        bool report = false;
        JobCallbackParams params;
        params.jobId = jobId;

        IppPtr request(ippNewRequest(IPP_GET_JOBS), &ippDelete);
        if (!request) return;
        ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
                printerUri.c_str());
        ippAddBoolean(request.get(), IPP_TAG_OPERATION, "my-jobs", 1);
        ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name",
                nullptr, "");  // bips always sends the attribute
        // (upstream sized this wrong: sizeof(pattrs)/sizeof(pattrs[1]))
        ippAddStrings(request.get(), IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes",
                3, nullptr, kPattrs);

        IppPtr response(doCupsRequest(http, request.get(), httpResource, printerUri),
                &ippDelete);
        if (!response) {
            ipp_status_t ippStatus = cupsLastError();
            (void)ippStatus;
            LOG("monitorJobs: response is null, ipp_status %d: %s", ippStatus,
                    ippErrorString(ippStatus));
            params.jobState = JOB_STATE_OTHER;
            params.blockedReasons.push_back(BLOCKED_REASON__OFFLINE);
            report = true;
        } else {
            ipp_jstate_t state = IPP_JOB_PENDING;
            std::vector<std::string> reasons;
            if (findJobState(response.get(), jobId, &state, &reasons)) {
                terminal = mapJobState(state, &params);
                for (size_t i = 0; i < reasons.size(); ++i) {
                    const char* mapped = mapJobStateReason(reasons[i].c_str());
                    if (mapped != nullptr) {
                        params.blockedReasons.push_back(mapped);
                    }
                }
                report = true;
            }
            // Successful listing without our job: many printers purge finished
            // jobs quickly, so treat a previously seen job vanishing as done;
            // upstream kept polling because the Java layer drove completion.
            if (!report && haveLast) {
                params.jobState = JOB_STATE_DONE;
                params.jobDoneResult = JOB_DONE_OTHER;
                terminal = true;
                report = true;
            }
        }

        if (report && cb
                && (!haveLast || lastParams.jobState != params.jobState
                        || lastParams.jobDoneResult != params.jobDoneResult
                        || lastParams.blockedReasons != params.blockedReasons)) {
            cb(params);
        }
        if (report) {
            lastParams = params;
            haveLast = true;
        }
        if (terminal) {
            return;
        }

        // bips sleeps 1s between polls; split so stop is honored promptly
        for (int i = 0; i < 10 && !stop.load(); ++i) {
            usleep(100000);
        }
    }
}

void getCompletedJobStats(const std::string& host, int port, const std::string& path,
        int& jobCount, int& impressions) {
    jobCount = -1;   // transport/IPP failure until proven otherwise
    impressions = 0;
    // Same request shape as monitorJobs' poll (ippstatus_monitor.c), with
    // which-jobs=completed and the lifetime counter attribute.
    static const char* kPattrs[] = {"job-id", "job-impressions-completed"};
    const std::string uriPath = path.empty() ? std::string(DEFAULT_IPP_URI_RESOURCE) : path;
    const int ippPortNumber = normalizedIppPort(port);
    const std::string printerUri = assemblePrinterUri(IPP_PREFIX, host, ippPortNumber, uriPath);
    const std::string httpResource = getResourceFromURI(printerUri);

    http_t* http = connect(host, ippPortNumber);
    if (http == nullptr) return;
    HttpGuard httpGuard(http);

    IppPtr request(ippNewRequest(IPP_GET_JOBS), &ippDelete);
    if (!request) return;
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr,
            printerUri.c_str());
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "which-jobs", nullptr,
            "completed");
    ippAddString(request.get(), IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name",
            nullptr, "");  // bips always sends the attribute
    // No explicit limit: a printer with more history than a capped request
    // would silently under-count the lifetime totals.
    ippAddStrings(request.get(), IPP_TAG_OPERATION, IPP_TAG_KEYWORD, "requested-attributes",
            2, nullptr, kPattrs);

    IppPtr response(doCupsRequest(http, request.get(), httpResource, printerUri),
            &ippDelete);
    if (!response) {
        LOG("getCompletedJobStats: response is null, ipp_status %d: %s", cupsLastError(),
                ippErrorString(cupsLastError()));
        return;
    }
    jobCount = 0;
    bool inJob = false;
    for (ipp_attribute_t* attr = ippFirstAttribute(response.get()); attr != nullptr;
            attr = ippNextAttribute(response.get())) {
        if (ippGetGroupTag(attr) == IPP_TAG_JOB) {
            if (!inJob) {
                ++jobCount;   // one attributes group per job
                inJob = true;
            }
            const char* name = ippGetName(attr);   // separators have none
            if (name != nullptr
                    && strcmp(name, "job-impressions-completed") == 0
                    && ippGetValueTag(attr) == IPP_TAG_INTEGER) {
                const int value = ippGetInteger(attr, 0);
                if (value > 0) {   // printers may report -1 "unknown"
                    impressions += value;
                }
            }
        } else {
            inJob = false;
        }
    }
}

}  // namespace ipp
}  // namespace net
}  // namespace cdroid
