// Host audio output on Linux (SDL3's default playback device: PipeWire, PulseAudio or ALSA, whichever the system
// runs), with the same contract as the Windows device (host/audio_device.h): fields are queued as they are mixed,
// `queuedFrames` is what still waits to be played (the pacer keeps it level), and a write blocks while more than
// `queue_frames` wait. The stream's queue holds what waits; SDL moves it to the device as the device asks.
#pragma once
#include "host/linux/sdl_host.h"
#include <chrono>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

class AudioDevice {
public:
    unsigned fields=0,dry=0,waits=0; // Fields queued; fields that found the device empty; sleeps while it was full.

    // `queue_frames`: the most sample frames that may wait in the device before the writer blocks.
    AudioDevice(unsigned rate,unsigned channels,unsigned queue_frames):channels_(channels),queue_frames_(queue_frames) {
        sdlStart(SDL_INIT_AUDIO);
        const SDL_AudioSpec spec{SDL_AUDIO_S16LE,int(channels),int(rate)};
        stream_=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
        if(!stream_)throw std::runtime_error(std::string("Cannot open the audio device (")+SDL_GetError()+")");
        if(!SDL_ResumeAudioStreamDevice(stream_)) {
            const std::string why=SDL_GetError();
            SDL_DestroyAudioStream(stream_);
            throw std::runtime_error("Cannot start the audio device ("+why+")");
        }
    }
    AudioDevice(const AudioDevice&)=delete;
    AudioDevice& operator=(const AudioDevice&)=delete;
    ~AudioDevice() {SDL_DestroyAudioStream(stream_);}
    unsigned queuedFrames() {
        const int bytes=SDL_GetAudioStreamQueued(stream_);
        if(bytes<0)throw std::runtime_error(std::string("Audio device failed (")+SDL_GetError()+")");
        return unsigned(bytes)/(channels_*2);
    }
    // Silence up to `frames` queued: at the start, and after fast forward, which writes nothing.
    void fillTo(unsigned frames) {
        const unsigned queued=queuedFrames();
        if(queued<frames)write(std::vector<std::int16_t>(std::size_t(frames-queued)*channels_));
    }

    // Queues one field of interleaved samples; blocks while the device holds more than its queue.
    void write(std::span<const std::int16_t> samples) {
        const unsigned frames=unsigned(samples.size()/channels_);
        if(!frames)return;
        unsigned queued=queuedFrames();
        while(queued>queue_frames_) {std::this_thread::sleep_for(std::chrono::milliseconds(1));++waits;queued=queuedFrames();}
        if(fields && !queued)++dry;
        if(!SDL_PutAudioStreamData(stream_,samples.data(),int(std::size_t(frames)*channels_*2)))
            throw std::runtime_error(std::string("Audio device write failed (")+SDL_GetError()+")");
        ++fields;
    }

private:
    SDL_AudioStream* stream_=nullptr;
    unsigned channels_,queue_frames_;
};
