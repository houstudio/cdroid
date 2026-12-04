// SoundPool loader tests (src/gui/media). No audio device is required: these
// exercise the WAV chunk reader and the id/unload bookkeeping that used to be
// able to smash the stack (32-byte fmt buffer), grow memory without bound, and
// reuse a live sound id after unload().
#include <gtest/gtest.h>
#include <media/soundpool.h>
#include <fstream>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

using namespace cdroid;

namespace {

void put32(std::string& wav, uint32_t v) {
    wav.push_back((char)(v & 0xff));
    wav.push_back((char)((v >> 8) & 0xff));
    wav.push_back((char)((v >> 16) & 0xff));
    wav.push_back((char)((v >> 24) & 0xff));
}

void put16(std::string& wav, uint16_t v) {
    wav.push_back((char)(v & 0xff));
    wav.push_back((char)((v >> 8) & 0xff));
}

/* PCM mono 8 kHz 16-bit WAV. `fmtSize` is the declared fmt chunk length: 40
 * (WAVE_FORMAT_EXTENSIBLE shape) is the case the old 32-byte stack buffer
 * overran. */
std::string makeWav(uint32_t fmtSize, uint32_t frames) {
    std::string wav;
    wav += "RIFF";
    put32(wav, 4 + 8 + fmtSize + 8 + frames * 2 + (frames & 1));
    wav += "WAVE";
    wav += "fmt ";
    put32(wav, fmtSize);
    put16(wav, 1);          // PCM
    put16(wav, 1);          // mono
    put32(wav, 8000);       // sample rate
    put32(wav, 16000);      // byte rate
    put16(wav, 2);          // block align
    put16(wav, 16);         // bits per sample
    for (uint32_t i = 16; i < fmtSize; i++) wav.push_back((char)0);
    wav += "data";
    put32(wav, frames * 2);
    for (uint32_t i = 0; i < frames; i++) put16(wav, (uint16_t)(i * 7));
    return wav;
}

/* A chunk header that claims 0xFFFFFFF0 bytes: the reader must refuse it
 * instead of resizing the sound buffer (or seeking 4 GiB). */
std::string makeWavWithHugeDataChunk() {
    std::string wav;
    wav += "RIFF";
    put32(wav, 36 + 8 + 0x10);
    wav += "WAVE";
    wav += "fmt ";
    put32(wav, 16);
    put16(wav, 1);
    put16(wav, 1);
    put32(wav, 8000);
    put32(wav, 16000);
    put16(wav, 2);
    put16(wav, 16);
    wav += "data";
    put32(wav, 0xFFFFFFF0u);
    wav.append(16, (char)0);
    return wav;
}

std::string writeTemp(const std::string& bytes, const char* tag) {
    const std::string path = std::string("/tmp/cdroid_media_") + tag + "_"
            + std::to_string((long)getpid()) + ".wav";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), (std::streamsize)bytes.size());
    out.close();
    return path;
}

}  // namespace

TEST(MediaSoundPool, LoadsWavWithFortyByteFmtChunk) {
    const std::string path = writeTemp(makeWav(40, 64), "widefmt");
    SoundPool pool(4, 0, 0);
    const int id = pool.load(path, 0);
    EXPECT_GT(id, 0);
    if (id > 0) EXPECT_TRUE(pool.unload(id));
    remove(path.c_str());
}

TEST(MediaSoundPool, RejectsHugeChunkSize) {
    const std::string path = writeTemp(makeWavWithHugeDataChunk(), "huge");
    SoundPool pool(4, 0, 0);
    EXPECT_EQ(0, pool.load(path, 0));
    remove(path.c_str());
}

TEST(MediaSoundPool, SoundIdsAreNeverReused) {
    const std::string a = writeTemp(makeWav(16, 32), "a");
    const std::string b = writeTemp(makeWav(16, 32), "b");
    const std::string c = writeTemp(makeWav(16, 32), "c");
    SoundPool pool(4, 0, 0);
    const int idA = pool.load(a, 0);
    const int idB = pool.load(b, 0);
    ASSERT_GT(idA, 0);
    ASSERT_GT(idB, 0);
    ASSERT_TRUE(pool.unload(idA));      // free the first id
    const int idC = pool.load(c, 0);
    EXPECT_GT(idC, 0);
    EXPECT_NE(idC, idA);                // the old size+1 scheme handed idA back
    EXPECT_NE(idC, idB);
    remove(a.c_str());
    remove(b.c_str());
    remove(c.c_str());
}
