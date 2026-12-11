#include "EngineAllocator.h"

#include <mimalloc.h>

namespace Transdersal::Core::Memory {

bool EngineAllocator::initialized_ = false;

void EngineAllocator::Initialize() noexcept {
    if (initialized_) return;
    // mimalloc is self-initializing on first use, but we call
    // mi_init() explicitly to ensure deterministic startup.
    mi_init();
    initialized_ = true;
}

void EngineAllocator::Shutdown() noexcept {
    if (!initialized_) return;
    mi_stats_reset();
    initialized_ = false;
}

bool EngineAllocator::IsInitialized() noexcept {
    return initialized_;
}

void* EngineAllocator::Allocate(std::size_t size) noexcept {
    if (!initialized_) Initialize();
    return mi_malloc(size);
}

void EngineAllocator::Deallocate(void* pointer) noexcept {
    if (!pointer) return;
    mi_free(pointer);
}

void* EngineAllocator::Reallocate(void* pointer, std::size_t newSize) noexcept {
    if (!initialized_) Initialize();
    return mi_realloc(pointer, newSize);
}

void* EngineAllocator::AllocateAligned(std::size_t size,
    std::size_t alignment) noexcept {
    if (!initialized_) Initialize();
    return mi_malloc_aligned(size, alignment);
}

void EngineAllocator::DeallocateAligned(void* pointer) noexcept {
    if (!pointer) return;
    mi_free(pointer);
}

// Global operator new/delete overrides route through mimalloc.
// These are placed in a separate translation unit to avoid ODR issues
// when linked into multiple DLLs.

void* operator new(std::size_t size) {
    return Transdersal::Core::Memory::EngineAllocator::Allocate(size);
}

void* operator new[](std::size_t size) {
    return Transdersal::Core::Memory::EngineAllocator::Allocate(size);
}

void operator delete(void* pointer) noexcept {
    Transdersal::Core::Memory::EngineAllocator::Deallocate(pointer);
}

void operator delete[](void* pointer) noexcept {
    Transdersal::Core::Memory::EngineAllocator::Deallocate(pointer);
}

void* operator new(std::size_t size, std::align_val_t alignment) {
    return Transdersal::Core::Memory::EngineAllocator::AllocateAligned(
        size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    return Transdersal::Core::Memory::EngineAllocator::AllocateAligned(
        size, static_cast<std::size_t>(alignment));
}

void operator delete(void* pointer, std::align_val_t alignment) noexcept {
    Transdersal::Core::Memory::EngineAllocator::DeallocateAligned(pointer);
}

void operator delete[](void* pointer, std::align_val_t alignment) noexcept {
    Transdersal::Core::Memory::EngineAllocator::DeallocateAligned(pointer);
}

} // namespace Transdersal::Core::Memory
