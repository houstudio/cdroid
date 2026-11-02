/**
 * Port of the android.bluetooth.opp Object Push sender — see the header
 * banner for the AOSP originals folded together here. Exceptions:
 * IOException -> std::runtime_error, IllegalArgumentException ->
 * std::invalid_argument, IndexOutOfBoundsException -> std::out_of_range
 * (the obex package's mapping).
 */
#include <bluetoothopp.h>

#include <sys/stat.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>

#include <bluetoothadapter.h>
#include <bluetoothsocket.h>
#include <bluetoothuuid.h>
#include <obex/clientsession.h>
#include <obex/operation.h>
#include <obex/responsecodes.h>

/* Module convention: fprintf-based logging (cdblue links no cdroid). */
#define LOGD(...) do { fprintf(stdout, "BluetoothOpp: " __VA_ARGS__); fprintf(stdout, "\n"); } while (0)

namespace cdroid {

namespace {

/* The errno-coded socket streams report failures as -errno; the obex
 * package speaks java.io, where the same failure is an IOException. */
std::string ioError(const char* what, int err) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%s error %d", what, err);
    return std::string(buf);
}

/* InputStream over the socket's stream: read() blocks per the java.io
 * contract, returns -1 at EOF and throws std::runtime_error where the
 * Java stream threw IOException. The bulk overload replaces the default
 * per-byte loop with one socket read (java.io's socket streams do the
 * same). available() keeps the InputStream default: the OBEX client
 * session never consults it (the server operation does — receive side,
 * deferred). */
class SocketObexInputStream : public InputStream {
public:
    explicit SocketObexInputStream(BluetoothSocket::InputStream& in) : mIn(in) {}

    int read() override {
        uint8_t b;
        const int n = mIn.read((char*)&b, 1);
        if (n == 0) return -1;   /* EOF */
        if (n < 0) throw std::runtime_error(ioError("read", -n));
        return b;
    }

    int read(std::vector<uint8_t>& b, int offset, int length) override {
        if (offset < 0 || length < 0 || length > (int)b.size() - offset) {
            throw std::out_of_range("index out of bound");
        }
        if (length == 0) return 0;
        const int n = mIn.read((char*)b.data() + offset, length);
        if (n == 0) return -1;   /* EOF */
        if (n < 0) throw std::runtime_error(ioError("read", -n));
        return n;
    }

    void close() override { /* the socket owns the fd (java.io flavor) */ }

private:
    BluetoothSocket::InputStream& mIn;
};

/* OutputStream over the socket's stream: write() blocks until all the
 * bytes are out (a blocking socket write in java.io does), throwing
 * std::runtime_error where Java threw IOException. */
class SocketObexOutputStream : public OutputStream {
public:
    explicit SocketObexOutputStream(BluetoothSocket::OutputStream& out) : mOut(out) {}

    void write(int b) override {
        const uint8_t byte = (uint8_t)b;
        writeAll(&byte, 1);
    }

    void write(const std::vector<uint8_t>& b, int offset, int count) override {
        if ((offset | count) < 0 || offset > (int)b.size() - count) {
            throw std::out_of_range("index out of bound");
        }
        writeAll(b.data() + offset, count);
    }

    void flush() override { /* the socket streams are unbuffered */ }

    void close() override { /* the socket owns the fd (java.io flavor) */ }

private:
    void writeAll(const uint8_t* p, int len) {
        while (len > 0) {
            const int n = mOut.write((const char*)p, len);
            if (n <= 0) throw std::runtime_error(ioError("write", n == 0 ? EIO : -n));
            p += n;
            len -= n;
        }
    }

