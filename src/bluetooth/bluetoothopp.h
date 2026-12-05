/*********************************************************************************
 * Port of the android.bluetooth.opp Object Push profile — the SEND side,
 * folded into the single entry point a profile consumer needs at minimal
 * faithful scope. Originals (packages/apps/Bluetooth,
 * src/com/android/bluetooth/opp/):
 *   - BluetoothOppManager — the singleton entry points (getInstance /
 *     isEnabled / enableBluetooth / disableBluetooth; saveSendingFileInfo's
 *     file-metadata half became BluetoothOppSendFileInfo here),
 *   - BluetoothOppTransfer.SocketConnectThread — the insecure RFCOMM socket
 *     to OBEX_OBJECT_PUSH (0x1105); the SDP OPUSH channel lookup rides
 *     BluetoothSocket::connect() (the same radio path the AOSP connect
 *     thread ends at — bluetoothd is not in the data plane, so BluezClient
 *     plays no part in the transfer),
 *   - BluetoothOppObexClientSession.ClientThread — the OBEX client
 *     protocol: CONNECT with the COUNT header, the chunked PUT
 *     (NAME/TYPE/LENGTH headers, first-packet remote-accept check,
 *     per-packet remote-abort check, the AOSP status mapping), DISCONNECT,
 *     session/transport close.
 *
 * Supported: one blocking sendFile(device, filePath, listener) per call —
 * the caller that wants asynchrony runs it on a worker thread (AOSP ran
 * the same protocol on ClientThread; the thread itself is not ported).
 * Status reporting follows the BluetoothShare.* values the original wrote
 * into its ContentProvider; the listener carries the progress
 * (CURRENT_BYTES analog) and the final status (the
 * MSG_SESSION_COMPLETE / MSG_SESSION_ERROR analogs).
 *
 * Still missing (deferred, matching the AOSP app pieces they replace):
 *   - the receive side (BluetoothOppObexServerSession + the UI confirm
 *     activity) and its ServerSession wiring,
 *   - batching (BluetoothOppBatch / multiple shares over one session — the
 *     CONNECT COUNT header is already sent with the share count),
 *   - the MSG_CONNECT_TIMEOUT watchdog (a 50 s timer closing the socket
 *     when the remote stalls mid-PUT; needs a timer thread) and stop()'s
 *     cross-thread interruption (mInterrupted stays false here),
 *   - the socket-level retry on the read-after-unpair link-key error
 *     (SOCKET_ERROR_RETRY + 1500 ms delay),
 *   - the transfer database/notifications (BluetoothShare provider,
 *     BluetoothOppNotification) — the listener stands in for both.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OPP_H__
#define __CDROID_BLUETOOTH_OPP_H__

#include <cstdint>
#include <fstream>
#include <memory>
#include <string>

#include <bluetoothdevice.h>
#include <core/callbackbase.h>
#include <obex/headerset.h>
#include <obex/obextransport.h>

namespace cdroid {

class BluetoothAdapter;
class BluetoothSocket;
class ClientSession;

/**
 * Port of com.android.bluetooth.BluetoothObexTransport: the generic
 * ObexTransport over a connected BluetoothSocket, RFCOMM flavor (the
 * L2CAP branch of the original — per-socket max sizes and SRM — is what
 * an OPP-over-ERTM/L2CAP sender would use; this port has RFCOMM sockets
 * only). The socket is borrowed, as in Java: the OPP layer that created
 * it deletes it after close().
 */
class BluetoothObexTransport : public ObexTransport {
public:
    /* Will default at the maximum packet length. */
    static constexpr int PACKET_SIZE_UNSPECIFIED = -1;

    explicit BluetoothObexTransport(BluetoothSocket& socket);

    /* close() releases the stream adapters opened below. */
    ~BluetoothObexTransport() override;

    BluetoothObexTransport(const BluetoothObexTransport&) = delete;
    BluetoothObexTransport& operator=(const BluetoothObexTransport&) = delete;

    /* No-ops on the AOSP original too (the socket is already connected). */
    void create() override;
    void listen() override;
    void connect() override;
    void disconnect() override;

    /* Closes the underlying socket and frees the stream adapters. */
    void close() override;

    /* The socket's streams adapted to the obex java.io shapes; they
     * belong to this transport (released by close()). */
    InputStream* openInputStream() override;
    OutputStream* openOutputStream() override;
    DataInputStream* openDataInputStream() override;
    DataOutputStream* openDataOutputStream() override;

