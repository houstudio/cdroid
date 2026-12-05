#ifndef __CDROID_BLUETOOTH_OBEX_PIPETRANPORT_H__
#define __CDROID_BLUETOOTH_OBEX_PIPETRANPORT_H__

#include <utility>

#include <obex/basestream.h>
#include <obex/obextransport.h>

namespace cdroid {

/**
 * In-process loopback ObexTransport for the unit tests: a matched pair
 * of transports over one socketpair(2), so a ClientSession and a
 * ServerSession can be wired together inside a single process with the
 * same blocking-stream semantics the real transports have — a read
 * blocks until the peer writes, an end-of-stream surfaces at the reader
 * when the peer closes, a write blocks until the peer's socket buffer
 * takes the bytes. createPair() hands out both ends; the caller owns
 * them and each end closes its own socket.
 *
 * The stream semantics are the BluetoothInputStream /
 * BluetoothOutputStream ones used by ObexTransportOverBluetoothSocket
 * (read() = one byte 0..255 or -1 at end of stream, the bulk read
 * returns whatever a single read produced, a write never reports a
 * partial count); available() is the socket's readable byte count, like
 * AOSP's BluetoothSocket.available(). create/listen/connect/disconnect
 * are empty (the ends are born connected, like the wrapped connected
 * BluetoothSocket); the packet size caps stay at -1 ("don't care" — the
 * byte stream carries any OBEX packet size) and SRM is not supported.
 * IOException maps to std::runtime_error.
 */
class PipeTransport : public ObexTransport {
public:
    /* Creates the already-connected pair (first = one end, second = the
     * peer). Throws std::runtime_error when socketpair(2) fails — the
     * IOException of a transport that cannot create its socket. */
    static std::pair<PipeTransport*, PipeTransport*> createPair();

    /* Closes this end's socket. */
    ~PipeTransport() override;

    PipeTransport(const PipeTransport&) = delete;
    PipeTransport& operator=(const PipeTransport&) = delete;

    /* Closes this end (idempotent); a closed end's streams report the
     * error a closed socket would. */
    void close() override;

    /* Returns the same stream objects on every call; the transport owns
     * them. */
    InputStream* openInputStream() override;
    OutputStream* openOutputStream() override;
    DataInputStream* openDataInputStream() override;
    DataOutputStream* openDataOutputStream() override;

    /* Empty: the pair is connected at construction. */
    void connect() override;
    void create() override;
    void disconnect() override;
    void listen() override;

    /* -1: the stream does not limit the OBEX packet size. */
    int getMaxTransmitPacketSize() const override;
    int getMaxReceivePacketSize() const override;

    /* false: SRM is not exercised over the loopback. */
    bool isSrmSupported() const override;

private:
    explicit PipeTransport(int fd);

    int mFd;

    /* Lazily minted stream adapters and wrappers, deleted by the
     * destructor; they observe mFd through the pointer so close() takes
     * effect on them. */
    InputStream* mInputStream;
    OutputStream* mOutputStream;
    DataInputStream* mDataInputStream;
    DataOutputStream* mDataOutputStream;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_PIPETRANPORT_H__ */