    BluetoothSocket::OutputStream& mOut;
};

/* BluetoothOppObexClientSession.readFully(): reads up to size bytes,
 * stopping short only at end of file. */
int readFully(std::ifstream& is, std::vector<uint8_t>& buffer, int size) {
    int done = 0;
    while (done < size) {
        is.read((char*)buffer.data() + done, size - done);
        const int got = (int)is.gcount();
        if (got <= 0) {
            break;
        }
        done += got;
    }
    return done;
}

/* One read() call on the BufferedInputStream of the original: the byte
 * count, or -1 at end of file (the value the send loop then hands to
 * write(buffer, 0, -1), reproducing the original's
 * IndexOutOfBoundsException-on-truncated-file path). */
int readChunk(std::ifstream& is, std::vector<uint8_t>& buffer, int size) {
    is.read((char*)buffer.data(), size);
    const int got = (int)is.gcount();
    return got > 0 ? got : -1;
}

/* SystemClock.elapsedRealtime() analog: a monotonic millisecond clock. */
int64_t elapsedRealtime() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

/* ------------------------------------------------------------------ */
/* BluetoothObexTransport                                              */
/* ------------------------------------------------------------------ */

BluetoothObexTransport::BluetoothObexTransport(BluetoothSocket& socket)
    : mSocket(socket) {
}

BluetoothObexTransport::~BluetoothObexTransport() {
    close();
}

/* No-ops on the AOSP original too: the wrapped socket is created and
 * connected by the OPP layer before the transport exists. */
void BluetoothObexTransport::create() {
}

void BluetoothObexTransport::listen() {
}

void BluetoothObexTransport::connect() {
}

void BluetoothObexTransport::disconnect() {
}

void BluetoothObexTransport::close() {
    delete mIn;
    mIn = nullptr;
    delete mOut;
    mOut = nullptr;
    mSocket.close();
}

InputStream* BluetoothObexTransport::openInputStream() {
    if (mIn == nullptr) {
        mIn = new SocketObexInputStream(*mSocket.getInputStream());
    }
    return mIn;
}

OutputStream* BluetoothObexTransport::openOutputStream() {
    if (mOut == nullptr) {
        mOut = new SocketObexOutputStream(*mSocket.getOutputStream());
    }
    return mOut;
}

DataInputStream* BluetoothObexTransport::openDataInputStream() {
    return new DataInputStream(*openInputStream());
}

DataOutputStream* BluetoothObexTransport::openDataOutputStream() {
    return new DataOutputStream(*openOutputStream());
}

int BluetoothObexTransport::getMaxTransmitPacketSize() const {
    /* PACKET_SIZE_UNSPECIFIED: RFCOMM carries no SDU limit (only the
     * original's L2CAP flavor asked the socket). */
    return PACKET_SIZE_UNSPECIFIED;
}

int BluetoothObexTransport::getMaxReceivePacketSize() const {
    return PACKET_SIZE_UNSPECIFIED;
}

bool BluetoothObexTransport::isSrmSupported() const {
    /* SRM is an L2CAP-only feature on the original; RFCOMM says false. */
    return false;
}

std::string BluetoothObexTransport::getRemoteAddress() const {
    return mSocket.getRemoteDevice().getAddress();
}

/* ------------------------------------------------------------------ */
/* BluetoothOppSendFileInfo                                            */
/* ------------------------------------------------------------------ */

BluetoothOppSendFileInfo::BluetoothOppSendFileInfo(const std::string& fileName,
                                                   const std::string& type,
                                                   int64_t length, int status)
    : mFileName(fileName), mMimetype(type), mLength(length), mStatus(status) {
}

BluetoothOppSendFileInfo BluetoothOppSendFileInfo::generateFileInfo(
        const std::string& filePath, const std::string& mimeType) {
    /* The "file"-scheme branch of the original: fileName is the last
     * path segment (uri.getLastPathSegment()), length is File.length().
     * The "content"-scheme branch arrives with the ContentProvider
     * (receive side, deferred). */
    const size_t slash = filePath.find_last_of('/');
    const std::string fileName =
            (slash == std::string::npos) ? filePath : filePath.substr(slash + 1);

    struct stat st;
    if (stat(filePath.c_str(), &st) != 0) {
        LOGD("generateFileInfo: could not stat %s", filePath.c_str());
        return BluetoothOppSendFileInfo(std::string(), std::string(), 0,
                                        BluetoothOpp::STATUS_FILE_ERROR);
    }
    const int64_t length = (int64_t)st.st_size;
    if (length == 0) {
        /* "Could not determine size of file" */
        return BluetoothOppSendFileInfo(std::string(), std::string(), 0,
                                        BluetoothOpp::STATUS_FILE_ERROR);
    }
    if ((uint64_t)length > 0xffffffffULL) {
        /* "File of size N bytes can't be transferred" — the OBEX Length
         * header is 4 bytes. */
        throw std::invalid_argument("File of size " + std::to_string(length)
                                    + " bytes can't be transferred");
    }

    /* The original is handed the mimetype by the sending intent; with no
     * intent here, the extension lookup stands in. */
    const std::string type = !mimeType.empty() ? mimeType : guessMimeType(fileName);

    auto in = std::unique_ptr<std::ifstream>(
            new std::ifstream(filePath, std::ios::in | std::ios::binary));
    if (!in->is_open()) {
        /* openInputStream()'s FileNotFoundException */
        return BluetoothOppSendFileInfo(std::string(), std::string(), 0,
                                        BluetoothOpp::STATUS_FILE_ERROR);
    }

    BluetoothOppSendFileInfo info(fileName, type, length, 0);
    info.mInputStream = std::move(in);
    return info;
}

std::string BluetoothOppSendFileInfo::guessMimeType(const std::string& fileName) {
    /* The extension of the name, lower-cased. */
    std::string ext;
    const size_t dot = fileName.find_last_of('.');
    if (dot != std::string::npos && dot + 1 < fileName.size()) {
        ext = fileName.substr(dot + 1);
        for (char& c : ext) {
            c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
        }
    }

    /* Common types only — the subset of android.webkit.MimeTypeMap the
     * profile needs (the receive side will bring the full map). */
    if (ext == "txt") return "text/plain";
    if (ext == "html" || ext == "htm") return "text/html";
    if (ext == "xml") return "text/xml";
    if (ext == "css") return "text/css";
    if (ext == "csv") return "text/csv";
    if (ext == "vcf") return "text/x-vcard";
    if (ext == "vcs") return "text/x-vcalendar";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "png") return "image/png";
    if (ext == "gif") return "image/gif";
    if (ext == "bmp") return "image/bmp";
    if (ext == "webp") return "image/webp";
    if (ext == "heic") return "image/heic";
    if (ext == "svg") return "image/svg+xml";
    if (ext == "pdf") return "application/pdf";
    if (ext == "json") return "application/json";
    if (ext == "zip") return "application/zip";
    if (ext == "gz") return "application/gzip";
    if (ext == "doc") return "application/msword";
    if (ext == "xls") return "application/vnd.ms-excel";
    if (ext == "ppt") return "application/vnd.ms-powerpoint";
    if (ext == "docx") return "application/vnd.openxmlformats-officedocument"
                                 ".wordprocessingml.document";
    if (ext == "xlsx") return "application/vnd.openxmlformats-officedocument"
                                 ".spreadsheetml.sheet";
    if (ext == "pptx") return "application/vnd.openxmlformats-officedocument"
                                 ".presentationml.presentation";
    if (ext == "mp3") return "audio/mpeg";
    if (ext == "m4a") return "audio/mp4";
    if (ext == "aac") return "audio/aac";
    if (ext == "ogg") return "audio/ogg";
    if (ext == "wav") return "audio/x-wav";
    if (ext == "flac") return "audio/flac";
    if (ext == "amr") return "audio/amr";
    if (ext == "mid" || ext == "midi") return "audio/midi";
    if (ext == "mp4") return "video/mp4";
    if (ext == "3gp") return "video/3gpp";
    if (ext == "3g2") return "video/3gpp2";
    if (ext == "mkv") return "video/x-matroska";
    if (ext == "webm") return "video/webm";
    if (ext == "avi") return "video/x-msvideo";
    if (ext == "mov") return "video/quicktime";
    return "application/octet-stream";
}

