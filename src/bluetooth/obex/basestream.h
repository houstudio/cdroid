#ifndef __CDROID_BLUETOOTH_OBEX_BASESTREAM_H__
#define __CDROID_BLUETOOTH_OBEX_BASESTREAM_H__

#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace cdroid {

/* ------------------------------------------------------------------ */
/* java.io minimals                                                    */
/* ------------------------------------------------------------------ */

/*
 * The javax.obex package is written against java.io's blocking byte
 * streams, which do not exist in cdblue. src/gui/core/iostreams.h is a
 * std::streambuf memory-reader family (no available()/write(int), wrong
 * error model) and cdblue deliberately does not link cdroid, so the
 * minimal java.io surface the obex package needs lives here, at the root
 * of the obex stream plumbing: every obex file that touches streams
 * includes this header, because BaseStream below is the parent contract
 * of PrivateInputStream/PrivateOutputStream and of the Operation classes.
 *
 * Supported: InputStream (read/available/close with the default array
 * read), OutputStream (write/flush/close with the default array write),
 * ByteArrayOutputStream (write/size/reset/toByteArray), DataInputStream
 * and DataOutputStream with faithful big-endian DataInput/DataOutput
 * primitives. Not implemented: readUTF/writeUTF and readLine (unused by
 * the obex package), skipBytes does loop per DataInput.
 *
 * Exceptions: IOException -> std::runtime_error; EOFException likewise;
 * Java's unchecked bounds exceptions (IndexOutOfBoundsException /
 * ArrayIndexOutOfBoundsException) -> std::out_of_range.
 */

/** Port of java.io.InputStream (the surface javax.obex uses). */
class InputStream {
public:
    virtual ~InputStream() = default;

    /* Reads the next byte of data, 0..255, or -1 when the end of the
     * stream is reached. Blocks until data is available. */
    virtual int read() = 0;

    /* Reads up to length bytes into b at offset; returns the count read
     * or -1 at end of stream. The default loops read() like java.io. */
    virtual int read(std::vector<uint8_t>& b, int offset, int length);

    /* Reads into the whole buffer. */
    virtual int read(std::vector<uint8_t>& b);

    /* Bytes readable without blocking; 0 by default. */
    virtual int available() { return 0; }

    /* Closes the stream; no-op by default. */
    virtual void close() {}
};

inline int InputStream::read(std::vector<uint8_t>& b, int offset, int length) {
    if (offset < 0 || length < 0 || length > (int)b.size() - offset) {
        throw std::out_of_range("index out of bound");
    }
    if (length == 0) {
        return 0;
    }

    int c = read();
    if (c == -1) {
        return -1;
    }
    b[offset] = (uint8_t)c;

    int i = 1;
    try {
        for (; i < length; i++) {
            c = read();
            if (c == -1) {
                break;
            }
            b[offset + i] = (uint8_t)c;
        }
    } catch (const std::runtime_error&) {
        /* java.io returns the partial count when a read fails mid-buffer */
    }
    return i;
}

inline int InputStream::read(std::vector<uint8_t>& b) {
    return read(b, 0, (int)b.size());
}

/** Port of java.io.OutputStream (the surface javax.obex uses). */
class OutputStream {
public:
    virtual ~OutputStream() = default;

    /* Writes one byte (the eight low-order bits of b). */
    virtual void write(int b) = 0;

    /* Writes count bytes of b starting at offset; the default loops
     * write(int) like java.io. */
    virtual void write(const std::vector<uint8_t>& b, int offset, int count);

    /* Writes the whole buffer. */
    virtual void write(const std::vector<uint8_t>& b);

    /* Flushes the stream; no-op by default. */
    virtual void flush() {}

    /* Closes the stream; no-op by default. */
    virtual void close() {}
};

inline void OutputStream::write(const std::vector<uint8_t>& b, int offset,
                                int count) {
    if ((offset | count) < 0 || offset > (int)b.size() - count) {
        throw std::out_of_range("index out of bound");
    }
    for (int i = 0; i < count; i++) {
        write(b[offset + i]);
    }
}

inline void OutputStream::write(const std::vector<uint8_t>& b) {
    write(b, 0, (int)b.size());
}

