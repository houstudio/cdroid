/**
 * The in-process loopback ObexTransport (see pipetransport.h for the
 * contract): one socketpair(2), one transport per end, fd-backed
 * streams with the BluetoothInputStream / BluetoothOutputStream
 * semantics the OBEX sessions expect.
 */
#include <obex/pipetransport.h>

#include <cerrno>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace cdroid {

namespace {

/* Close helper shared by the transport and its streams: closes this
 * end's socket exactly once (the fd slot flips to -1 first), returning
 * 0 or -errno. */
int closePipeFd(int* fd) {
    const int f = *fd;
    if (f < 0) {
        return 0;
    }
    *fd = -1;
    return ::close(f) == 0 ? 0 : -errno;
}

/* The java.io InputStream surface over this end's socket: read() reads
 * one byte (0..255, -1 at end of stream — the peer closed its end and
 * the buffer drained), the bulk read returns whatever a single read
 * produced (a partial count is legal), available() is the readable byte
 * count (FIONREAD — what AOSP's BluetoothSocket.available() reports),
 * close() closes the socket. IOException -> std::runtime_error carrying
 * the errno. */
class PipeInputStreamAdapter : public InputStream {
public:
    explicit PipeInputStreamAdapter(int* fd) : mFd(fd) {}

    int read() override {
        uint8_t b;
        const int rc = readFd((char*)&b, 1);
        if (rc == 1) {
            return b & 0xff;
        }
        if (rc == 0) {
            return -1;   /* end of stream */
        }
        throw std::runtime_error("PipeTransport read failed, errno: "
                + std::to_string(-rc));
    }

    int read(std::vector<uint8_t>& b, int offset, int length) override {
        if (offset < 0 || length < 0 || length > (int)b.size() - offset) {
            /* Java ArrayIndexOutOfBoundsException */
            throw std::out_of_range("invalid offset or length");
        }
        if (length == 0) {
            return 0;
        }
        const int rc = readFd((char*)b.data() + offset, length);
        if (rc == 0) {
            return -1;   /* end of stream */
        }
        if (rc < 0) {
            throw std::runtime_error("PipeTransport read failed, errno: "
                    + std::to_string(-rc));
        }
        return rc;
    }

    int available() override {
        const int fd = *mFd;
        if (fd < 0) {
            throw std::runtime_error("PipeTransport available failed,"
                    " socket closed");
        }
        int count = 0;
        if (ioctl(fd, FIONREAD, &count) < 0) {
            throw std::runtime_error("PipeTransport available failed,"
                    " errno: " + std::to_string(errno));
        }
        return count;
    }

    void close() override {
        closePipeFd(mFd);
    }

private:
    int readFd(char* buffer, int len) {
        const int fd = *mFd;
        if (fd < 0) {
            return -EBADF;
        }
        const ssize_t rc = ::read(fd, buffer, (size_t)len);
        return rc >= 0 ? (int)rc : -errno;
    }

    int* mFd;
};

/* The java.io OutputStream surface over this end's socket: write(int)
 * writes the eight low-order bits, the bulk write loops the fd until
 * every byte is out (the java.io contract — a reported partial write
 * would corrupt the OBEX framing), flush() is a no-op (unbuffered),
 * close() closes the socket. */
class PipeOutputStreamAdapter : public OutputStream {
public:
    explicit PipeOutputStreamAdapter(int* fd) : mFd(fd) {}

    void write(int b) override {
        const char c = (char)b;
        writeAll(&c, 1);
    }

    void write(const std::vector<uint8_t>& b, int offset, int count) override {
        if ((offset | count) < 0 || count > (int)b.size() - offset) {
            /* Java IndexOutOfBoundsException */
            throw std::out_of_range("invalid offset or length");
        }
        if (count == 0) {
            return;
        }
        writeAll((const char*)b.data() + offset, count);
    }

    void flush() override {
        /* the socket stream is unbuffered */
    }

    void close() override {
        closePipeFd(mFd);
    }

private:
    void writeAll(const char* buffer, int count) {
        int written = 0;
        while (written < count) {
            const int fd = *mFd;
            if (fd < 0) {
                throw std::runtime_error("PipeTransport write failed,"
                        " errno: " + std::to_string(EBADF));
            }
            /* MSG_NOSIGNAL: EPIPE returns as errno (Java IOException
             * semantics) instead of SIGPIPE killing the process — the same
             * guard the RFCOMM transport carries. */
            const ssize_t rc = ::send(fd, buffer + written,
                                      (size_t)(count - written), MSG_NOSIGNAL);
            if (rc < 0) {
                throw std::runtime_error("PipeTransport write failed,"
                        " errno: " + std::to_string(errno));
            }
            if (rc == 0) {
                throw std::runtime_error("PipeTransport write wrote zero"
                        " bytes");
            }
            written += (int)rc;
        }
    }

    int* mFd;
};

} // namespace

std::pair<PipeTransport*, PipeTransport*> PipeTransport::createPair() {
    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, fds) != 0) {
        throw std::runtime_error("PipeTransport socketpair failed, errno: "
                + std::to_string(errno));
    }
    return { new PipeTransport(fds[0]), new PipeTransport(fds[1]) };
}

PipeTransport::PipeTransport(int fd)
    : mFd(fd),
      mInputStream(nullptr),
      mOutputStream(nullptr),
      mDataInputStream(nullptr),
      mDataOutputStream(nullptr) {
}

PipeTransport::~PipeTransport() {
    delete mDataInputStream;
    delete mDataOutputStream;
    delete mInputStream;
    delete mOutputStream;
    /* the streams may already have closed the socket; never throws —
     * an exception must not escape a destructor */
    closePipeFd(&mFd);
}

void PipeTransport::close() {
    const int rc = closePipeFd(&mFd);
    if (rc != 0) {
        throw std::runtime_error("PipeTransport close failed, errno: "
                + std::to_string(-rc));
    }
}

InputStream* PipeTransport::openInputStream() {
    if (mInputStream == nullptr) {
        mInputStream = new PipeInputStreamAdapter(&mFd);
    }
    return mInputStream;
}

OutputStream* PipeTransport::openOutputStream() {
    if (mOutputStream == nullptr) {
        mOutputStream = new PipeOutputStreamAdapter(&mFd);
    }
    return mOutputStream;
}

DataInputStream* PipeTransport::openDataInputStream() {
    if (mDataInputStream == nullptr) {
        mDataInputStream = new DataInputStream(*openInputStream());
    }
    return mDataInputStream;
}

DataOutputStream* PipeTransport::openDataOutputStream() {
    if (mDataOutputStream == nullptr) {
        mDataOutputStream = new DataOutputStream(*openOutputStream());
    }
    return mDataOutputStream;
}

void PipeTransport::connect() {
    /* the ends are born connected */
}

void PipeTransport::create() {
    /* the ends are born connected */
}

void PipeTransport::disconnect() {
    /* the ends are born connected */
}

void PipeTransport::listen() {
    /* the ends are born connected */
}

int PipeTransport::getMaxTransmitPacketSize() const {
    return -1;
}

int PipeTransport::getMaxReceivePacketSize() const {
    return -1;
}

bool PipeTransport::isSrmSupported() const {
    return false;
}

} // namespace cdroid
