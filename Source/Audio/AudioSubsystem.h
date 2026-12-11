#pragma once

#include "../Core/ModuleApi.h"
#include <cstdint>
#include <string>

namespace Transdersal::Audio {

// Engine-facing audio subsystem backed by miniaudio. Owns a single
// ma_engine and manages loaded sound instances, the listener, and playback
// state. Safe to create before the renderer exists; audio devices are opened
// lazily on first Init().
class TD_AUDIO_API AudioSubsystem {
public:
    AudioSubsystem();
    ~AudioSubsystem();

    AudioSubsystem(const AudioSubsystem&) = delete;
    AudioSubsystem& operator=(const AudioSubsystem&) = delete;
    AudioSubsystem(AudioSubsystem&&) noexcept;
    AudioSubsystem& operator=(AudioSubsystem&&) noexcept;

    // Initializes miniaudio and opens the default playback device. Returns
    // false (with a descriptive error) if no audio device is available.
    bool Init(std::string* error = nullptr);

    // Shuts down the audio device and releases all sounds.
    void Shutdown() noexcept;

    bool IsInitialized() const noexcept { return initialized_; }

    // Loads a sound file into memory. Returns a stable sound id or 0 on
    // failure. Supported formats: .wav, .mp3, .flac, .ogg, .raw (via
    // miniaudio's built-in decoders).
    std::uint32_t LoadSound(const std::string& filePath, std::string* error = nullptr);

    // Unloads a previously loaded sound. Any playing instances referencing it
    // are stopped.
    void UnloadSound(std::uint32_t soundId) noexcept;

    // Starts playback of a sound. Returns a stable instance id or 0 on
    // failure. The instance can be controlled with SetInstance* / StopInstance.
    std::uint32_t PlaySound(std::uint32_t soundId, bool looping = false, std::string* error = nullptr);

    // Stops a playing instance.
    void StopInstance(std::uint32_t instanceId) noexcept;

    // Sets the listener position (world space). Call each frame from the
    // runtime or editor camera.
    void SetListenerPosition(float x, float y, float z) noexcept;

    // Sets the listener orientation (forward + up vectors).
    void SetListenerOrientation(float fx, float fy, float fz,
                                float ux, float uy, float uz) noexcept;

    // Instance-level controls.
    void SetInstancePosition(std::uint32_t instanceId, float x, float y, float z) noexcept;
    void SetInstanceVolume(std::uint32_t instanceId, float volume) noexcept;
    void SetInstancePitch(std::uint32_t instanceId, float pitch) noexcept;
    void SetInstanceLooping(std::uint32_t instanceId, bool looping) noexcept;
    bool IsInstancePlaying(std::uint32_t instanceId) const noexcept;

    // Updates the audio listener / spatialization each frame.
    void Update(float deltaSeconds) noexcept;

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool initialized_ = false;
};

} // namespace Transdersal::Audio
