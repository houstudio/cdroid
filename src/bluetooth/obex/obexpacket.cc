#include <utility>

#include <obex/obexpacket.h>

namespace cdroid {

ObexPacket ObexPacket::read(InputStream& is) {
    int headerId = is.read();
    return read(headerId, is);
}

ObexPacket ObexPacket::read(int headerId, InputStream& is) {
    // Read the 2 byte length field from the stream
    int length = is.read();
    length = (length << 8) + is.read();

    ObexPacket newPacket(headerId, length);

    if (length > 3) {
        // First three bytes already read, compensating for this
        std::vector<uint8_t> temp(length - 3, 0);
        int bytesReceived = is.read(temp);
        while (bytesReceived != (int)temp.size()) {
            bytesReceived += is.read(temp, bytesReceived, (int)temp.size() - bytesReceived);
        }
        newPacket.mPayload = std::move(temp);
    }
    return newPacket;
}

ObexPacket::ObexPacket(int headerId, int length)
    : mHeaderId(headerId),
      mLength(length) {
}

} // namespace cdroid