/** Port of java.io.ByteArrayOutputStream (a growable byte buffer). */
class ByteArrayOutputStream : public OutputStream {
public:
    ByteArrayOutputStream() = default;

    /* size is only an initial capacity hint. */
    explicit ByteArrayOutputStream(int size) {
        mBuf.reserve((size_t)(size > 0 ? size : 0));
    }

    /* java overloads; without the using-declaration C++ name-hiding would
     * make the single-buffer write(int)/write(vector) pair unreachable */
    using OutputStream::write;

    void write(int b) override {
        std::lock_guard<std::mutex> lock(mLock);
        mBuf.push_back((uint8_t)b);
    }

    void write(const std::vector<uint8_t>& b, int offset, int count) override {
        if ((offset | count) < 0 || offset > (int)b.size() - count) {
            throw std::out_of_range("index out of bound");
        }
        std::lock_guard<std::mutex> lock(mLock);
        mBuf.insert(mBuf.end(), b.begin() + offset, b.begin() + offset + count);
    }

    /* Bytes written so far. */
    int size() const {
        std::lock_guard<std::mutex> lock(mLock);
        return (int)mBuf.size();
    }

    /* Discards everything written so far (capacity is kept, as in Java). */
    void reset() {
        std::lock_guard<std::mutex> lock(mLock);
        mBuf.clear();
    }

    /* Returns a copy of everything written so far. */
    std::vector<uint8_t> toByteArray() const {
        std::lock_guard<std::mutex> lock(mLock);
        return mBuf;
    }

    /* close() is a no-op, as in java.io.ByteArrayOutputStream. */
    void close() override {}

private:
    mutable std::mutex mLock;
    std::vector<uint8_t> mBuf;
};

/** Port of java.io.DataInputStream: big-endian DataInput primitives over
 * a borrowed InputStream. The wrapper does not own the wrapped stream:
 * close() closes the wrapped stream (java.io FilterInputStream
 * semantics) but never deletes it. readUTF/readLine are not implemented
 * (unused by the obex package). */
class DataInputStream : public InputStream {
public:
    explicit DataInputStream(InputStream& in) : mIn(in) {}

    /* bring in the single-buffer read overloads (C++ name-hiding) */
    using InputStream::read;

    int read() override { return mIn.read(); }

    int read(std::vector<uint8_t>& b, int offset, int length) override {
        return mIn.read(b, offset, length);
    }

    int available() override { return mIn.available(); }

    void close() override { mIn.close(); }

    /* Reads exactly length bytes; throws (EOF) if the stream ends first. */
    void readFully(std::vector<uint8_t>& b, int offset, int length) {
        if (length < 0) {
            throw std::out_of_range("index out of bound");
        }
        int n = 0;
        while (n < length) {
            const int count = mIn.read(b, offset + n, length - n);
            if (count < 0) {
                throw std::runtime_error("EOF");
            }
            n += count;
        }
    }

    void readFully(std::vector<uint8_t>& b) { readFully(b, 0, (int)b.size()); }

    /* Skips exactly n bytes unless the stream ends first (DataInput). */
    int skipBytes(int n) {
        int skipped = 0;
        while (skipped < n && read() != -1) {
            skipped++;
        }
        return skipped;
    }

    bool readBoolean() {
        const int c = read();
        if (c < 0) {
            throw std::runtime_error("EOF");
        }
        return c != 0;
    }

    /* -128..127 (a sign-extended Java byte). */
    int readByte() {
        const int c = read();
        if (c < 0) {
            throw std::runtime_error("EOF");
        }
        return (int)(int8_t)c;
    }

    /* 0..255. */
    int readUnsignedByte() {
        const int c = read();
        if (c < 0) {
            throw std::runtime_error("EOF");
        }
        return c;
    }

    /* -32768..32767, big-endian. */
    int readShort() {
        return (int)(int16_t)readUnsignedShort();
    }

    /* 0..65535, big-endian. */
    int readUnsignedShort() {
        const int c1 = readUnsignedByte();
        const int c2 = readUnsignedByte();
        return (c1 << 8) | c2;
    }

