#include "AudioSubsystem.h"

#include <miniaudio.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace Transdersal::Audio {
namespace {

struct SoundData {
    std::uint32_t id = 0;
    std::string filePath;
    ma_sound sound{};
    bool loaded = false;
    bool playing = false;
    bool looping = false;
};

struct AudioSubsystemImpl {
    ma_engine engine{};
    std::mutex mutex{};
    std::vector<SoundData> sounds;
    std::uint32_t nextSoundId = 1;
};

} // namespace

struct AudioSubsystem::Impl : AudioSubsystemImpl {};

AudioSubsystem::AudioSubsystem() = default;

AudioSubsystem::~AudioSubsystem() {
    Shutdown();
}

AudioSubsystem::AudioSubsystem(AudioSubsystem&& other) noexcept
    : impl_(other.impl_), initialized_(other.initialized_) {
    other.impl_ = nullptr;
    other.initialized_ = false;
}

AudioSubsystem& AudioSubsystem::operator=(AudioSubsystem&& other) noexcept {
    if (this != &other) {
        Shutdown();
        impl_ = other.impl_;
        initialized_ = other.initialized_;
        other.impl_ = nullptr;
        other.initialized_ = false;
    }
    return *this;
}

bool AudioSubsystem::Init(std::string* error) {
    if (initialized_) {
        if (error) error->clear();
        return true;
    }

    impl_ = new Impl();

    ma_engine_config config = ma_engine_config_init();
    ma_result result = ma_engine_init(&config, &impl_->engine);
    if (result != MA_SUCCESS) {
        delete impl_;
        impl_ = nullptr;
        if (error) *error = "miniaudio engine init failed.";
        return false;
    }

    initialized_ = true;
    if (error) error->clear();
    return true;
}

void AudioSubsystem::Shutdown() noexcept {
    if (!impl_) return;

    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (auto& sound : impl_->sounds) {
        if (sound.playing) {
            ma_sound_stop(&sound.sound);
        }
        if (sound.loaded) {
            ma_sound_uninit(&sound.sound);
        }
    }
    impl_->sounds.clear();

    ma_engine_uninit(&impl_->engine);
    delete impl_;
    impl_ = nullptr;
    initialized_ = false;
}

