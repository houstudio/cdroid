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
#include <media/soundpool.h>
#include <core/context.h>
#include <core/iostreams.h>   // AssetInputStream
#include <porting/cdlog.h>
#include <iostream>
#include <fstream>
#include <cstring>
#include <sstream>
#include <rtaudio/RtAudio.h>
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
#include <unistd.h>
#include <algorithm>
#include <cstdint>
#include <core/systemclock.h>

namespace cdroid{

#if ENABLE(AUDIO)
namespace {
/* Host-global output-device gate (leak case 8, sound family): every
   getDefaultOutputDevice()/getDeviceInfo() pass makes RtApiAlsa re-probe
   all ALSA devices and libasound retains ~10KB of config-parse residue
   per pass, never freed. SoundPool channels are torn down after each
   burst (stop() at playingSounds==0 removes the channel), so a per-channel
   probe cache cannot help — the gate must outlive channels. Device
   presence is a host property, so one process-wide gate serves every pool.
   Headless hosts (probe returns id 0) escalate 60s -> 5min -> 30min ->
   process lifetime; a device that probes but fails to open (busy/rate)
   keeps the gentle one-minute latch, and any successful open clears the
   ladder (Tier-2 verdict: latch-clears-on-success). */
struct OutputGate {
    int64_t noOutputUntilMs = 0;
    int strikes = 0;              // consecutive "probe found no device" misses
    int deviceId = -1;            // -1 = unprobed / invalidated, 0 = never valid
    unsigned int outputChannels = 0;
    std::string name;
};
OutputGate gOutput;

bool latchedNoOutput() {
    return gOutput.noOutputUntilMs != 0
            && SystemClock::elapsedRealtime() < gOutput.noOutputUntilMs;
}
}
#endif

struct SoundPool::Channel{
    SoundPool*pool;
    std::shared_ptr<RtAudio>audio;
    int deviceId;
    int format;
    int channels;
    int channelKey;
    int playingSounds;
    /* Per-channel mix scratch, reused across frames. The audio callback used to
     * allocate two vectors PER FRAME (1024 allocations per 512-frame buffer, on
     * the audio thread and under the pool lock). */
    std::vector<int64_t> mixInt;
    std::vector<float> mixFloat;
};

struct SoundPool::Sound{
    std::vector<char> data;
    int32_t format;
    int32_t channels;
    int32_t sampleRate;
    int32_t byteRate;
    int16_t blockAlign;
    int16_t bitsPerSample;
    int playingSounds;
};

struct SoundPool::Stream{
    int32_t soundId;
    int32_t priority;
    uint32_t position;
    float leftVolume;
    float rightVolume;
    float rate;
    int loop;
    bool playing;
    /* Paused is NOT "not playing": the callback reaps ended streams, and it used
     * to reap paused ones too (resume() could then never find them). */
    bool paused;
};

SoundPool::SoundPool(int maxStreams, int streamType, int srcQuality){
    mNextStreamId=0;
    mNextSoundId=0;
    mMaxStreams=std::max(1,maxStreams);
#if ENABLE(AUDIO)
    std::ostringstream oss;
    std::vector<RtAudio::Api>apis;
    RtAudio::getCompiledApi(apis);
    oss<<"RtAudio "<<RtAudio::getVersion();
    oss<<" buildin with Apis [";
    for(int i=0;i<apis.size();i++){
        oss<<RtAudio::getApiDisplayName(apis.at(i));
        if(i<int(apis.size()-1))oss<<",";
    }
    if(apis.empty())oss<<"Dummy";
    oss<<"]";
    LOG(INFO)<<oss.str();
#else
    LOG(INFO)<<"RtAudio is not supported";
#endif
}

SoundPool::~SoundPool() {
#if ENABLE(AUDIO)
    /* Close every channel's stream BEFORE the members go away, and never hold
     * mLock across stopStream/closeStream: those join the audio thread, which
     * wants mLock in the callback. The Channels are held by the local vector
     * (they are the callback's userData), so they outlive the close. */
    std::vector<std::shared_ptr<Channel>> channels;
    {
        std::lock_guard<std::recursive_mutex>_l(mLock);
        for(int i=0;i<mAudioChannels.size();i++)
            channels.push_back(mAudioChannels.valueAt(i));
        mAudioChannels.clear();
        mSounds.clear();
        mStreams.clear();
    }
    for(auto& channel : channels){
        auto& audio = channel->audio;
        if (audio && audio->isStreamOpen()) {
            try {
                if (audio->isStreamRunning()) audio->stopStream();
                audio->closeStream();
            } catch (...) {
                // legacy API throws; a destructor must not
            }
        }
    }
#endif
}

/* RIFF chunk reader. The old one read a `fmt ` body of arbitrary length into a
 * 32-byte stack buffer (WAVE_FORMAT_EXTENSIBLE's fmt chunk is 40 bytes -> stack
 * smash), let a bogus size drive an unbounded resize, and its RIFF loop could
 * spin on a zero/underflowed size. Now: bounded reads, every chunk consumes at
 * least its header, and the return value is the exact number of bytes consumed
 * (header + body + pad), so callers can account without a seekable stream.
 * Returns -1 on a malformed/truncated stream. */
int32_t SoundPool::readChunk(std::istream&is,SoundPool::Sound&sound,int depth){
    static const uint32_t MAX_CHUNK = 256u*1024u*1024u;   // 256 MiB per chunk
    if (depth > 8) return -1;                              // recursion bound
    uint8_t buf[32] = {0};
    if (!is.read((char*)buf,8) || (is.gcount() != 8)) return -1;
    const uint32_t chunkSize = (uint32_t)buf[4]|((uint32_t)buf[5]<<8)
                             |((uint32_t)buf[6]<<16)|((uint32_t)buf[7]<<24);
    if (chunkSize > MAX_CHUNK) { LOGE("chunk too large: %u", chunkSize); return -1; }
    const uint32_t pad = chunkSize & 1u;                   // RIFF word alignment

    if((memcmp(buf,"RIFF",4)==0)||(memcmp(buf,"list",4)==0)){
        uint8_t type[4];
        if(chunkSize < 4 || !is.read((char*)type,4)) return -1;
        uint32_t remaining = chunkSize - 4;
        int32_t total = 4;
        while (remaining >= 8) {
            const int32_t n = readChunk(is, sound, depth+1);
            if (n <= 0) break;
            const uint32_t used = (uint32_t)n;
            total += n;
            remaining = (used >= remaining) ? 0 : (remaining - used);
        }
        if (remaining) {
            // Malformed tail (or a chunk we refused): consume it so the caller
            // stays aligned, then report failure only if nothing was usable.
            is.seekg(remaining, std::ios_base::cur);
            total += (int32_t)remaining;
            remaining = 0;
        }
        if (pad) is.seekg(pad, std::ios_base::cur);
        return 8 + total + (int32_t)pad;   // header + type + children + pad
    }
    if(memcmp(buf,"fmt",3)==0){
        if (chunkSize < 16) { is.seekg(chunkSize+pad, std::ios_base::cur); return 8+(int32_t)chunkSize+(int32_t)pad; }
        const size_t take = std::min<size_t>(chunkSize, sizeof(buf));
        if (!is.read((char*)buf,take)) return -1;
        sound.format   = buf[0]|(buf[1]<<8);
        sound.channels = buf[2]|(buf[3]<<8);
        sound.sampleRate = buf[4]|(buf[5]<<8)|(buf[6]<<16)|((uint32_t)buf[7]<<24);
        sound.byteRate   = buf[8]|(buf[9]<<8)|(buf[10]<<16)|((uint32_t)buf[11]<<24);
        sound.blockAlign = buf[12]|(buf[13]<<8);
        sound.bitsPerSample = buf[14]|(buf[15]<<8);
        const size_t skip = (size_t)chunkSize - take + pad;
        if (skip) is.seekg((std::streamoff)skip, std::ios_base::cur);
        return 8+(int32_t)take+(int32_t)skip;
    }
    if(memcmp(buf,"data",4)==0){
        const size_t oldsize = sound.data.size();
        if (oldsize + chunkSize > MAX_CHUNK) { LOGE("sound data too large"); return -1; }
        sound.data.resize(oldsize+chunkSize);
        if (!is.read(sound.data.data()+oldsize, chunkSize)) {
            sound.data.resize(oldsize);        // keep what we had
            return -1;
        }
        if (pad) is.seekg(pad, std::ios_base::cur);
        return 8+(int32_t)chunkSize+(int32_t)pad;
    }
    is.seekg((std::streamoff)(chunkSize+pad), std::ios_base::cur);
    return 8+(int32_t)chunkSize+(int32_t)pad;
}

int SoundPool::_load(std::istream& is,int priority){
    (void)priority;/*AOSP: priority currently has no effect*/
    auto sound = std::make_shared<Sound>();
#if ENABLE(AUDIO)
    readChunk(is,*sound,0);
    if((sound->format==0)||(sound->data.empty())||(sound->channels<=0)){
        LOGW("invalid or unsupported audio format");
        return 0;/*AOSP: 0 = failure*/
    }
    LOGD("\tAudioFormat:%d Channels=%d sampleRate=%d",sound->format,sound->channels,sound->sampleRate);
    LOGD("\tByteRate:%d blockAlign=%d bitsPerSample=%d",sound->byteRate,sound->blockAlign,sound->bitsPerSample);
    std::lock_guard<std::recursive_mutex>_l(mLock);
    // Monotonic id: `mSounds.size()+1` reused ids after unload(), silently
    // overwriting a live sound (and handing playing streams the wrong PCM).
    const int soundId = ++mNextSoundId;
    sound->playingSounds=0;
    switch(sound->format){
    case 1:
        switch(sound->bitsPerSample){
        case  8:sound->format = RTAUDIO_SINT8 ;break;
        case 16:sound->format = RTAUDIO_SINT16;break;
        case 32:sound->format = RTAUDIO_SINT32;break;
        }break;
    case 2:/*TODO:MS-ADPCM(Microsoft Adaptive Differential Pulse Code Modulation)*/break;
    case 3:sound->format=(sound->bitsPerSample==32)?RTAUDIO_FLOAT32:RTAUDIO_FLOAT64;break;
    }
    if(sound->format){
        mSounds.put(soundId,sound);
        return soundId;
    }
#endif
    return 0;
}

int SoundPool::load(const std::string& path,int priority){
    /*AOSP load(String path, priority): open the file and hand its bytes to
      _load. AOSP goes through ParcelFileDescriptor; the ifstream is the same
      read-only whole-file view on this side of the seam.*/
    std::ifstream is(path, std::ios::in|std::ios::binary);
    if(!is){
        LOGE("error loading %s",path.c_str());
        return 0;
    }
    return _load(is,priority);
}

int SoundPool::load(Context* context,int resId,int priority){
    /*AOSP load(Context, resId, priority): Resources.openRawResourceFd ->
      afd -> _load(fd, startOffset, length). CDROID pak entries are
      stream-backed (no fd view), so resolve through Resources.openRawResource
      — the seam ImageDecoder uses; a null Asset mirrors afd == null (return
      0, per AOSP).*/
    if(context==nullptr) return 0;
    Asset* asset = context->getResources().openRawResource(resId);
    if(asset==nullptr) return 0;
    AssetInputStream is(asset);
    return _load(is,priority);
}

int SoundPool::load(int fd,int64_t offset,int64_t length,int priority){
    /*AOSP load(FileDescriptor fd, offset, length, priority): multiple sounds
      may share one binary — decode only the [offset, offset+length) window
      (pread; the stream decoder keeps the rest of the fd untouched).*/
    if((fd<0)||(length<=0)) return 0;
    std::string buf((size_t)length,'\0');
    size_t done = 0;
    while(done<buf.size()){
        const ssize_t n = pread(fd,&buf[done],buf.size()-done,(off_t)offset+(off_t)done);
        if(n<=0) break;
        done += (size_t)n;
    }
    if(done!=buf.size()){
        LOGW("short read on fd=%d: %zu/%lld",fd,done,(long long)length);
        return 0;
    }
    std::istringstream is(buf,std::ios::in|std::ios::binary);
    return _load(is,priority);
}

#define SOUNDKEY(s) ((s)->sampleRate*100+(s)->channels*10+(s)->format)
bool SoundPool::unload(int soundId){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto sound = mSounds.get(soundId);
    if(sound){
        if(sound->playingSounds==0){
            mSounds.remove(soundId);
            return true;
        }
    }
    return false;
}

int SoundPool::play(int soundId){
    return play(soundId,1.f);
}

int SoundPool::play(int soundId,float volume){
    return play(soundId,volume,volume);
}

int SoundPool::play(int soundId,float leftVolume, float rightVolume) {
    return play(soundId,leftVolume,rightVolume,0,1,1.f);
}

int SoundPool::play(int soundId,float leftVolume, float rightVolume,int priority, int loop, float rate){
#if ENABLE(AUDIO)
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto sound = mSounds.get(soundId);
    if (sound==nullptr) {
        LOGE("Sound ID %d not found!",soundId);
        return 0;/*AOSP _play: 0 = soundID not loaded*/
    }
    const int channelKey = SOUNDKEY(sound);
    auto channel = mAudioChannels.get(channelKey);
    if(channel==nullptr){
        channel = std::make_shared<Channel>();
        channel->pool = this;
        channel->playingSounds = 0;
        channel->channels = sound->channels;
        channel->format = sound->format;
        channel->channelKey = channelKey;
        channel->audio = std::make_shared<RtAudio>();
        mAudioChannels.put(channelKey,channel);
        LOGD("create channel: %p  key:%d",channel,channelKey);
#if CDROID_RTAUDIO_ERROR_CODE_API
        // weak_ptr, not shared_ptr: RtAudio stores this lambda, and the lambda
        // holding shared_ptr<Channel> closed a reference cycle with
        // channel->audio (every channel leaked its RtAudio forever).
        std::weak_ptr<Channel> weakChannel = channel;
        channel->audio->setErrorCallback([weakChannel](RtAudioErrorType type,const std::string&errorText){
            if (auto ch = weakChannel.lock())
                LOGW("deviceId=%d Error:%d:%s",ch->deviceId,type,errorText.c_str());
        });
#endif
    }

    auto& audio = channel->audio;
    if (!audio->isStreamOpen()) {
        // Output-device gate BEFORE registering anything: on a latched
        // headless host return AOSP's play-failure 0 — nothing registered,
        // nothing counted, no probe. (The old path registered a stream that
        // only the audio callback ever removes, so on a no-device host every
        // play() parked an immortal Stream and drifted playingSounds.)
        if (latchedNoOutput()) {
            LOGW("SoundPool: no output device (latched)");
            return 0;/*AOSP play: 0 = failure*/
        }
        gOutput.noOutputUntilMs = 0;
        if (gOutput.deviceId <= 0) {   // -1 unprobed/invalidated, 0 = found none
            gOutput.deviceId = (int)audio->getDefaultOutputDevice();
            if (gOutput.deviceId == 0) {
                // Headless host: escalate the backoff (see OutputGate) —
                // every post-backoff re-probe is pure retained residue.
                constexpr int64_t kBackoffMs[] = { 60'000, 5 * 60'000, 30 * 60'000 };
                constexpr int kSteps = (int)(sizeof(kBackoffMs) / sizeof(kBackoffMs[0]));
                const int s = std::min(gOutput.strikes, kSteps - 1);
                ++gOutput.strikes;
                gOutput.deviceId = -1;   // post-backoff retry re-probes (hotplug)
                if (gOutput.strikes > kSteps) {
                    gOutput.noOutputUntilMs = INT64_MAX;
                    LOGE("SoundPool: no output device — latched for process lifetime");
                } else {
                    gOutput.noOutputUntilMs = SystemClock::elapsedRealtime() + kBackoffMs[s];
                    LOGE("SoundPool: no output device — backoff %lldms", (long long)kBackoffMs[s]);
                }
                return 0;/*AOSP play: 0 = failure*/
            }
            const RtAudio::DeviceInfo dinfo = audio->getDeviceInfo(gOutput.deviceId);
            gOutput.outputChannels = dinfo.outputChannels;
            gOutput.name = dinfo.name;
        }
        RtAudio::StreamParameters parameters;
        unsigned int bufferFrames = 512;/*0 to detected the lowest allowable value*/;
        parameters.deviceId = gOutput.deviceId;
        parameters.nChannels = std::min(2U,gOutput.outputChannels);
        parameters.firstChannel = 0;
        channel->channels = parameters.nChannels;
        channel->deviceId = gOutput.deviceId;
#if CDROID_RTAUDIO_ERROR_CODE_API
        RtAudioErrorType rtError=audio->openStream(&parameters, nullptr, sound->format, sound->sampleRate, &bufferFrames, &audioCallback, channel.get());
        LOGD("%s openStream=%d bufferFrames=%d outputChanels=%d inputChannels=%d",gOutput.name.c_str(),rtError,bufferFrames,gOutput.outputChannels,0);
#else
        audio->openStream(&parameters, nullptr,sound->format, sound->sampleRate, &bufferFrames, &audioCallback, channel.get(),nullptr/*StreamOptions*/,
                [](RtAudioError::Type type, const std::string &errorText){
            LOGW("%d:%s",type,errorText.c_str());
        });
        LOGD("%s openStream.bufferFrames=%d outputChanels=%d",gOutput.name.c_str(),bufferFrames,gOutput.outputChannels);
#endif
        LOGD("vol=%.2f,%.2f loop=%d rate=%.2f",leftVolume,rightVolume,loop,rate);
    }
    if (audio->isStreamOpen()) {
        gOutput.strikes = 0;        // a live stream proved output exists again
        gOutput.noOutputUntilMs = 0;
    } else {
        // A real device failed to open (busy? rate?): gentle one-minute
        // latch, then re-probe — hotplug changes the right answer. Nothing
        // is registered and 0 is returned: the audio callback is the only
        // thing that retires a stream, and it never runs on a stream that
        // never opened, so a registered entry would park forever and drift
        // playingSounds (blocking unload() and pinning the decoded PCM).
        gOutput.deviceId = -1;
        gOutput.noOutputUntilMs = SystemClock::elapsedRealtime() + 60'000;
        return 0;/*AOSP play: 0 = failure*/
    }
    if(!audio->isStreamRunning()) {
#if CDROID_RTAUDIO_ERROR_CODE_API
        // v6 reports start failures by return value; rolling back here matters
        // because the counters/stream table must not claim a dead stream.
        const RtAudioErrorType startError = audio->startStream();
        if (startError != RTAUDIO_NO_ERROR) {
            LOGW("SoundPool: startStream failed: %d", (int)startError);
            audio->closeStream();
            gOutput.deviceId = -1;
            gOutput.noOutputUntilMs = SystemClock::elapsedRealtime() + 60'000;
            return 0;/*AOSP play: 0 = failure*/
        }
#else
        try {
            audio->startStream();
        } catch (...) {
            audio->closeStream();
            return 0;/*AOSP play: 0 = failure*/
        }
#endif
    }
    const int32_t streamId = ++mNextStreamId;
    auto stream = std::make_shared<Stream>();
    stream->soundId = soundId;
    stream->position= 0;
    stream->leftVolume = leftVolume;
    stream->rightVolume= rightVolume;
    stream->playing = true;
    stream->loop = loop;
    stream->rate = rate;
    mStreams.put(streamId,stream);
    channel->playingSounds++;
    sound->playingSounds++;
    return streamId;
#else/*!ENABLE(AUDIO)*/
    return -1;
#endif
}

void SoundPool::stop(int streamId) {
#if ENABLE(AUDIO)
    /* The stream's RtAudio callback carries the Channel* as userData, so the
     * Channel must outlive the close: hold a shared_ptr across it. stop/close
     * also join the audio thread, which wants mLock — hence the two phases. */
    std::shared_ptr<Channel> channelToClose;
    std::shared_ptr<RtAudio> audioToClose;
    {
        std::lock_guard<std::recursive_mutex>_l(mLock);
        auto stream = mStreams.get(streamId);
        if(stream == nullptr)return;   /*AOSP: invalid ids are ignored*/
        auto sound  = mSounds.get(stream->soundId);
        if(sound == nullptr){ mStreams.remove(streamId); return; }
        if(!stream->playing && !stream->paused) { mStreams.remove(streamId); return; }

        const int channelKey=SOUNDKEY(sound);
        // A paused stream already returned its reference counts in pause();
        // stopping it must not decrement them twice.
        const bool wasPlaying = stream->playing;
        stream->playing = false;
        stream->paused  = false;
        stream->position= 0;
        mStreams.remove(streamId);
        if(wasPlaying && (sound->playingSounds>0)) sound->playingSounds--;
        auto channel = mAudioChannels.get(channelKey);
        if(channel){
            if(wasPlaying && (channel->playingSounds>0)) channel->playingSounds--;
            if(channel->playingSounds==0){
                channel->playingSounds = 0;
                channelToClose = channel;           // userData lives in here
                audioToClose   = channel->audio;
                mAudioChannels.remove(channelKey);
            }
        }
    }
    if (audioToClose) {
        // 4.x/5.x throw from these calls; 6.x returns an error code. Neither may
        // escape stop(), and nothing may escape the destructor below.
        try {
            if (audioToClose->isStreamRunning()) audioToClose->stopStream();
            if (audioToClose->isStreamOpen())    audioToClose->closeStream();
        } catch (...) {
            LOGW("SoundPool: stop/closeStream failed");
        }
    }
#endif
}

void SoundPool::pause(int streamId){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream =mStreams.get(streamId);
    if(stream&&stream->playing){
        stream->playing=false;
        stream->paused=true;
        auto sound  = mSounds.get(stream->soundId);
        if(sound==nullptr)return;
        const int channelKey=SOUNDKEY(sound);
        auto channel = mAudioChannels.get(channelKey);
        if(sound->playingSounds>0) sound->playingSounds--;
        if(channel&&(channel->playingSounds>0)) channel->playingSounds--;
    }
}

void SoundPool::resume(int streamId){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream =mStreams.get(streamId);
    if(stream&&stream->paused){        // only a paused stream resumes; the old
        stream->paused=false;          // guard-free version double-counted on
        stream->playing=true;          // a repeated resume (channel pinned open)
        auto sound  = mSounds.get(stream->soundId);
        if(sound==nullptr)return;
        const int channelKey=SOUNDKEY(sound);
        auto channel = mAudioChannels.get(channelKey);
        sound->playingSounds++;
        if(channel) channel->playingSounds++;
    }
}

void SoundPool::autoPause(){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    for(int i=0;i<mStreams.size();i++){
        pause(mStreams.keyAt(i));
    }
}

void SoundPool::autoResume(){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    for(int i=0;i<mStreams.size();i++){
        resume(mStreams.keyAt(i));
    }
}

void SoundPool::setVolume(int streamId, float leftVolume, float rightVolume){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream =mStreams.get(streamId);
    if (stream!=nullptr){
        stream->leftVolume = leftVolume;
        stream->rightVolume= rightVolume;
    }
}

void SoundPool::setVolume(int streamId, float volume) {
    setVolume(streamId,volume,volume);
}

void SoundPool::setPriority(int streamId, int priority){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream = mStreams.get(streamId);
    if(stream)stream->priority = priority;
}

void SoundPool::setLoop(int streamId, int loop){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream = mStreams.get(streamId);
    if(stream!=nullptr)stream->loop = loop;
}

void SoundPool::setRate(int streamId, float rate){
    std::lock_guard<std::recursive_mutex>_l(mLock);
    auto stream = mStreams.get(streamId);
    if(stream)stream->rate = rate;
}

/* Mix one output frame. The accumulator is sized by the OUTPUT channel count
 * (the old one sized it by playingSounds*4 and indexed it by channel — an empty
 * vector write the moment the last sound ended, plus a 6-channel overflow), the
 * sample bounds are checked BEFORE the dereference, and the output stride is the
 * real channel count (the old hardcoded 2 overran mono buffers). */
void SoundPool::sendOneSample(SoundPool::Channel*channel,void*outputBuffer,uint32_t i){
#if ENABLE(AUDIO)
    const int channels = channel->channels;
    if(channels <= 0) return;
    if((int)channel->mixInt.size() < channels){
        channel->mixInt.assign(channels, 0);
        channel->mixFloat.assign(channels, 0.f);
    }
    std::fill(channel->mixInt.begin(), channel->mixInt.begin()+channels, 0);
    std::fill(channel->mixFloat.begin(), channel->mixFloat.begin()+channels, 0.f);

    const int playingSounds = std::max(0, channel->playingSounds);
    const int bytesPerOut = (channel->format==RTAUDIO_SINT8)?1:((channel->format==RTAUDIO_SINT32||channel->format==RTAUDIO_FLOAT32)?4:2);
    if(playingSounds == 0){
        // Nothing on this channel: silence the frame (the callback keeps running
        // until the stream is closed by stop()/the pool dtor).
        std::memset((char*)outputBuffer + (size_t)i*channels*bytesPerOut, 0, (size_t)channels*bytesPerOut);
        return;
    }
    for(size_t si = 0; si < mStreams.size(); si++){
        auto stream = mStreams.valueAt(si);
        auto sound  = mSounds.get(stream->soundId);
        if(!sound || !stream->playing) continue;
        if(SOUNDKEY(sound) != channel->channelKey) continue;
        const uint32_t bytesPerSample = (uint32_t)(sound->bitsPerSample>>3);
        const uint32_t frameBytes = bytesPerSample * (uint32_t)sound->channels;
        const uint64_t position = (uint64_t)((double)stream->position * (double)stream->rate);
        if((frameBytes == 0) || (position + frameBytes > sound->data.size())){
            // End of buffer: wrap or retire this stream (bounds first, the old
            // code dereferenced one sample past the end at every wrap).
            stream->loop--;
            stream->position = 0;
            if(!(stream->playing = (stream->loop > 0))){
                if(sound->playingSounds>0) sound->playingSounds--;
                if(channel->playingSounds>0) channel->playingSounds--;
            }
            continue;
        }
        for(int c = 0; c < channels; c++){
            const int32_t ccIndex = (c < sound->channels ? c : sound->channels-1);
            const char* sample = sound->data.data() + position + (size_t)bytesPerSample*(size_t)ccIndex;
            switch(sound->format){
            case RTAUDIO_SINT8  : channel->mixInt[c]   += (int64_t)(int8_t)  (*((const int8_t*)sample)  * stream->leftVolume); break;
            case RTAUDIO_SINT16 : channel->mixInt[c]   += (int64_t)(int16_t) (*((const int16_t*)sample) * stream->leftVolume); break;
            case RTAUDIO_SINT32 : channel->mixInt[c]   += (int64_t)(int32_t) (*((const int32_t*)sample) * stream->leftVolume); break;
            case RTAUDIO_FLOAT32: channel->mixFloat[c] += (float)(*((const float*)sample) * stream->leftVolume); break;
            default: break;
            }
        }
    }
    for(size_t si = 0; si < mStreams.size(); si++){
        auto stream = mStreams.valueAt(si);
        if(!stream->playing) continue;
        auto sound = mSounds.get(stream->soundId);
        if(!sound) continue;
        stream->position += (uint32_t)(sound->bitsPerSample>>3) * (uint32_t)sound->channels;
    }
    const int divisor = std::max(1, channel->playingSounds);
    for(int c = 0; c < channels; c++){
        const size_t idx = (size_t)i*channels + c;
        switch(channel->format){
        case RTAUDIO_SINT8  : ((int8_t*)outputBuffer)[idx]  = (int8_t) (channel->mixInt[c]/divisor); break;
        case RTAUDIO_SINT16 : ((int16_t*)outputBuffer)[idx] = (int16_t)(channel->mixInt[c]/divisor); break;
        case RTAUDIO_SINT32 : ((int32_t*)outputBuffer)[idx] = (int32_t)(channel->mixInt[c]/divisor); break;
        case RTAUDIO_FLOAT32: ((float*)outputBuffer)[idx]   = (float)(channel->mixFloat[c]/divisor); break;
        default: break;
        }
    }
#endif
}

int32_t SoundPool::audioCallback(void* outputBuffer, void* inputBuffer, unsigned int nBufferFrames,
                             double streamTime, uint32_t/*RtAudioStreamStatus*/ status, void* userData) {
    Channel* channel = static_cast<Channel*>(userData);
    SoundPool*soundPool = channel->pool;
    std::lock_guard<std::recursive_mutex>_l(soundPool->mLock);
    for(unsigned int i = 0; i < nBufferFrames ; i++)
        soundPool->sendOneSample(channel,outputBuffer,i);
    for(int i = soundPool->mStreams.size() - 1; i >= 0 ; i--){
        auto s = soundPool->mStreams.valueAt(i);
        if((s->playing==false) && (s->paused==false)){   // paused streams stay
            soundPool->mStreams.removeAt(i);
        }
    }
    return 0;
}
}/*endof namespace*/