/* ------------------------------------------------------------------ */
/* BluetoothOpp                                                        */
/* ------------------------------------------------------------------ */

BluetoothOpp& BluetoothOpp::getInstance() {
    /* BluetoothOppManager.getInstance(): process-wide singleton. */
    static BluetoothOpp sInstance;
    return sInstance;
}

bool BluetoothOpp::isEnabled() {
    return BluetoothAdapter::getDefaultAdapter().isEnabled();
}

void BluetoothOpp::enableBluetooth() {
    BluetoothAdapter::getDefaultAdapter().enable();
}

void BluetoothOpp::disableBluetooth() {
    BluetoothAdapter::getDefaultAdapter().disable();
}

int BluetoothOpp::sendFile(const BluetoothDevice& device, const std::string& filePath,
                           const Listener& listener, const std::string& mimeType) {
    /* A mutable copy for the invocations: CallbackBase::operator() is
     * non-const (the copy shares the caller's functor). */
    Listener callbacks = listener;

    /* BluetoothOppTransfer.start(): check Bluetooth enable status. */
    if (!isEnabled()) {
        LOGD("Can't start transfer when Bluetooth is disabled for %s",
             device.getAddress().c_str());
        callbacks.onResult(STATUS_UNKNOWN_ERROR);
        return STATUS_UNKNOWN_ERROR;
    }

    /* ClientThread.processShareInfo(): validate the file before any radio
     * work ("BluetoothOppSendFileInfo get invalid file" keeps the radio
     * untouched). */
    BluetoothOppSendFileInfo fileInfo =
            BluetoothOppSendFileInfo::generateFileInfo(filePath, mimeType);
    if (fileInfo.mFileName.empty() || fileInfo.mLength == 0) {
        callbacks.onResult(fileInfo.mStatus);
        return fileInfo.mStatus;
    }

    /* SocketConnectThread.connectRfcommSocket(): the insecure
     * service-record socket to OBEX_OBJECT_PUSH (0x1105); connect()
     * performs the SDP OPUSH channel lookup, exactly the AOSP contract
     * (no I/O in the factory, blocking lookup in connect). The deferred
     * pieces of the original's connect thread: the L2CAP flavor and the
     * 1500 ms link-key retry. */
    std::unique_ptr<BluetoothSocket> socket(
            device.createInsecureRfcommSocketToServiceRecord(
                    BluetoothUuid::OBEX_OBJECT_PUSH()));
    const int rc = socket->connect();
    if (rc != 0) {
        LOGD("Rfcomm socket connect error: %s", strerror(-rc));
        socket->close();
        callbacks.onResult(STATUS_CONNECTION_ERROR);
        return STATUS_CONNECTION_ERROR;
    }

    int status;
    {
        BluetoothObexTransport transport(*socket);

        /* ClientThread.connect(): create the session, then the OBEX
         * CONNECT carrying the COUNT header (one share in this batch). */
        std::unique_ptr<ClientSession> session;
        bool connected = false;
        try {
            session.reset(new ClientSession(transport));
            connected = true;
        } catch (const std::runtime_error&) {
            LOGD("OBEX session create error");
        }
        if (connected) {
            connected = false;
            HeaderSet hs;
            hs.setHeader(HeaderSet::COUNT, (int64_t)1);
            try {
                session->connect(&hs);
                LOGD("OBEX session created");
                connected = true;
            } catch (const std::runtime_error&) {
                LOGD("OBEX session connect error");
            }
        }

        /* ClientThread.doSend(): the real send, or the connection error
         * when CONNECT failed. */
        status = connected
                ? sendFileInfo(*session, fileInfo, device.getAddress(), callbacks)
                : STATUS_CONNECTION_ERROR;

        /* ClientThread.disconnect(): the OBEX DISCONNECT (reply ignored),
         * then the transport close. The original's follow-up mCs.close()
         * is dead code (mCs is nulled just above it); the session's
         * destruction here is the equivalent release — the transport
         * close below releases the streams and the socket either way. */
        try {
            if (session) {
                session->disconnect(nullptr);
                LOGD("OBEX session disconnected");
            }
        } catch (const std::runtime_error& e) {
            LOGD("OBEX session disconnect error: %s", e.what());
        }
        session.reset();
        try {
            transport.close();
        } catch (const std::runtime_error& e) {
            LOGD("mTransport.close error: %s", e.what());
        }
    }

    /* Message msg = MSG_SESSION_COMPLETE / MSG_SESSION_ERROR, sent once
     * the client thread is done. */
    callbacks.onResult(status);
    return status;
}

