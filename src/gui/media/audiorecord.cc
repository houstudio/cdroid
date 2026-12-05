/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <media/audiorecord.h>
/* RtAudio's API split across majors, named once so the guards below read as
 * intent instead of a bare magic number:
 *   4.x / 5.x : stream calls throw RtAudioError; openStream takes a trailing
 *               RtAudioErrorCallback argument (and there is no
 *               RtAudioErrorType). The legacy form below is that shape.
 *   6.x       : every stream call returns RtAudioErrorType instead of throwing,
 *               openStream's error callback is gone (setErrorCallback() owns it),
 *               startStream()/stopStream() report errors by return value.
 * Note: a 5.x build that carries the 6.x error-code API would need the
 * threshold moved to >=5; the vcpkg triplet here is 6.0.1. */
#if defined(RTAUDIO_VERSION_MAJOR) && (RTAUDIO_VERSION_MAJOR >= 6)
#define CDROID_RTAUDIO_ERROR_CODE_API 1
#else
#define CDROID_RTAUDIO_ERROR_CODE_API 0
#endif
#include <cstring>

namespace cdroid {

AudioRecord::AudioRecord(AudioSource source,
                         unsigned int sampleRate,
                         ChannelConfig channelConfig,
                         AudioFormat audioFormat,
                         unsigned int bufferFrames)
    : mSampleRate(sampleRate),
      mChannelConfig(channelConfig),
      mAudioFormat(audioFormat),
      mBufferFrames(bufferFrames),
      mIsRecording(false),
      mStopFlag(false)
{
    mInputParams.deviceId = mRtAudio.getDefaultInputDevice();
    mInputParams.nChannels = static_cast<unsigned int>(channelConfig);
    mInputParams.firstChannel = 0;

    unsigned int bytesPerSample = (audioFormat == PCM_16BIT) ? 2 : 1;
    mBuffer.resize(bufferFrames * mInputParams.nChannels * bytesPerSample);
}

AudioRecord::~AudioRecord() {
    stop();
    release();
}

bool AudioRecord::start() {
    if (mIsRecording) return true;
    mStopFlag = false;
    {   // never hand a restarted stream the previous take's samples
        std::lock_guard<std::mutex> lock(mMutex);
        mBuffer.clear();
    }

    RtAudioFormat fmt = (mAudioFormat == PCM_16BIT) ? RTAUDIO_SINT16 : RTAUDIO_SINT8;

    try {
#if CDROID_RTAUDIO_ERROR_CODE_API
        // The v6 call used to pass a DEFAULT-CONSTRUCTED StreamParameters
        // (deviceId/nChannels 0) instead of mInputParams, and ignored the
        // returned error — the stream never opened yet isRecording() said it
        // did, so read() waited forever.
        RtAudioErrorType err = mRtAudio.openStream(nullptr,&mInputParams, fmt,
                mSampleRate, &mBufferFrames, &AudioRecord::rtAudioCallback, this);
        if (err != RTAUDIO_NO_ERROR) {
            LOGE("AudioRecord: openStream failed: %d", (int)err);
            mIsRecording = false;
            return false;
        }
#else
        mRtAudio.openStream(
            nullptr, // output
            &mInputParams,
            fmt,
            mSampleRate,
            &mBufferFrames,
            &AudioRecord::rtAudioCallback,
            this
        );
        if (!mRtAudio.isStreamOpen()) { mIsRecording = false; return false; }
#endif
        mIsRecording = true;
#if CDROID_RTAUDIO_ERROR_CODE_API
        const RtAudioErrorType startError = mRtAudio.startStream();
        if (startError != RTAUDIO_NO_ERROR) {
            LOGE("AudioRecord: startStream failed: %d", (int)startError);
            mRtAudio.closeStream();
            mIsRecording = false;
            return false;
        }
#else
        mRtAudio.startStream();   // legacy API: throws on failure (caught below)
#endif
    } catch (...) {
        mIsRecording = false;
        return false;
    }
    return true;
}

void AudioRecord::stop() {
    mStopFlag = true;
    if (mIsRecording) {
        try {
            mRtAudio.stopStream();
        } catch (...) {}
        mIsRecording = false;
    }
    mCondVar.notify_all();
}

void AudioRecord::release() {
    if (mRtAudio.isStreamOpen()) {
        try {
            mRtAudio.closeStream();
        } catch (...) {}
    }
}

size_t AudioRecord::read(void* buffer, size_t frames) {
    std::unique_lock<std::mutex> lock(mMutex);
    size_t bytesPerFrame = (mAudioFormat == PCM_16BIT ? 2 : 1) * mChannelConfig;
    size_t bytesToRead = frames * bytesPerFrame;
    while (mIsRecording && mBuffer.size() < bytesToRead) {
        mCondVar.wait(lock);
        if (mStopFlag) return 0;
    }
    size_t copyBytes = std::min(bytesToRead, mBuffer.size());
    std::memcpy(buffer, mBuffer.data(), copyBytes);
    mBuffer.erase(mBuffer.begin(), mBuffer.begin() + copyBytes);
    return copyBytes / bytesPerFrame;
}

void AudioRecord::setRecordCallback(RecordCallback cb) {
    mCallback = cb;
}

bool AudioRecord::isRecording() const {
    return mIsRecording;
}

int AudioRecord::rtAudioCallback(void* outputBuffer, void* inputBuffer,
                                unsigned int nFrames, double /*streamTime*/,
                                RtAudioStreamStatus /*status*/, void* userData) {
    AudioRecord* self = static_cast<AudioRecord*>(userData);
    if (!self->mIsRecording || self->mStopFlag) return 1;
    size_t bytesPerFrame = (self->mAudioFormat == PCM_16BIT ? 2 : 1) * self->mChannelConfig;
    size_t bytes = nFrames * bytesPerFrame;

    if (self->mCallback) {
        self->mCallback(inputBuffer, nFrames);
    } else {
        std::lock_guard<std::mutex> lock(self->mMutex);
        const char* in = static_cast<const char*>(inputBuffer);
        // Bounded backlog: a consumer that stops reading used to grow mBuffer
        // without limit. Keep at most 8 callback bursts, dropping the oldest.
        const size_t maxBytes = (size_t)self->mBufferFrames * bytesPerFrame * 8;
        if (self->mBuffer.size() + bytes > maxBytes) {
            const size_t drop = self->mBuffer.size() + bytes - maxBytes;
            const size_t dropAligned = (drop < self->mBuffer.size()) ? drop : self->mBuffer.size();
            self->mBuffer.erase(self->mBuffer.begin(), self->mBuffer.begin() + dropAligned);
        }
        self->mBuffer.insert(self->mBuffer.end(), in, in + bytes);
        self->mCondVar.notify_one();
    }
    return 0;
}

} // namespace cdroid
