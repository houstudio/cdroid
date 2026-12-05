#ifndef __CDROID_BLUETOOTH_OBEX_OBEXTRANSPORT_H__
#define __CDROID_BLUETOOTH_OBEX_OBEXTRANSPORT_H__

#include <obex/basestream.h>

namespace cdroid {

/**
 * Port of javax.obex.ObexTransport: the underlying transport connection
 * which carries the OBEX protocol (TCP, the RFCOMM device file exposed
 * by Bluetooth or USB in the kernel, an RFCOMM socket emulated on the
 * Android platform, IrDA). Each medium provides its own implementation
 * wrapping the same interface.
 *
 * IOException maps to std::runtime_error. The streams returned by the
 * open*Stream() methods belong to the transport (the
 * BluetoothSocket::getInputStream() ownership precedent) and are
 * released by close().
 */
class ObexTransport {
public:
    virtual ~ObexTransport() = default;

    virtual void create() = 0;
    virtual void listen() = 0;
    virtual void close() = 0;
    virtual void connect() = 0;
    virtual void disconnect() = 0;

    virtual InputStream* openInputStream() = 0;
    virtual OutputStream* openOutputStream() = 0;
    virtual DataInputStream* openDataInputStream() = 0;
    virtual DataOutputStream* openDataOutputStream() = 0;

    /* The maximum OBEX packet that can be sent over the transport (for
     * L2CAP the Max SDU reported by the peer); sets the outgoing packet
     * size and shall not change. -1 = don't care (RFCOMM and transports
     * whose packet size is unrelated); a smaller value may be returned
     * (PBAP-style) to protect other profiles sharing the transport. */
    virtual int getMaxTransmitPacketSize() const = 0;

    /* The maximum OBEX packet that can be received over the transport
     * (for L2CAP the Max SDU configured for the channel), used to
     * validate incoming packet sizes. -1 = don't care. */
    virtual int getMaxReceivePacketSize() const = 0;

    /* true when the transport supports SRM and it is to be enabled. */
    virtual bool isSrmSupported() const = 0;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_OBEXTRANSPORT_H__ */
