// (TotK NS2E) The device memory AMD's FSR 4 library takes, watched and steered through the functions it is handed (vk_fsr4.cpp
// load: VkDeviceContext::vkDeviceProcAddr). Apart from vk_fsr4.cpp so that a game-free test can check it
// (tests/test_fsr4_memory.py).
//
// - The library does not look at what its vkAllocateMemory calls return: with video memory short it gives back a context whose
//   images and buffers have no memory, and the first dispatch with it crashes. Each refusal is counted, and a context made with
//   one is destroyed and not used (make_context's create): the upscaler falls back.
// - It picks a memory type by its property flags alone, and on AMD's cards may take a device-coherent one, which the GPU
//   does not cache: slow. Those types are taken out of what the driver says a resource can live in, where others are left.
//
// After TotK Recomp's runtime/vk_ffx.c (MIT, Copyright (c) 2026 Valiantsin Dzerakh; 06f29fe7), which has both from
// SavageWindRecomp (github.com/Revivedx/SavageWindRecomp cbe2bbac; MIT, Copyright (c) 2026 Revivedx and the Savage Wind
// Recomp contributors, Copyright (c) 2026 Peiikai), written for this renderer.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

namespace mkwvk::fsr4_memory {

inline uint32_t uncached_types = 0;       // (bit per memory type; set by init before the library is handed device_proc)
inline std::atomic<int> refused{0};       // (allocations refused since the context being made was begun)

/// The driver's functions behind the wrappers: a core name and its KHR alias apart
enum Fn { IMAGE, IMAGE_KHR, BUFFER, BUFFER_KHR, DEVICE_IMAGE, DEVICE_IMAGE_KHR, DEVICE_BUFFER, DEVICE_BUFFER_KHR, FN_COUNT };
inline std::atomic<PFN_vkAllocateMemory> real_allocate{nullptr};
inline std::atomic<PFN_vkGetImageMemoryRequirements> real_image{nullptr};
inline std::atomic<PFN_vkGetBufferMemoryRequirements> real_buffer{nullptr};
inline std::atomic<PFN_vkVoidFunction> real2[FN_COUNT]{};

inline void init(const VkPhysicalDeviceMemoryProperties& memory) {
    uncached_types = 0;
    for (uint32_t i = 0; i < memory.memoryTypeCount; i++)
        if (memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD) uncached_types |= 1u << i;
}

inline VKAPI_ATTR VkResult VKAPI_CALL allocate(VkDevice d, const VkMemoryAllocateInfo* ai, const VkAllocationCallbacks* a,
                                               VkDeviceMemory* out) {
    const VkResult r = real_allocate.load(std::memory_order_relaxed)(d, ai, a, out);
    if (r != VK_SUCCESS) {
        refused.fetch_add(1);
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 8)
            logf("vk: AMD FSR 4: %llu bytes of memory type %u refused (VkResult %d)",
                 (unsigned long long)(ai ? ai->allocationSize : 0), ai ? ai->memoryTypeIndex : 0, (int)r);
    }
    return r;
}

inline void cached_only(VkMemoryRequirements& r) {
    const uint32_t left = r.memoryTypeBits & ~uncached_types;
    if (!left || left == r.memoryTypeBits) return;
    static std::atomic<bool> told{false};
    if (!told.exchange(true))
        logf("vk: AMD FSR 4: kept out of the memory the GPU does not cache (types %#x of %#x)", r.memoryTypeBits & uncached_types,
             r.memoryTypeBits);
    r.memoryTypeBits = left;
}
inline VKAPI_ATTR void VKAPI_CALL image(VkDevice d, VkImage i, VkMemoryRequirements* r) {
    real_image.load(std::memory_order_relaxed)(d, i, r);
    cached_only(*r);
}
inline VKAPI_ATTR void VKAPI_CALL buffer(VkDevice d, VkBuffer b, VkMemoryRequirements* r) {
    real_buffer.load(std::memory_order_relaxed)(d, b, r);
    cached_only(*r);
}
template <Fn fn, class Info>
VKAPI_ATTR void VKAPI_CALL requirements2(VkDevice d, const Info* info, VkMemoryRequirements2* r) {
    reinterpret_cast<void(VKAPI_PTR*)(VkDevice, const Info*, VkMemoryRequirements2*)>(real2[fn].load(std::memory_order_relaxed))(d, info, r);
    cached_only(r->memoryRequirements);
}

/// vkGetDeviceProcAddr, with the functions above in the place of the driver's (the requirements' only on a device that has
/// uncached types)
inline VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL device_proc(VkDevice d, const char* name) {
    PFN_vkVoidFunction f = vkGetDeviceProcAddr(d, name);
    if (!f || !name) return f;
    if (!std::strcmp(name, "vkAllocateMemory")) return real_allocate = (PFN_vkAllocateMemory)f, (PFN_vkVoidFunction)&allocate;
    if (!uncached_types) return f;
    if (!std::strcmp(name, "vkGetImageMemoryRequirements"))
        return real_image = (PFN_vkGetImageMemoryRequirements)f, (PFN_vkVoidFunction)&image;
    if (!std::strcmp(name, "vkGetBufferMemoryRequirements"))
        return real_buffer = (PFN_vkGetBufferMemoryRequirements)f, (PFN_vkVoidFunction)&buffer;
    static const struct {
        const char* name;
        PFN_vkVoidFunction wrapper;
    } two[FN_COUNT] = {
        {"vkGetImageMemoryRequirements2", (PFN_vkVoidFunction)&requirements2<IMAGE, VkImageMemoryRequirementsInfo2>},
        {"vkGetImageMemoryRequirements2KHR", (PFN_vkVoidFunction)&requirements2<IMAGE_KHR, VkImageMemoryRequirementsInfo2>},
        {"vkGetBufferMemoryRequirements2", (PFN_vkVoidFunction)&requirements2<BUFFER, VkBufferMemoryRequirementsInfo2>},
        {"vkGetBufferMemoryRequirements2KHR", (PFN_vkVoidFunction)&requirements2<BUFFER_KHR, VkBufferMemoryRequirementsInfo2>},
        {"vkGetDeviceImageMemoryRequirements", (PFN_vkVoidFunction)&requirements2<DEVICE_IMAGE, VkDeviceImageMemoryRequirements>},
        {"vkGetDeviceImageMemoryRequirementsKHR", (PFN_vkVoidFunction)&requirements2<DEVICE_IMAGE_KHR, VkDeviceImageMemoryRequirements>},
        {"vkGetDeviceBufferMemoryRequirements", (PFN_vkVoidFunction)&requirements2<DEVICE_BUFFER, VkDeviceBufferMemoryRequirements>},
        {"vkGetDeviceBufferMemoryRequirementsKHR", (PFN_vkVoidFunction)&requirements2<DEVICE_BUFFER_KHR, VkDeviceBufferMemoryRequirements>},
    };
    for (int i = 0; i < FN_COUNT; i++)
        if (!std::strcmp(name, two[i].name)) return real2[i] = f, two[i].wrapper;
    return f;
}

/// One creation of a context: `make`'s result, or `short_of_memory` when an allocation was refused while the library said the
/// context was made (the caller destroys that one: fsr4_models::create_attempt)
template <class Result, class Make>
Result checked(Result ok, Result short_of_memory, Make make) {
    refused = 0;
    const Result r = make();
    return r == ok && refused.load() ? short_of_memory : r;
}

}  // namespace mkwvk::fsr4_memory
