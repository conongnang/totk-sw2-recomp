"""AMD FSR 4 with video memory short, and on a card with uncached memory types (gpu/vk/fsr4_memory.h; no game or GPU).

AMD's library does not look at what vkAllocateMemory returns: refused, it gave back a context without memory, and the first
dispatch crashed. A stand-in library that does the same is made through vk_fsr4.cpp's own `create`, with fsr4_models.h's
create_attempt, against a stand-in driver:
- a refused allocation: the context is destroyed, none is returned, and the next creation with memory there succeeds;
- the memory types the GPU does not cache (AMD's device-coherent ones) are taken out of every memory requirements query,
  but not where nothing else is left; a device without such types gets the driver's own functions;
- vk_fsr4.cpp hands the library this device_proc, with its shader tuning and without, and does not blame the Lite model.
Control: without the look at the refusals the first case must fail.

python -I -B tests/test_fsr4_memory.py --headers <Vulkan-Headers/include> [--cxx clang++]
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
#include <memory>
namespace mkwvk {
void logf(const char*, ...) {}
static PFN_vkVoidFunction VKAPI_CALL driver_proc(VkDevice, const char*);
static PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = driver_proc;
}
#include "gpu/vk/fsr4_memory.h"
#include "gpu/vk/fsr4_models.h"
#include "third_party/fidelityfx/api/include/ffx_api.h"

static int fails;
#define CHECK(x) do { if (!(x)) std::fprintf(stderr, "FAIL:%d: %s\n", __LINE__, #x), fails++; } while (0)

namespace mkwvk {
static bool short_of_memory;
static uint32_t type_bits = 0xff;
static VkResult VKAPI_CALL drv_allocate(VkDevice, const VkMemoryAllocateInfo*, const VkAllocationCallbacks*, VkDeviceMemory* m) {
    *m = VK_NULL_HANDLE;
    if (short_of_memory) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    *m = (VkDeviceMemory)(uintptr_t)1;
    return VK_SUCCESS;
}
template <class H> static void VKAPI_CALL drv_reqs(VkDevice, H, VkMemoryRequirements* r) { *r = {64, 16, type_bits}; }
template <class I> static void VKAPI_CALL drv_reqs2(VkDevice, const I*, VkMemoryRequirements2* r) { r->memoryRequirements = {64, 16, type_bits}; }
static void VKAPI_CALL drv_other() {}
static PFN_vkVoidFunction VKAPI_CALL driver_proc(VkDevice, const char* n) {
    const auto is = [n](const char* want) { return !std::strncmp(n, want, std::strlen(want)) &&
                                                   (!n[std::strlen(want)] || !std::strcmp(n + std::strlen(want), "KHR")); };
    if (is("vkAllocateMemory")) return (PFN_vkVoidFunction)&drv_allocate;
    if (is("vkGetImageMemoryRequirements")) return (PFN_vkVoidFunction)&drv_reqs<VkImage>;
    if (is("vkGetBufferMemoryRequirements")) return (PFN_vkVoidFunction)&drv_reqs<VkBuffer>;
    if (is("vkGetImageMemoryRequirements2")) return (PFN_vkVoidFunction)&drv_reqs2<VkImageMemoryRequirementsInfo2>;
    if (is("vkGetBufferMemoryRequirements2")) return (PFN_vkVoidFunction)&drv_reqs2<VkBufferMemoryRequirementsInfo2>;
    if (is("vkGetDeviceImageMemoryRequirements")) return (PFN_vkVoidFunction)&drv_reqs2<VkDeviceImageMemoryRequirements>;
    if (is("vkGetDeviceBufferMemoryRequirements")) return (PFN_vkVoidFunction)&drv_reqs2<VkDeviceBufferMemoryRequirements>;
    if (is("vkMissing")) return nullptr;
    return (PFN_vkVoidFunction)&drv_other;
}

// AMD's library: it allocates, looks at no result and says the context is made
static int alive;
static ffxReturnCode_t lib_create(ffxContext* out, ffxCreateContextDescHeader*, const ffxAllocationCallbacks*) {
    const auto allocate = (PFN_vkAllocateMemory)fsr4_memory::device_proc(VK_NULL_HANDLE, "vkAllocateMemory");
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    VkDeviceMemory m;
    allocate(VK_NULL_HANDLE, &ai, nullptr, &m);
    *out = &alive, alive++;
    return FFX_API_RETURN_OK;
}
static ffxReturnCode_t lib_destroy(ffxContext* c, const ffxAllocationCallbacks*) { return *c = nullptr, alive--, FFX_API_RETURN_OK; }
struct Library { decltype(&lib_create) create = lib_create; decltype(&lib_destroy) destroy = lib_destroy; };
struct Context { struct { ffxCreateContextDescHeader header{}; } upscale; ffxContext context = nullptr; };
static ffxReturnCode_t make(Context* c) {
    Library l;
@CREATE@
    return r;
}
static uint32_t bits_of(const char* name, bool two) {
    const PFN_vkVoidFunction f = fsr4_memory::device_proc(VK_NULL_HANDLE, name);
    VkMemoryRequirements2 r{};
    if (two) ((void(VKAPI_PTR*)(VkDevice, const void*, VkMemoryRequirements2*))f)(VK_NULL_HANDLE, nullptr, &r);
    else ((void(VKAPI_PTR*)(VkDevice, void*, VkMemoryRequirements*))f)(VK_NULL_HANDLE, nullptr, &r.memoryRequirements);
    return r.memoryRequirements.memoryTypeBits;
}
}  // namespace mkwvk

using namespace mkwvk;
int main() {
    Context c;
    short_of_memory = true;
    CHECK(make(&c) != FFX_API_RETURN_OK);
    CHECK(!c.context && alive == 0);
    CHECK(fsr4_memory::refused.load() == 1);
    short_of_memory = false;
    CHECK(make(&c) == FFX_API_RETURN_OK);   // (an earlier refusal is not held against it)
    CHECK(c.context && alive == 1);

    VkPhysicalDeviceMemoryProperties mp{};
    mp.memoryTypeCount = 8;
    fsr4_memory::init(mp);
    CHECK(fsr4_memory::device_proc(VK_NULL_HANDLE, "vkGetImageMemoryRequirements") == driver_proc(VK_NULL_HANDLE, "vkGetImageMemoryRequirements"));
    mp.memoryTypes[4].propertyFlags = mp.memoryTypes[5].propertyFlags =
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD | VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD;
    fsr4_memory::init(mp);
    const struct { const char* name; bool two; } queries[] = {
        {"vkGetImageMemoryRequirements", false}, {"vkGetBufferMemoryRequirements", false},
        {"vkGetImageMemoryRequirements2", true}, {"vkGetImageMemoryRequirements2KHR", true},
        {"vkGetBufferMemoryRequirements2", true}, {"vkGetBufferMemoryRequirements2KHR", true},
        {"vkGetDeviceImageMemoryRequirements", true}, {"vkGetDeviceImageMemoryRequirementsKHR", true},
        {"vkGetDeviceBufferMemoryRequirements", true}, {"vkGetDeviceBufferMemoryRequirementsKHR", true}};
    for (const auto& q : queries) {
        type_bits = 0xff;
        CHECK(bits_of(q.name, q.two) == 0xcf);
        type_bits = 0x30;   // (nothing else to take)
        CHECK(bits_of(q.name, q.two) == 0x30);
    }
    CHECK(!fsr4_memory::device_proc(VK_NULL_HANDLE, "vkMissing"));
    CHECK(fsr4_memory::device_proc(VK_NULL_HANDLE, "vkCreateImage") == (PFN_vkVoidFunction)&drv_other);
    return fails ? 1 : 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--headers", type=Path, required=True)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    fsr4 = (ROOT / "gpu/vk/vk_fsr4.cpp").read_text(encoding="utf-8")
    load = block(fsr4, "bool load() {", where="vk_fsr4.cpp")
    if "VkDeviceContext{dev.device, dev.physical, &fsr4_memory::device_proc}" not in load:
        raise SystemExit("load() does not hand AMD's library fsr4_memory::device_proc")
    if "fsr4_memory::init(dev.memory);" not in load:
        raise SystemExit("load() does not look for the uncached memory types")
    if "= fsr4_memory::device_proc(d, name);" not in block(fsr4, "PFN_vkVoidFunction VKAPI_CALL device_proc(VkDevice d, const char* name) {",
                                                           where="vk_fsr4.cpp"):
        raise SystemExit("the tuning's device_proc does not go through fsr4_memory's")
    make = block(fsr4, "std::shared_ptr<Context> make_context(uint32_t w,", where="vk_fsr4.cpp")
    if "!fsr4_memory::refused.load() && effective == FSR4_MODEL_LITE" not in make:
        raise SystemExit("a refused allocation is taken for a fault of the Lite model")
    create = between(make, "    const auto create = [&](ffxContext* out)", "    // (not for want of memory")
    counted = "refused.fetch_add(1);"
    header = (ROOT / "gpu/vk/fsr4_memory.h").read_text(encoding="utf-8")
    if header.count(counted) != 1:
        raise SystemExit("fsr4_memory.h: the refusals' count is not where this check looks for it")
    with tempfile.TemporaryDirectory(prefix="fsr4-memory-") as folder:
        for name, text, passes in (("real", header, True), ("uncounted", header.replace(counted, ""), False)):
            (Path(folder) / "fsr4_memory.h").write_text(text, encoding="utf-8")
            source, exe = Path(folder) / f"{name}.cpp", Path(folder) / f"{name}.exe"
            source.write_text(FIXTURE.replace("@CREATE@", create).replace('"gpu/vk/fsr4_memory.h"', '"fsr4_memory.h"'), encoding="utf-8")
            # (Linux: the renderer's windows.h, host/posix's, before AMD's headers, whose __declspec it gives clang a meaning for)
            posix = [] if os.name == "nt" else ["-include", str(ROOT / "host/posix/windows.h")]
            subprocess.run([args.cxx, "-std=c++20", *posix, "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                            "-Wno-cast-function-type", "-I" + folder, "-I" + str(ROOT), "-I" + str(args.headers), str(source),
                            "-o", str(exe)], check=True)
            done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            if passes and done.returncode:
                raise SystemExit(done.stderr)
            if not passes and not done.returncode:
                raise SystemExit("the control that does not count the refusals passed")
    print("PASS: FSR 4 without memory is no context, and its memory is cached where the card has such (control)")


if __name__ == "__main__":
    main()