    /* PACKET_SIZE_UNSPECIFIED: RFCOMM sockets report no SDU limits (only
     * the L2CAP flavor of the original asked the socket). */
    int getMaxTransmitPacketSize() const override;
    int getMaxReceivePacketSize() const override;

    /* SRM is an L2CAP-only feature on the original; RFCOMM says false. */
    bool isSrmSupported() const override;

    /* The remote's address, or the empty string when the socket is gone
     * (Java returned null). */
    std::string getRemoteAddress() const;

private:
    /* The borrowed socket, as in Java (a reference member kept as the
     * ctor's). */
    BluetoothSocket& mSocket;

    /* Lazily created adapters over the socket's own streams (which stay
     * the socket's — closing here never frees those). */
    InputStream* mIn = nullptr;
    OutputStream* mOut = nullptr;
};

/**
 * Port of com.android.bluetooth.opp.BluetoothOppSendFileInfo: the
 * metadata of a single outbound file (the media-file flavor; the vCard
 * string flavor of the original is not used by OPP and not ported).
 * Move-only: the opened file stream is owned (Java shared the
 * FileInputStream reference and relied on GC —
 * BluetoothOppUtility.closeSendFileInfo is the reset() in the send
 * path's finally). The original's reusable package-private
 * SEND_FILE_INFO_ERROR is the (empty name, STATUS_FILE_ERROR)
 * construction, built inline at the error returns.
 *
 * generateFileInfo() is the "file"-scheme branch of the original (the
 * "content"-scheme branch needs the ContentProvider, which is deferred):
 * the name is the last path segment, the length comes from stat, and a
 * length of 0 / an unstat-able path yields the error info (Java null
 * fileName + STATUS_FILE_ERROR). A length over 0xFFFFFFFF throws
 * std::invalid_argument exactly where the original throws
 * IllegalArgumentException (the OBEX Length header cannot carry it).
 */
class BluetoothOppSendFileInfo {
public:
    /* readable media file name; empty = Java null. */
    std::string mFileName;

    /* media file mimetype; empty = Java null (no TYPE header sent). */
    std::string mMimetype;

    /* file length in bytes. */
    int64_t mLength = 0;

    /* the BluetoothShare.STATUS_* of the validation; 0 = success (the
     * original constructs successful infos with status 0). */
    int mStatus = 0;

    /* media file input stream (the original's FileInputStream; null on
     * the error infos). */
    std::unique_ptr<std::ifstream> mInputStream;

    BluetoothOppSendFileInfo() = default;
    BluetoothOppSendFileInfo(const std::string& fileName, const std::string& type,
                             int64_t length, int status);

    BluetoothOppSendFileInfo(const BluetoothOppSendFileInfo&) = delete;
    BluetoothOppSendFileInfo& operator=(const BluetoothOppSendFileInfo&) = delete;
    BluetoothOppSendFileInfo(BluetoothOppSendFileInfo&&) = default;
    BluetoothOppSendFileInfo& operator=(BluetoothOppSendFileInfo&&) = default;

    /* The "file"-scheme branch of BluetoothOppSendFileInfo
     * .generateFileInfo(): validates the path and takes the metadata.
     * mimeType is the caller-declared type (the intent type in the
     * original); when empty, guessMimeType() stands in for the
     * android.webkit.MimeTypeMap lookup the receive side makes.
     * @throws std::invalid_argument when the file exceeds the 4 GB OBEX
     *         Length header limit (IllegalArgumentException in Java) */
    static BluetoothOppSendFileInfo generateFileInfo(const std::string& filePath,
                                                     const std::string& mimeType = "");

    /* Extension -> mimetype for the common types, the subset of
     * android.webkit.MimeTypeMap the profile needs (the full map arrives
     * with the receive side); unknown extensions map to
     * "application/octet-stream". */
    static std::string guessMimeType(const std::string& fileName);
};

/**
 * Port of the android.bluetooth.opp Object Push sender — the entry
 * points shaped like BluetoothOppManager, the transfer protocol of
 * BluetoothOppTransfer + BluetoothOppObexClientSession. Singleton, like
 * the original manager.
 */
class BluetoothOpp {
public:
    /* --- listener (CallbackBase progress/result) -------------------------
     * Stands in for the ContentProvider row updates + the session-complete
     * handler messages of the original app. Copyable; unset slots are
     * no-ops. */

    struct Listener {
        /* Transfer progress: bytes pushed so far and the total length
         * (BluetoothShare.CURRENT_BYTES updates; fired after the remote
         * accepts the first packet, then on each whole percent — or at
         * least once per NFC_ALIVE_CHECK_MS, the keep-the-NFC-handover
         * alive period of the original). */
        CallbackBase<void, int64_t, int64_t> onProgress;

