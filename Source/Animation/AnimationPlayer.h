#pragma once

#include "../Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Transdersal::Animation {

// Engine-facing animation playback state.
// Added to Scene.h as ComponentType::AnimationPlayer.
struct AnimationComponent {
    bool enabled = true;
    std::filesystem::path clipPath;      // Path to animation clip (.tanim)
    std::filesystem::path skeletonPath;  // Path to skeleton (.toskel)
    float playRate = 1.0f;               // Playback speed multiplier
    bool looping = false;                // Whether to loop
    bool playing = false;                // Whether currently playing
    float currentTime = 0.0f;            // Current animation time in seconds
    float clipDuration = 0.0f;           // Total clip duration
    float blendWeight = 1.0f;            // Blend weight for crossfading
    std::string currentState;            // Current animation state name
};

// AnimationPlayer wraps ozz-animation for skeleton loading and clip sampling.
// This is the engine-facing interface; the ozz implementation lives in
// AnimationPlayer.cpp.
class AnimationPlayer {
public:
    AnimationPlayer();
    ~AnimationPlayer();

    AnimationPlayer(const AnimationPlayer&) = delete;
    AnimationPlayer& operator=(const AnimationPlayer&) = delete;
    AnimationPlayer(AnimationPlayer&&) noexcept;
    AnimationPlayer& operator=(AnimationPlayer&&) noexcept;

    // Loads a skeleton from an ozz animation binary file.
    bool LoadSkeleton(const std::filesystem::path& path,
        std::string* error = nullptr);

    // Loads an animation clip.
    bool LoadClip(const std::filesystem::path& path,
        std::string* error = nullptr);

    // Samples the current clip at the given time and writes bone transforms.
    // Returns the number of bone transforms written.
    std::size_t Sample(float timeSeconds, Vec3* outPositions,
        Vec3* outRotations, Vec3* outScales,
        std::size_t maxBones) const;

    // Returns the number of bones in the loaded skeleton.
    std::size_t BoneCount() const noexcept { return boneCount_; }

    // Returns the duration of the currently loaded clip.
    float ClipDuration() const noexcept { return clipDuration_; }

    // Returns true if both skeleton and clip are loaded.
    bool IsReady() const noexcept { return ready_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    std::size_t boneCount_ = 0;
    float clipDuration_ = 0.0f;
    bool ready_ = false;
};

} // namespace Transdersal::Animation
