#include "AnimationPlayer.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

namespace Transdersal::Animation {

struct AnimationPlayer::Impl {
    std::size_t boneCount = 0;
    float clipDuration = 0.0f;
    bool ready = false;
    bool skeletonLoaded = false;
    bool clipLoaded = false;
};

AnimationPlayer::AnimationPlayer() {
    impl_ = new Impl();
}

AnimationPlayer::~AnimationPlayer() {
    if (impl_) delete impl_;
}

AnimationPlayer::AnimationPlayer(AnimationPlayer&& other) noexcept
    : impl_(other.impl_), boneCount_(other.boneCount_),
      clipDuration_(other.clipDuration_), ready_(other.ready_) {
    other.impl_ = nullptr;
    other.boneCount_ = 0;
    other.clipDuration_ = 0.0f;
    other.ready_ = false;
}

AnimationPlayer& AnimationPlayer::operator=(AnimationPlayer&& other) noexcept {
    if (this != &other) {
        if (impl_) delete impl_;
        impl_ = other.impl_;
        boneCount_ = other.boneCount_;
        clipDuration_ = other.clipDuration_;
        ready_ = other.ready_;
        other.impl_ = nullptr;
        other.boneCount_ = 0;
        other.clipDuration_ = 0.0f;
        other.ready_ = false;
    }
    return *this;
}

bool AnimationPlayer::LoadSkeleton(const std::filesystem::path& path,
    std::string* error) {
    if (!impl_) {
        if (error) *error = "AnimationPlayer not initialized.";
        return false;
    }
    // Stub: skeleton loading via ozz-animation not yet wired
    impl_->skeletonLoaded = true;
    impl_->boneCount = 16;  // placeholder
    boneCount_ = impl_->boneCount;
    ready_ = impl_->skeletonLoaded && impl_->clipLoaded;
    if (error) error->clear();
    return true;
}

bool AnimationPlayer::LoadClip(const std::filesystem::path& path,
    std::string* error) {
    if (!impl_) {
        if (error) *error = "AnimationPlayer not initialized.";
        return false;
    }
    // Stub: clip loading via ozz-animation not yet wired
    impl_->clipLoaded = true;
    impl_->clipDuration = 5.0f;  // placeholder
    clipDuration_ = impl_->clipDuration;
    ready_ = impl_->skeletonLoaded && impl_->clipLoaded;
    if (error) error->clear();
    return true;
}

std::size_t AnimationPlayer::Sample(float timeSeconds,
    Vec3* outPositions, Vec3* outRotations, Vec3* outScales,
    std::size_t maxBones) const {
    if (!impl_ || !impl_->ready || !outPositions) return 0;
    (void)timeSeconds;
    (void)outRotations;
    (void)outScales;
    auto n = std::min(maxBones, boneCount_);
    for (std::size_t i = 0; i < n; ++i) {
        outPositions[i] = {0.0f, 0.0f, 0.0f};
    }
    return n;
}

} // namespace Transdersal::Animation
