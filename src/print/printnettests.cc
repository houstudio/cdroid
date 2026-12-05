/*********************************************************************************
 * Phase A smoke test: exercise the vendored libcups client against a real IPP
 * endpoint (ippeveprinter on localhost, or any LAN printer).
 *
 *   printnettests attrs ipp://localhost:8631/ipp/print
 *   printnettests print ipp://localhost:8631/ipp/print page.pdf
 *
 * No cdroid dependency — this binary must build and run headless (the module
 * plan's cdprintnet invariant). Verified observable: printer attributes dump /
 * job-id echoed back after a Print-Job.
 *********************************************************************************/
#include <cups/cups.h>
#include <cups/http.h>
#include <cups/ipp.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <cstdlib>

namespace {

struct UriParts {
    std::string host;
    int port = 631;
    std::string resource = "/ipp/print";
};

// Minimal "ipp://host[:port]/path" splitter — enough for the smoke test.
bool splitUri(const std::string& uri, UriParts& out) {
    const std::string scheme = "ipp://";
    if (uri.compare(0, scheme.size(), scheme) != 0) return false;
    const size_t authEnd = uri.find('/', scheme.size());
    std::string hostport = uri.substr(scheme.size(),
            authEnd == std::string::npos ? std::string::npos : authEnd - scheme.size());
    if (authEnd != std::string::npos && authEnd + 1 < uri.size())
        out.resource = uri.substr(authEnd);
    const size_t colon = hostport.rfind(':');
    if (colon != std::string::npos) {
        out.host = hostport.substr(0, colon);
        out.port = atoi(hostport.c_str() + colon + 1);
    } else {
        out.host = hostport;
    }
    return !out.host.empty();
}

void dumpAttr(ipp_attribute_t* attr) {
    printf("  %s =", ippGetName(attr));
    const int count = ippGetCount(attr);
    for (int i = 0; i < count; ++i) {
        switch (ippGetValueTag(attr)) {
        case IPP_TAG_INTEGER:
        case IPP_TAG_ENUM:
            printf(" %d", ippGetInteger(attr, i));
            break;
        case IPP_TAG_BOOLEAN:
            printf(" %s", ippGetBoolean(attr, i) ? "true" : "false");
            break;
        case IPP_TAG_RESOLUTION: {
            // 2.2.9 signature: returns xres, writes yres + units.
            int y = 0;
            ipp_res_t units = IPP_RES_PER_INCH;
            const int x = ippGetResolution(attr, i, &y, &units);
            printf(" %dx%d", x, y);
            break;
        }
        case IPP_TAG_RANGE: {
            // 2.2.9 signature: returns lower, writes upper.
            int upper = 0;
            const int lower = ippGetRange(attr, i, &upper);
            printf(" %d-%d", lower, upper);
            break;
        }
        default: {
            const char* s = ippGetString(attr, i, nullptr);
            if (s) printf(" \"%s\"", s);
            break;
        }
        }
    }
    printf("\n");
}

int cmdAttrs(const UriParts& uri) {
    http_t* http = httpConnect2(uri.host.c_str(), uri.port, nullptr, AF_UNSPEC,
                                HTTP_ENCRYPTION_IF_REQUESTED, 1, 30000, nullptr);
    if (!http) {
        fprintf(stderr, "connect %s:%d failed\n", uri.host.c_str(), uri.port);
        return 2;
    }
    const std::string full = "ipp://" + uri.host + ":" + std::to_string(uri.port) + uri.resource;
    ipp_t* req = ippNewRequest(IPP_GET_PRINTER_ATTRIBUTES);
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr, full.c_str());
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name", nullptr, "printnettests");
    ipp_t* resp = cupsDoRequest(http, req, uri.resource.c_str());
    if (!resp) {
        fprintf(stderr, "request failed: %s\n", cupsLastErrorString());
        httpClose(http);
        return 3;
    }
    printf("IPP status: 0x%04x (%s)\n", ippGetStatusCode(resp) & 0xFFFF,
           cupsLastErrorString());
    static const char* kKeys[] = {
        "printer-name", "printer-make-and-model", "printer-state",
        "printer-state-reasons", "document-format-supported", "media-supported",
        "marker-names", "marker-levels", "printer-uuid", NULL};
    for (int k = 0; kKeys[k]; ++k) {
        ipp_attribute_t* attr = ippFindAttribute(resp, kKeys[k], IPP_TAG_ZERO);
        if (attr) dumpAttr(attr);
    }
    ippDelete(resp);
    httpClose(http);
    return 0;
}

int cmdPrint(const UriParts& uri, const char* pdfPath) {
    http_t* http = httpConnect2(uri.host.c_str(), uri.port, nullptr, AF_UNSPEC,
                                HTTP_ENCRYPTION_IF_REQUESTED, 1, 30000, nullptr);
    if (!http) {
        fprintf(stderr, "connect %s:%d failed\n", uri.host.c_str(), uri.port);
        return 2;
    }
    const std::string full = "ipp://" + uri.host + ":" + std::to_string(uri.port) + uri.resource;
    ipp_t* req = ippNewRequest(IPP_PRINT_JOB);
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_URI, "printer-uri", nullptr, full.c_str());
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_NAME, "requesting-user-name", nullptr, "printnettests");
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_MIMETYPE, "document-format", nullptr, "application/pdf");
    ippAddString(req, IPP_TAG_OPERATION, IPP_TAG_NAME, "job-name", nullptr, "cdroid-smoke");
    ippAddInteger(req, IPP_TAG_JOB, IPP_TAG_INTEGER, "copies", 1);
    ipp_t* resp = cupsDoFileRequest(http, req, uri.resource.c_str(), pdfPath);
    if (!resp) {
        fprintf(stderr, "print failed: %s\n", cupsLastErrorString());
        httpClose(http);
        return 3;
    }
    ipp_attribute_t* jobId = ippFindAttribute(resp, "job-id", IPP_TAG_INTEGER);
    ipp_attribute_t* jobState = ippFindAttribute(resp, "job-state", IPP_TAG_ENUM);
    printf("Print-Job status: 0x%04x (%s)\n", ippGetStatusCode(resp) & 0xFFFF,
           cupsLastErrorString());
    if (jobId) printf("  job-id = %d\n", ippGetInteger(jobId, 0));
    if (jobState) printf("  job-state = %d\n", ippGetInteger(jobState, 0));
    const bool ok = ippGetStatusCode(resp) == IPP_OK;
    ippDelete(resp);
    httpClose(http);
    return ok ? 0 : 4;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s attrs|print <ipp-uri> [file.pdf]\n", argv[0]);
        return 1;
    }
    UriParts uri;
    if (!splitUri(argv[2], uri)) {
        fprintf(stderr, "bad uri: %s\n", argv[2]);
        return 1;
    }
    if (strcmp(argv[1], "attrs") == 0) return cmdAttrs(uri);
    if (strcmp(argv[1], "print") == 0) {
        if (argc < 4) {
            fprintf(stderr, "print needs a file\n");
            return 1;
        }
        return cmdPrint(uri, argv[3]);
    }
    fprintf(stderr, "unknown command %s\n", argv[1]);
    return 1;
}