        /* The final status of the transfer, one of the STATUS_ constants
         * below (the MSG_SESSION_COMPLETE / MSG_SESSION_ERROR analog);
         * fired exactly once per sendFile() call. */
        CallbackBase<void, int> onResult;
    };

    /* --- transfer status (android.provider.BluetoothShare, verbatim) --- */

    /* Transfer has completed without error. */
    static constexpr int STATUS_SUCCESS = 200;
    /* Transfer has completed with FORBIDDEN/NOT_ACCEPTABLE replies. */
    static constexpr int STATUS_FORBIDDEN = 403;
    /* Transfer has completed with an UNSUPPORTED_TYPE reply. */
    static constexpr int STATUS_NOT_ACCEPTABLE = 406;
    /* Transfer was canceled. */
    static constexpr int STATUS_CANCELED = 490;
    /* Transfer has encountered an unknown error (e.g. the radio is off —
     * the original's markBatchFailed for a disabled adapter). */
    static constexpr int STATUS_UNKNOWN_ERROR = 491;
    /* The file could not be opened / its length could not be determined. */
    static constexpr int STATUS_FILE_ERROR = 492;
    /* The OBEX reply could not be classified (the original's catch-all
     * for non-OK final response codes). */
    static constexpr int STATUS_UNHANDLED_OBEX_CODE = 495;
    /* An error occurred at the OBEX level (header/put/IO exceptions). */
    static constexpr int STATUS_OBEX_DATA_ERROR = 496;
    /* The transport could not be established (SDP/RFCOMM/OBEX CONNECT). */
    static constexpr int STATUS_CONNECTION_ERROR = 497;

    /* Minimum period between progress callbacks once the percent stops
     * moving (Constants.NFC_ALIVE_CHECK_MS: notify NFC the transfer is
     * still alive). */
    static constexpr int NFC_ALIVE_CHECK_MS = 10000;

    /* Get the BluetoothOpp instance (BluetoothOppManager.getInstance). */
    static BluetoothOpp& getInstance();

    /* Get the current status of Bluetooth hardware. */
    bool isEnabled();
    /* Enable Bluetooth hardware. */
    void enableBluetooth();
    /* Disable Bluetooth hardware. */
    void disableBluetooth();

    /**
     * Push one file to the remote's Object Push service. Blocking: the
     * SDP OPUSH channel lookup, the RFCOMM connect, the OBEX CONNECT /
     * chunked PUT / DISCONNECT all run on the calling thread (the AOSP
     * app runs the identical sequence on its ClientThread). The listener
     * fires on this thread.
     * @param device the remote to push to
     * @param filePath the local file to send (the "file"-scheme URI of
     *        the original)
     * @param listener progress/result callbacks (may be default: unset
     *        slots are no-ops)
     * @param mimeType the caller-declared type (the intent type in the
     *        original); empty = guess from the file extension
     * @return the final BluetoothShare status (also delivered to
     *         listener.onResult)
     * @throws std::invalid_argument when the file exceeds the OBEX Length
     *         header limit (IllegalArgumentException in Java)
     */
    int sendFile(const BluetoothDevice& device, const std::string& filePath,
                 const Listener& listener, const std::string& mimeType = "");

    /**
     * Port of BluetoothOppObexClientSession.applyRemoteDeviceQuirks: the
     * Polaroid Pogo (addresses starting 00:04:48) rejects filenames with
     * more than one '.', so every '.' but the last is renamed to '_'.
     * @param request the PUT request headers (renamed NAME is written
     *        back here)
     * @param address the remote address; nullptr returns immediately
     *        (the original's null check)
     * @param filename the name being sent, for the quirk match
     */
    static void applyRemoteDeviceQuirks(HeaderSet& request, const std::string* address,
                                        const std::string& filename);

private:
    BluetoothOpp() = default;

    /* BluetoothOppObexClientSession.ClientThread.sendFile(): the chunked
     * PUT and its status mapping over an OBEX-connected session. Takes
     * the info by reference: the file stream is consumed and released
     * here (closeSendFileInfo runs in the send path's finally); the
     * listener by mutable reference (CallbackBase::operator() is
     * non-const, like the handler messages it stands in for). */
    int sendFileInfo(ClientSession& session, BluetoothOppSendFileInfo& fileInfo,
                     const std::string& destination, Listener& listener);
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OPP_H__ */
