/*********************************************************************************
 * Port of javax.obex.ObexPacket: one OBEX packet read off a stream — the
 * header id byte, the 16-bit total length, and the payload bytes following
 * the 3-byte prefix. ServerOperation/ClientSession parse every incoming
 * packet through read().
 *
 * javax.obex consumes java.io streams. cdroid has no java.io at this layer
 * (src/gui/core/iostreams.h is std::istream glue over assets, not the
 * byte-oriented java.io contract), so the minimal java.io surface the obex
 * module needs lives in basestream.h — the root of the obex stream
 * plumbing this header shares (PrivateInputStream and the transport
 * adapters derive from that same InputStream).
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_OBEXPACKET_H__
#define __CDROID_BLUETOOTH_OBEX_OBEXPACKET_H__

#include <cstdint>
#include <stdexcept>
#include <vector>

#include <obex/basestream.h>

namespace cdroid {

class ObexPacket {
public:
    int mHeaderId;
    int mLength;
    /* Bytes following the 3-byte (id, 16-bit length) prefix; empty when
     * the packet carries no payload (Java's null). */
    std::vector<uint8_t> mPayload;

    /* Creates a complete OBEX packet by reading data from an InputStream.
     * @param is the input stream to read from.
     * @return the OBEX packet read.
     * @throws std::runtime_error if an IO error occurs during read. */
    static ObexPacket read(InputStream& is);

    /* Reads the remainder of an OBEX packet, with a specified headerId.
     * @param headerId the headerId already read from the stream.
     * @param is the stream to read from, assuming 1 byte has already been
     * read.
     * @return the OBEX packet read.
     * @throws std::runtime_error if an IO error occurs during read. */
    static ObexPacket read(int headerId, InputStream& is);

private:
    ObexPacket(int headerId, int length);
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_OBEXPACKET_H__ */