int BluetoothOpp::sendFileInfo(ClientSession& session,
                               BluetoothOppSendFileInfo& fileInfo,
                               const std::string& destination,
                               Listener& listener) {
    bool error = false;
    int responseCode = -1;
    int64_t position = 0;
    int status = STATUS_SUCCESS;
    HeaderSet request;
    Operation* putOperation = nullptr;
    OutputStream* outputStream = nullptr;
    InputStream* inputStream = nullptr;
    /* The one big try of the original: the header/put and open-stream
     * steps carry their own inner catches (which latch `error`), the
     * send loop is protected by the outer catch below. */
    try {
        try {
            /* Set header items: NAME / TYPE / LENGTH. A Java null value
             * removes the header — the mimetype is nullable when the
             * sending intent declared no type. */
            request.setHeader(HeaderSet::NAME, fileInfo.mFileName);
            if (fileInfo.mMimetype.empty()) {
                request.setHeader(HeaderSet::TYPE);
            } else {
                request.setHeader(HeaderSet::TYPE, fileInfo.mMimetype);
            }
            applyRemoteDeviceQuirks(request, &destination, fileInfo.mFileName);
            request.setHeader(HeaderSet::LENGTH, fileInfo.mLength);

            putOperation = session.put(&request);
        } catch (const std::invalid_argument& e) {
            /* IllegalArgumentException: error setting header items. */
            status = STATUS_OBEX_DATA_ERROR;
            LOGD("Error setting header items for request: %s", e.what());
            error = true;
        } catch (const std::runtime_error& e) {
            /* IOException: error when putting the HeaderSet. */
            status = STATUS_OBEX_DATA_ERROR;
            LOGD("Error when put HeaderSet: %s", e.what());
            error = true;
        }

        if (!error) {
            try {
                outputStream = putOperation->openOutputStream();
                inputStream = putOperation->openInputStream();
            } catch (const std::runtime_error& e) {
                status = STATUS_OBEX_DATA_ERROR;
                LOGD("Error when openOutputStream: %s", e.what());
                error = true;
            }
        }

        if (!error) {
            int readLength = 0;
            int64_t percent = 0;
            int64_t prevPercent = 0;
            bool okToProceed = false;
            int64_t prevTimestamp = elapsedRealtime();
            const int outputBufferSize = putOperation->getMaxPacketSize();
            std::vector<uint8_t> buffer((size_t)outputBufferSize);
            /* The BufferedInputStream(fileInputStream, 0x4000) of the
             * original; the file stream buffers on its own. */
            std::ifstream& a = *fileInfo.mInputStream;

            /* The original arms the 50 s MSG_CONNECT_TIMEOUT watchdog
             * around each remote wait and disarms it after; the timer
             * thread is deferred with the rest of the session handler. */
            if (position != fileInfo.mLength) {
                readLength = readFully(a, buffer, outputBufferSize);

                /* first packet will block here */
                outputStream->write(buffer, 0, readLength);

                position += readLength;

                if (position == fileInfo.mLength) {
                    /* if file length is smaller than buffer size, only
                     * one packet so block point is here */
                    outputStream->close();
                    outputStream = nullptr;
                }

                /* check remote accept or reject */
                responseCode = putOperation->getResponseCode();

                if (responseCode == ResponseCodes::OBEX_HTTP_CONTINUE
                        || responseCode == ResponseCodes::OBEX_HTTP_OK) {
                    okToProceed = true;
                    /* CURRENT_BYTES update of the original. */
                    listener.onProgress(position, fileInfo.mLength);
                } else {
                    LOGD("Remote reject, Response code is %d", responseCode);
                }
            }

            while (okToProceed && (position < fileInfo.mLength)) {
                readLength = readChunk(a, buffer, outputBufferSize);
                outputStream->write(buffer, 0, readLength);

                /* check remote abort */
                responseCode = putOperation->getResponseCode();
                if (responseCode != ResponseCodes::OBEX_HTTP_CONTINUE
                        && responseCode != ResponseCodes::OBEX_HTTP_OK) {
                    /* abort happens */
                    okToProceed = false;
                } else {
                    position += readLength;
                    /* Update the progress only on a whole percent change,
                     * or once per NFC_ALIVE_CHECK_MS to keep an NFC
                     * handover alive (CURRENT_BYTES updates of the
                     * original). */
                    percent = position * 100 / fileInfo.mLength;
                    const int64_t currentTime = elapsedRealtime();
                    if (percent > prevPercent
                            || currentTime - prevTimestamp > NFC_ALIVE_CHECK_MS) {
                        listener.onProgress(position, fileInfo.mLength);
                        prevPercent = percent;
                        prevTimestamp = currentTime;
                    }
                }
            }

            if (responseCode == ResponseCodes::OBEX_HTTP_FORBIDDEN
                    || responseCode == ResponseCodes::OBEX_HTTP_NOT_ACCEPTABLE) {
                LOGD("Remote reject file %s length %lld",
                     fileInfo.mFileName.c_str(), (long long)fileInfo.mLength);
                status = STATUS_FORBIDDEN;
            } else if (responseCode == ResponseCodes::OBEX_HTTP_UNSUPPORTED_TYPE) {
                LOGD("Remote reject file type %s", fileInfo.mMimetype.c_str());
                status = STATUS_NOT_ACCEPTABLE;
            } else if (position == fileInfo.mLength) {
                /* !mInterrupted is constant true here: stop()'s
                 * interruption is deferred (see the header banner). */
                LOGD("SendFile finished send out file %s length %lld",
                     fileInfo.mFileName.c_str(), (long long)fileInfo.mLength);
            } else {
                error = true;
                status = STATUS_CANCELED;
                putOperation->abort();
                LOGD("SendFile interrupted when send out file %s at %lld of %lld",
                     fileInfo.mFileName.c_str(), (long long)position,
                     (long long)fileInfo.mLength);
            }
        }
    } catch (const std::exception& e) {
        /* The original's IOException / NullPointerException /
         * IndexOutOfBoundsException catches all route to
         * handleSendException(): OBEX_DATA_ERROR. std::exception covers
         * the three mappings (runtime_error, out_of_range,
         * invalid_argument) and nothing else is thrown below. */
        LOGD("Error when sending file: %s", e.what());
        status = STATUS_OBEX_DATA_ERROR;
    }

    /* finally: close the output stream... */
    try {
        if (outputStream != nullptr) {
            outputStream->close();
        }
    } catch (const std::runtime_error& e) {
        LOGD("Error when closing output stream after send: %s", e.what());
    }

    /* ...close the input stream and remove the SendFileInfo from the map
     * (BluetoothOppUtility.closeSendFileInfo). */
    fileInfo.mInputStream.reset();

    try {
        if (!error) {
            responseCode = putOperation->getResponseCode();
            if (responseCode != -1) {
                if (responseCode != ResponseCodes::OBEX_HTTP_OK) {
                    LOGD("Response error code is %d", responseCode);
                    status = STATUS_UNHANDLED_OBEX_CODE;
                    if (responseCode == ResponseCodes::OBEX_HTTP_UNSUPPORTED_TYPE) {
                        status = STATUS_NOT_ACCEPTABLE;
                    }
                    if (responseCode == ResponseCodes::OBEX_HTTP_FORBIDDEN
                            || responseCode == ResponseCodes::OBEX_HTTP_NOT_ACCEPTABLE) {
                        status = STATUS_FORBIDDEN;
                    }
                }
            } else {
                /* responseCode is -1, which means connection error */
                status = STATUS_CONNECTION_ERROR;
            }
        }

        if (inputStream != nullptr) {
            inputStream->close();
        }
        if (putOperation != nullptr) {
            putOperation->close();
        }
    } catch (const std::runtime_error& e) {
        LOGD("Error when closing stream after send: %s", e.what());

        /* Socket has been closed due to the response timeout in the
         * framework; mark the transfer as failure when incomplete. */
        if (position != fileInfo.mLength) {
            status = STATUS_FORBIDDEN;
        }
    }

    /* The original relied on GC for the operation. */
    delete putOperation;
    return status;
}

void BluetoothOpp::applyRemoteDeviceQuirks(HeaderSet& request,
                                           const std::string* address,
                                           const std::string& filename) {
    if (address == nullptr) {
        return;
    }
    if (address->compare(0, 8, "00:04:48") == 0) {
        /* Poloroid Pogo: rejects filenames with more than one '.'.
         * Rename to '_': 'a.b.jpg' -> 'a_b.jpg'; 'abc.jpg' NOT CHANGED. */
        std::string name = filename;
        bool firstDot = true;
        bool modified = false;
        for (int i = (int)name.size() - 1; i >= 0; i--) {
            if (name[i] == '.') {
                if (!firstDot) {
                    modified = true;
                    name[i] = '_';
                }
                firstDot = false;
            }
        }

        if (modified) {
            request.setHeader(HeaderSet::NAME, name);
            LOGD("Sending file \"%s\" as \"%s\" to workaround Poloroid filename quirk",
                 filename.c_str(), name.c_str());
        }
    }
}

} // namespace cdroid
