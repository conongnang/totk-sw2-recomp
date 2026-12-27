"""TotK's movies where their networks are left out (AMD's RX 6000 and older): the picture still reaches the image the game shows.

A movie's frame (issue 25: sound and subtitles over black) is made by the game's movie library in RGBA16F images:

    32649ae795e930f9   no network: writes the picture, 1920x1080
    ten networks       716ebbb2bb599f67 writes it cleaned, 1920x1080; 6ed1fc014dc947c5 writes that at 3840x2160; the other
                       eight write storage buffers alone
    1afdbe0f53c0184f   no network: dithers the 3840x2160 image into the one drawn

upscale_stub turned both image networks away, so the dither read an image nothing had written: 716ebbb2bb599f67's output is no
larger than its input, and 6ed1fc014dc947c5's only texture is also in its first image slot, where the pass before left it.

upscale_stub and movie_upscale are cut out of gpu/vk/vk_draw.cpp and run over that frame twice, with the slot counts of the
programs' control sections and the bindings a run logged (stale ones included), against a stand-in driver that follows which
picture each image holds. Checked:
  - the 3840x2160 image holds the frame's picture when the dither reads it, by the shader or, without push descriptors, the blit;
  - the shader's view, its pipeline and the image are of one format (movie_upscale.comp's RGBA16F build, recipes.toml);
  - the networks that write no image are still left to the caller, and so is any other program with the same bindings;
  - no movie is taken for the 3D scene: not offered to the temporal upscaler, the mods' depth test or frame generation;
  - each stand-in is logged once.

python -I -B tests/test_totk_movie_stand_in.py [--source gpu/vk/vk_draw.cpp] [--cxx clang++]     No SDK, no GPU.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves this folder off the path)
from srccut import block   # noqa: E402
from test_upscale_fallback import ENV_ON_H, PREFIX, ROOT   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

# (the Vulkan and NVN declarations of the generic fallback's check, without its own two textures and what goes with them)
TYPES = PREFIX[:PREFIX.index("Texture src, dst;")]

DRIVER = r'''
#include <cstdarg>
#include <map>
using VkPipeline = uintptr_t; using VkPipelineLayout = uintptr_t; using VkSampler = uintptr_t;
constexpr uintptr_t VK_NULL_HANDLE = 0;
constexpr int VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET = 35, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 1,
              VK_DESCRIPTOR_TYPE_STORAGE_IMAGE = 3, VK_PIPELINE_BIND_POINT_COMPUTE = 1, VK_SHADER_STAGE_COMPUTE_BIT = 32;
struct VkDescriptorImageInfo { VkSampler sampler; VkImageView imageView; VkImageLayout imageLayout; };
struct VkWriteDescriptorSet {
    int sType; const void* pNext; uintptr_t dstSet; uint32_t dstBinding, dstArrayElement, descriptorCount; int descriptorType;
    const VkDescriptorImageInfo* pImageInfo;
};
enum class ViewUse { Sample, Storage };
#define CHECK(x) do { if (!(x)) { printf("FAIL: line %d: %s\n", __LINE__, #x); exit(3); } } while (0)

// The images of a movie's frame by the handles bound: the addresses, sizes and NVN formats of a run's log
constexpr uint64_t A = 0x10001428600ull, B = 0x10000348400ull;   // (A is two images: the picture, and the doubled one over it)
enum Handle { FILLER = 1, PICTURE, CHROMA, CLEANED, DOUBLED, HANDLES };
struct Image { uint64_t gpu; int format; VkFormat vk; unsigned w, h; };
const Image images[HANDLES] = {{}, {0x102aa75a00ull, 0x25, 37, 4, 4}, {A, 0x29, 97, 1920, 1080}, {0x1000021c200ull, 0x0d, 16, 960, 540},
                               {B, 0x29, 97, 1920, 1080}, {A, 0x29, 97, 3840, 2160}};
Texture textures[HANDLES];
int holds[HANDLES];   // (the frame whose picture each image holds; 0: none)
unsigned doubled_w = 3840, doubled_h = 2160;
static int index_of(const Texture* t) { CHECK(t > textures && t < textures + HANDLES); return int(t - textures); }

struct { VkPhysicalDevice physical{}; bool push_descriptor = true; } dev;
uint32_t tex_slots = 0, img_slots = 0;
void cs_slot_counts(const NvnState&, uint32_t* t, uint32_t* i) { *t = tex_slots, *i = img_slots; }
bool texture_of(int h, nvn_tex* t, nvn_view* v, bool* hv) {
    CHECK(h > 0 && h < HANDLES);
    *t = {}, *v = {}, *hv = false;
    t->gpu = images[h].gpu, t->serial = 100 + h, t->d.format = images[h].format;
    t->d.width = h == DOUBLED ? doubled_w : images[h].w, t->d.height = h == DOUBLED ? doubled_h : images[h].h;
    return true;
}
Texture* texture_get(const nvn_tex* t, bool) { return &textures[t->serial - 100]; }
void vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice, VkFormat, VkFormatProperties* p) { p->optimalTilingFeatures = 31; }
void end_pass(VkCommandBuffer) {}
void full_barrier(VkCommandBuffer) {}
void descriptors_disturbed() {}
bool dump_on() { return false; }
void dump_image(VkCommandBuffer, Texture*, unsigned, unsigned, const char*) {}
int written = -1;   // (the image the pass drew, until texture_written says so)
void texture_written(Texture* t) { CHECK(index_of(t) == written); written = -1; }
static void copied(int from, int to) {
    CHECK(from != to && written < 0);
    holds[to] = holds[from], written = to;
    for (int h = 1; h < HANDLES; h++)
        if (h != to && images[h].gpu == images[to].gpu) holds[h] = 0;   // (the same memory: that image's picture is gone)
}
int blits = 0, dispatches = 0;
void vkCmdBlitImage(VkCommandBuffer, VkImage a, VkImageLayout, VkImage b, VkImageLayout, uint32_t, const VkImageBlit* r, VkFilter) {
    const Texture &s = textures[a], &d = textures[b];
    CHECK(r->srcOffsets[1].x == (int32_t)s.width && r->srcOffsets[1].y == (int32_t)s.height);
    CHECK(r->dstOffsets[1].x == (int32_t)d.width && r->dstOffsets[1].y == (int32_t)d.height);
    copied((int)a, (int)b), blits++;
}
// (views: the handle, and the format asked for in the high half)
VkImageView texture_view_of(uint32_t h, VkImageViewType, ViewUse, VkFormat as, Texture** t, uint32_t* level) {
    *t = &textures[h], *level = 0;
    return (VkImageView)h | (VkImageView)(as ? as : textures[h].format) << 32;
}
VkPipeline movie_upscale_pipe = 37, movie_upscale_rgba_pipe = 97;   // (named by the format each one's shader stores)
VkPipelineLayout movie_upscale_layout = 1;
VkSampler movie_upscale_linear = 2;
bool movie_upscale_init() { return true; }
VkPipeline bound = 0;
VkImageView sampled = 0, stored = 0;
uint32_t pushed[2]{};
void vkCmdBindPipeline(VkCommandBuffer, int, VkPipeline p) { bound = p; }
static void push_set(VkCommandBuffer, int, VkPipelineLayout, uint32_t, uint32_t n, const VkWriteDescriptorSet* w) {
    CHECK(n == 2);
    sampled = w[0].pImageInfo->imageView, stored = w[1].pImageInfo->imageView;
}
void (*vkCmdPushDescriptorSetKHR)(VkCommandBuffer, int, VkPipelineLayout, uint32_t, uint32_t, const VkWriteDescriptorSet*) = push_set;
void vkCmdPushConstants(VkCommandBuffer, VkPipelineLayout, int, uint32_t, uint32_t, const void* p) { memcpy(pushed, p, 8); }
void vkCmdDispatch(VkCommandBuffer, uint32_t x, uint32_t y, uint32_t) {
    const Texture& d = textures[(uint32_t)stored];
    CHECK((stored >> 32) == bound && d.format == bound);   // (view, shader and image: one format)
    CHECK(pushed[0] == d.width && pushed[1] == d.height && x == (d.width + 7) / 8 && y == (d.height + 7) / 8);
    copied((int)(uint32_t)sampled, (int)(uint32_t)stored), dispatches++;
}
int said_716 = 0, said_6ed = 0;
void logf(const char* f, ...) {
    char s[512];
    va_list ap;
    va_start(ap, f), vsnprintf(s, sizeof s, f, ap), va_end(ap);
    said_716 += strstr(s, "716ebbb2bb599f67") != nullptr, said_6ed += strstr(s, "6ed1fc014dc947c5") != nullptr;
}
// What takes the 3D scene: all of it on in the "takers" case, and none of it may be given a movie
bool takers = false;
int taken = 0;
bool temporal_wanted() { return takers; }
bool temporal_spatial() { return takers; }
bool scene_rgba16f() { return takers; }
bool world_depth_wanted() { return takers; }
bool scene_takers_no_engine() { return takers; }
bool temporal_sharpen_pair(VkFormat, VkFormat) { return true; }
void temporal_note_picture(const Texture*, uint32_t) { taken++; }
void temporal_world_depth(VkCommandBuffer, bool, const Texture*, const Texture*, uint32_t) { taken++; }
bool temporal_rejected_network(VkCommandBuffer, uint64_t, Texture*, const nvn_tex*, Texture*, const nvn_tex*) { taken++; return true; }
namespace fsr3_inputs { bool wanted() { return takers; } }
bool skip_tail_on() { return takers; }
void skip_tail_note_upscale(uint64_t, uint64_t) { taken++; }
namespace upscale_route { enum class Route { Network, StandIn, Blit, Engine, Stretch }; }
namespace upscaler_rows { enum { GAME = 0 }; }
void route_publish(upscale_route::Route, bool, const Texture*, const Texture*, uint32_t, int = 0, bool = false) { taken += takers; }
bool gameplay_network(uint64_t key) { return key == 0xfd029a317a9a4b94ull || key == 0x9dc98871eb7fc101ull; }
VkImageView texture_view(Texture*, const nvn_tex*, const nvn_view*, VkImageViewType, ViewUse, VkFormat*, VkFormat = 0) { CHECK(false); return 0; }
bool typed_upscale(VkCommandBuffer, VkImageView, VkImageView, Texture*, uint32_t, uint64_t, const char*, bool) { CHECK(false); return false; }
bool fixed_share_upscale(VkCommandBuffer, VkImageView, VkImageView, const Texture*, Texture*) { CHECK(false); return false; }
thread_local Texture *stub_picture = nullptr, *stub_input = nullptr;
'''

CASES = r'''
constexpr uint64_t CLEAN = 0x716ebbb2bb599f67ull, DOUBLE = 0x6ed1fc014dc947c5ull, DOUBLE_2 = 0xbf441a181af6af68ull;
NvnState state;
static void bind(std::initializer_list<int> tex, std::initializer_list<int> img) {   // (the rest stays as the passes before left it)
    int i = 0;
    for (int h : tex) state.tex[5][i++] = h;
    i = 0;
    for (int h : img) state.img[5][i++] = h;
}
static bool run(uint64_t key, uint32_t nt, uint32_t ni) {
    tex_slots = nt, img_slots = ni;
    const bool drew = upscale_stub((VkCommandBuffer)1, state, key);
    CHECK(written < 0);
    CHECK(!stub_picture && !stub_input);   // (what dispatch gives frame generation, Sharpness and the mods)
    return drew;
}
static void first_pass(int frame) {   // (32649ae795e930f9, which translates: the picture is in the first image)
    bind({FILLER, FILLER, CHROMA}, {PICTURE});
    holds[PICTURE] = frame, holds[DOUBLED] = 0;
}
/// The frame's networks, in the order they are dispatched, then what 1afdbe0f53c0184f reads
static int movie_frame(int frame, uint64_t clean, uint64_t twice) {
    first_pass(frame);
    bind({FILLER, PICTURE}, {});
    CHECK(!run(0x5342bd5d1a146fa1ull, 2, 0));
    for (uint64_t k : {0x22f1a4b16579c372ull, 0xfe256ec233d144e5ull, 0x260a9d2e1ba42c51ull, 0xdbfcd3e40506d619ull,
                       0x3b6793dc3278abb9ull, 0x0239089da22ee166ull, 0x2ed333e8377985f4ull})
        CHECK(!run(k, 0, 0));
    bind({FILLER, PICTURE, CHROMA, FILLER, PICTURE}, {CLEANED});
    const bool cleaned = run(clean, 5, 1);
    bind({CLEANED}, {CLEANED, DOUBLED});   // (slot 1 of the textures still holds the image under the output: past this program's one)
    const bool doubled = run(twice, 1, 2);
    if (!cleaned || !doubled)
        printf("frame %d: %016llx %s, %016llx %s\n", frame, (unsigned long long)clean, cleaned ? "drawn" : "turned away",
               (unsigned long long)twice, doubled ? "drawn" : "turned away");
    return holds[DOUBLED];
}
int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "smaller-double") doubled_w = 1920, doubled_h = 1080;
    for (int h = 1; h < HANDLES; h++) {
        Texture& t = textures[h];
        t.image = (VkImage)h, t.format = images[h].vk;
        t.width = h == DOUBLED ? doubled_w : images[h].w, t.height = h == DOUBLED ? doubled_h : images[h].h;
        state.tex[5][h] = FILLER;
    }
    for (int i = 0; i < 16; i++) state.tex[5][i] = FILLER;
    takers = mode == "takers";
    if (mode == "blit") dev.push_descriptor = false;
    if (mode == "other-program") {   // (the same shapes under other keys: no movie of TotK's, turned away as before)
        CHECK(movie_frame(1, 0x1111111111111111ull, 0x2222222222222222ull) == 0 && !blits && !dispatches);
        printf("PASS: %s\n", mode.c_str());
        return 0;
    }
    const uint64_t twice = mode == "double-2" || mode == "smaller-double" ? DOUBLE_2 : DOUBLE;
    for (int frame = 1; frame <= 2; frame++) {
        const int seen = movie_frame(frame, CLEAN, twice);
        if (seen != frame) {
            printf("RED: %s: frame %d: the image the game dithers and shows holds %s\n", mode.c_str(), frame,
                   seen ? "another frame's picture" : "no picture: a black movie");
            return 7;
        }
    }
    CHECK(mode == "blit" ? blits == 4 && !dispatches : dispatches == 4 && !blits);
    CHECK(taken == 0);
    CHECK(said_716 == 1 && said_6ed == (twice == DOUBLE ? 1 : 0));
    printf("PASS: %s\n", mode.c_str());
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", type=Path, default=ROOT / "gpu/vk/vk_draw.cpp")
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    draw = args.source.read_text(encoding="utf-8")
    cut = [block(draw, marker) for marker in ("static bool fixed_share_network(uint64_t key)", "static bool totk_movie_network(uint64_t key)",
                                              "bool movie_upscale(VkCommandBuffer cmd", "bool upscale_stub(")
           if marker in draw or "totk_movie" not in marker]   # (before the fix there was none: its cases fail, not the cut)
    failed = []
    with tempfile.TemporaryDirectory(prefix="totk-movie-") as tmp:
        source, exe = Path(tmp) / "check.cpp", Path(tmp) / "check.exe"
        source.write_text(TYPES + DRIVER + "\n".join(cut) + CASES, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-include", ENV_ON_H, "-UNDEBUG", str(source), "-o", str(exe)], check=True)
        for case in ("movie", "double-2", "smaller-double", "blit", "takers", "other-program"):
            if subprocess.run([str(exe), case]).returncode:
                failed.append(case)
    if failed:
        sys.exit("FAIL: " + ", ".join(failed))
    # The shader behind the RGBA16F pipeline stores RGBA16F, and that pipeline is made of it
    shaders = ROOT / "gpu/vk/shaders"
    row = re.search(r'\{ name = "movie_upscale_rgba_comp", source = "movie_upscale\.comp",[^}]*defines = \["MOVIE_RGBA16F"\] \}',
                    (shaders / "recipes.toml").read_text(encoding="utf-8"))
    stores = re.search(r"#ifdef MOVIE_RGBA16F\nlayout\(binding = 1, rgba16f\).*?#else\nlayout\(binding = 1, rgba8\)",
                       (shaders / "movie_upscale.comp").read_text(encoding="utf-8"), re.S)
    made = "make(BUILTIN_SPV(MOVIE_UPSCALE_RGBA_COMP_SPV), movie_upscale_rgba_pipe);" in block(draw, "static bool movie_upscale_init() {")
    if not (row and stores and made):
        sys.exit("FAIL: the RGBA16F pipeline's shader: recipe %s, its image's format %s, its pipeline %s" %
                 tuple("right" if x else "WRONG" for x in (row, stores, made)))
    print("PASS: the RGBA16F pipeline is movie_upscale.comp's RGBA16F build")


if __name__ == "__main__":
    main()
