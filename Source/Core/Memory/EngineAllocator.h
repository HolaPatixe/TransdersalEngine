#pragma once

#include "../Core/ModuleApi.h"
#include <cstddef>
#include <cstdlib>
#include <new>

namespace Transdersal::Core::Memory {

// EngineAllocator wraps mimalloc as the engine's default memory allocator.
// It provides malloc/free/realloc and overrides global operator new/delete
// so all engine allocations route through mimalloc.
//
// mimalloc is already linked into TransdersalCore (mimalloc-static target).
// This layer provides a clean C++ interface and ensures the allocator is
// initialized before any engine code runs.
class TD_CORE_API EngineAllocator {
public:
    EngineAllocator() = delete;
    ~EngineAllocator() = delete;
    EngineAllocator(const EngineAllocator&) = delete;
    EngineAllocator& operator=(const EngineAllocator&) = delete;

    // Initializes mimalloc. Must be called before any engine allocation.
    // Safe to call multiple times (idempotent).
    static void Initialize() noexcept;

    // Shuts down mimalloc. Should be called at engine shutdown.
    static void Shutdown() noexcept;

    // Returns true if the allocator has been initialized.
    static bool IsInitialized() noexcept;

    // Allocates size bytes. Returns nullptr on failure.
    static void* Allocate(std::size_t size) noexcept;

    // Frees a previously allocated block.
    static void Deallocate(void* pointer) noexcept;

    // Reallocates a block to newSize bytes.
    static void* Reallocate(void* pointer, std::size_t newSize) noexcept;

    // Allocates size bytes with alignment.
    static void* AllocateAligned(std::size_t size, std::size_t alignment) noexcept;

    // Frees an aligned block.
    static void DeallocateAligned(void* pointer) noexcept;

private:
    static bool initialized_;
};

} // namespace Transdersal::Core::Memory

// Convenience aliases
namespace Transdersal::Core {
using Memory::EngineAllocator;
}