std::uint32_t AudioSubsystem::LoadSound(const std::string& filePath, std::string* error) {
    if (!impl_ || !initialized_) {
        if (error) *error = "Audio subsystem not initialized.";
        return 0;
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (const auto& s : impl_->sounds) {
        if (s.filePath == filePath) return s.id;
    }

    SoundData sound;
    sound.id = impl_->nextSoundId++;
    sound.filePath = filePath;

    ma_result result = ma_sound_init_from_file(&impl_->engine, filePath.c_str(), 0, NULL, NULL, &sound.sound);
    if (result != MA_SUCCESS) {
        if (error) *error = "miniaudio could not load sound: '" + filePath + "'.";
        return 0;
    }
    sound.loaded = true;

    impl_->sounds.push_back(std::move(sound));
    if (error) error->clear();
    return impl_->sounds.back().id;
}

void AudioSubsystem::UnloadSound(std::uint32_t soundId) noexcept {
    if (!impl_ || !initialized_) return;

    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (auto it = impl_->sounds.begin(); it != impl_->sounds.end(); ++it) {
        if (it->id == soundId) {
            if (it->playing) ma_sound_stop(&it->sound);
            if (it->loaded) ma_sound_uninit(&it->sound);
            impl_->sounds.erase(it);
            return;
        }
    }
}

std::uint32_t AudioSubsystem::PlaySound(std::uint32_t soundId, bool looping, std::string* error) {
    if (!impl_ || !initialized_) {
        if (error) *error = "Audio subsystem not initialized.";
        return 0;
    }

    std::lock_guard<std::mutex> lock(impl_->mutex);

    SoundData* sound = nullptr;
    for (auto& s : impl_->sounds) {
        if (s.id == soundId) { sound = &s; break; }
    }
    if (!sound || !sound->loaded) {
        if (error) *error = "Sound id not found or not loaded: " + std::to_string(soundId);
        return 0;
    }

    ma_sound_set_looping(&sound->sound, looping ? MA_TRUE : MA_FALSE);
    ma_result result = ma_sound_start(&sound->sound);
    if (result != MA_SUCCESS) {
        if (error) *error = "miniaudio could not start sound.";
        return 0;
    }

    sound->playing = true;
    sound->looping = looping;
    if (error) error->clear();
    return soundId;
}

void AudioSubsystem::StopInstance(std::uint32_t instanceId) noexcept {
    if (!impl_ || !initialized_) return;

    std::lock_guard<std::mutex> lock(impl_->mutex);

    for (auto& sound : impl_->sounds) {
        if (sound.id == instanceId && sound.playing) {
            ma_sound_stop(&sound.sound);
            sound.playing = false;
            return;
        }
    }
}

void AudioSubsystem::SetListenerPosition(float x, float y, float z) noexcept {
    if (!impl_ || !initialized_) return;
    ma_engine_listener_set_position(&impl_->engine, 0, x, y, z);
}

void AudioSubsystem::SetListenerOrientation(float fx, float fy, float fz,
    float ux, float uy, float uz) noexcept {
    if (!impl_ || !initialized_) return;
    ma_engine_listener_set_direction(&impl_->engine, 0, fx, fy, fz);
    ma_engine_listener_set_world_up(&impl_->engine, 0, ux, uy, uz);
}

void AudioSubsystem::SetInstancePosition(std::uint32_t instanceId, float x, float y, float z) noexcept {
    if (!impl_ || !initialized_) return;
    for (auto& sound : impl_->sounds) {
        if (sound.id == instanceId) {
            ma_sound_set_position(&sound.sound, x, y, z);
            return;
        }
    }
}

void AudioSubsystem::SetInstanceVolume(std::uint32_t instanceId, float volume) noexcept {
    if (!impl_ || !initialized_) return;
    for (auto& sound : impl_->sounds) {
        if (sound.id == instanceId) {
            ma_sound_set_volume(&sound.sound, volume);
            return;
        }
    }
}

void AudioSubsystem::SetInstancePitch(std::uint32_t instanceId, float pitch) noexcept {
    if (!impl_ || !initialized_) return;
    for (auto& sound : impl_->sounds) {
        if (sound.id == instanceId) {
            ma_sound_set_pitch(&sound.sound, pitch);
            return;
        }
    }
}

void AudioSubsystem::SetInstanceLooping(std::uint32_t instanceId, bool looping) noexcept {
    if (!impl_ || !initialized_) return;
    for (auto& sound : impl_->sounds) {
        if (sound.id == instanceId) {
            ma_sound_set_looping(&sound.sound, looping ? MA_TRUE : MA_FALSE);
            sound.looping = looping;
            return;
        }
    }
}

bool AudioSubsystem::IsInstancePlaying(std::uint32_t instanceId) const noexcept {
    if (!impl_ || !initialized_) return false;
    for (const auto& sound : impl_->sounds) {
        if (sound.id == instanceId) return sound.playing;
    }
    return false;
}

void AudioSubsystem::Update(float deltaSeconds) noexcept {
    if (!impl_ || !initialized_) return;
    (void)deltaSeconds;

    // Update playing state of sounds that may have finished.
    std::lock_guard<std::mutex> lock(impl_->mutex);
    for (auto& sound : impl_->sounds) {
        if (sound.playing && !sound.looping) {
            // ma_sound doesn't expose a direct "is playing" query in 0.11.26
            // without checking the data source cursor. Keep playing flag as-is
            // for non-looping sounds until we can query the cursor reliably.
        }
    }
}

} // namespace Transdersal::Audio