    /* One UTF-16 code unit, big-endian. */
    char16_t readChar() {
        return (char16_t)readUnsignedShort();
    }

    /* Big-endian 32-bit. */
    int readInt() {
        const uint32_t v = ((uint32_t)readUnsignedByte() << 24)
                | ((uint32_t)readUnsignedByte() << 16)
                | ((uint32_t)readUnsignedByte() << 8)
                | (uint32_t)readUnsignedByte();
        return (int)v;
    }

    /* Big-endian 64-bit. */
    int64_t readLong() {
        const uint64_t hi = (uint32_t)readInt();
        const uint64_t lo = (uint32_t)readInt();
        return (int64_t)((hi << 32) | lo);
    }

private:
    InputStream& mIn;
};

/** Port of java.io.DataOutputStream: big-endian DataOutput primitives
 * over a borrowed OutputStream, counting bytes written (size()). The
 * wrapper does not own the wrapped stream: close()/flush() delegate to
 * it (java.io FilterOutputStream semantics) without deleting it.
 * writeUTF is not implemented (unused by the obex package). */
class DataOutputStream : public OutputStream {
public:
    explicit DataOutputStream(OutputStream& out) : mOut(out) {}

    /* bring in the single-buffer write overload (C++ name-hiding) */
    using OutputStream::write;

    void write(int b) override {
        mOut.write(b);
        incCount(1);
    }

    void write(const std::vector<uint8_t>& b, int offset, int count) override {
        if ((offset | count) < 0 || count > (int)b.size() - offset) {
            throw std::out_of_range("index out of bound");
        }
        mOut.write(b, offset, count);
        incCount(count);
    }

    void flush() override { mOut.flush(); }

    /* Bytes written so far. */
    int size() const { return mWritten; }

    void writeBoolean(bool v) { write(v ? 1 : 0); }

    /* The eight low-order bits of v. */
    void writeByte(int v) { write(v); }

    /* The sixteen low-order bits of v, big-endian. */
    void writeShort(int v) {
        write((v >> 8) & 0xFF);
        write(v & 0xFF);
    }

    /* One UTF-16 code unit (sixteen low-order bits of v), big-endian. */
    void writeChar(int v) { writeShort(v); }

    void writeInt(int v) {
        write((v >> 24) & 0xFF);
        write((v >> 16) & 0xFF);
        write((v >> 8) & 0xFF);
        write(v & 0xFF);
    }

    void writeLong(int64_t v) {
        writeInt((int)((uint64_t)v >> 32));
        writeInt((int)((uint64_t)v & 0xFFFFFFFF));
    }

private:
    /* java.io counts written bytes and rejects counter overflow. */
    void incCount(int n) {
        const int total = mWritten + n;
        if (total < 0) {
            throw std::out_of_range("Written counter overflow");
        }
        mWritten = total;
    }

    OutputStream& mOut;
    int mWritten = 0;
};

/* ------------------------------------------------------------------ */
/* BaseStream                                                          */
/* ------------------------------------------------------------------ */

/**
 * Port of javax.obex.BaseStream: the methods needed by a parent that
 * uses the PrivateInputStream and PrivateOutputStream objects defined in
 * this package. Implemented by the Operation classes (ClientOperation /
 * ServerOperation). IOException maps to std::runtime_error.
 */
class BaseStream {
public:
    virtual ~BaseStream() = default;

    /* Verifies that this object is still open; throws when closed. */
    virtual void ensureOpen() = 0;

    /* Verifies that additional information may be sent. In other words,
     * the operation is not done; throws when the operation completed. */
    virtual void ensureNotDone() = 0;

    /* Continues the operation since there is no data to read/write.
     * sendEmpty: true to send an empty packet when there is no data to
     * send; inStream: true when called from the input stream side.
     * Returns true if the operation was completed, false if no operation
     * took place. */
    virtual bool continueOperation(bool sendEmpty, bool inStream) = 0;

    /* Called when the output or input stream is closed. inStream: true
     * when the input stream closed, false when the output stream closed. */
    virtual void streamClosed(bool inStream) = 0;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_BASESTREAM_H__ */
