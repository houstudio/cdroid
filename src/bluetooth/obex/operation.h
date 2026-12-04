#ifndef __CDROID_BLUETOOTH_OBEX_OPERATION_H__
#define __CDROID_BLUETOOTH_OBEX_OPERATION_H__

#include <cstdint>
#include <string>

#include <obex/basestream.h>

namespace cdroid {

class HeaderSet;

/**
 * Port of javax.obex.Operation: manipulates a single OBEX PUT or GET
 * operation. The implementation sends OBEX packets as they are built; if
 * the peer ends the operation, the next read, write or sendHeaders()
 * throws (IOException -> std::runtime_error), exactly as in Java.
 *
 * Header handling: headers are received as the operation proceeds and
 * retrieved with getReceivedHeader(); headers set with sendHeaders() are
 * sent in the next packet exchange.
 *
 * PUT: close() on the OutputStream returned by openOutputStream() (or
 * openDataOutputStream()) signals the request is done — the End-Of-Body
 * header is sent and the final bit set; getResponseCode() implicitly
 * closes it. GET: openInputStream()/openDataInputStream() signals the
 * request is done; getResponseCode() implicitly closes the InputStream.
 *
 * Stream ownership: the raw streams returned by openInputStream() /
 * openOutputStream() belong to the Operation (its close() closes them);
 * do not delete them. The Data* wrappers returned by
 * openDataInputStream() / openDataOutputStream() belong to the caller —
 * delete only the wrapper; its close() closes the wrapped stream
 * (java.io filter semantics) without freeing it.
 */
class Operation {
public:
    virtual ~Operation() = default;

    /* Sends an ABORT message to the peer: the corresponding input and
     * output streams and this object are closed. No headers are sent in
     * the abort request. */
    virtual void abort() = 0;

    /* The headers received during the operation (a copy — modifying it
     * has no effect, as in Java). */
    virtual HeaderSet getReceivedHeader() = 0;

    /* The headers to send in the next OBEX message. */
    virtual void sendHeaders(const HeaderSet& headers) = 0;

    /* The response code received from the peer (ResponseCodes). May
     * implicitly close the request's streams, as in Java. */
    virtual int getResponseCode() = 0;

    /* Always empty (Java returns null). */
    virtual std::string getEncoding() const = 0;

    /* The length specified by the OBEX Length header, or -1 when the
     * header was not included. */
    virtual int64_t getLength() const = 0;

    virtual int getHeaderLength() const = 0;

    /* The value specified in the OBEX Type header; empty when the header
     * was not included (Java null). */
    virtual std::string getType() const = 0;

    /* See the ownership note above: raw streams are the Operation's. */
    virtual InputStream* openInputStream() = 0;
    virtual DataInputStream* openDataInputStream() = 0;
    virtual OutputStream* openOutputStream() = 0;
    virtual DataOutputStream* openDataOutputStream() = 0;

    virtual void close() = 0;

    virtual int getMaxPacketSize() const = 0;

    /* Suppresses the (empty) Body header of the first request packet. */
    virtual void noBodyHeader() = 0;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_OPERATION_H__ */
