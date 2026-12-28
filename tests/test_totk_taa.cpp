// fix/taa's decisions (gpu/vk/totk_taa.h; no game, no GPU): which uniform block is TotK's scene camera, which engines run
// before its bloom, and the viewport jitter's arithmetic against the chain's own unjitter (dlss_math.h).
#include "../gpu/vk/totk_taa.h"
#include "../gpu/vk/dlss_math.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), failures++;
}

// A camera block as TotK's scene draws bind it (vertex stage, NVN binding 1): sead's perspective projection at 0x70 for a
// w x h target with a vertical field of view of fov radians, near n and far f, its size at 0x120
static void block(float* c, uint32_t w, uint32_t h, float fov = 0.87f, float n = 0.5f, float f = 10000.0f) {
    std::memset(c, 0, totk_taa::kCameraBytes);
    float* p = c + 0x70 / 4;
    const float t = 1.0f / std::tan(fov * 0.5f);
    p[0] = t * (float)h / (float)w, p[5] = t;
    p[10] = -(f + n) / (f - n), p[11] = -2.0f * f * n / (f - n);
    p[14] = -1.0f;
    c[0x120 / 4] = (float)w, c[0x124 / 4] = (float)h;
}

int main() {
    using namespace totk_taa;
    const char* oot = "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";
    check(is_totk("6fc84352f8ff29908d3e708f11be183a9593c8e6"), "TotK NS2E by its build id");
    check(!is_totk(oot) && !is_totk(nullptr) && !is_totk(""), "not another game, not an unknown build");

    // (the scene camera's block)
    float c[kCameraBytes / 4];
    block(c, 2560, 1440);
    check(camera_block(c, 2560, 1440), "the scene camera of a 2560x1440 scene");
    check(!camera_block(c, 1280, 720), "not for a target of another size (0x120 holds the scene's)");
    block(c, 3440, 1440);
    check(camera_block(c, 3440, 1440), "an ultrawide scene's camera");
    block(c, 2560, 1440);
    c[0x70 / 4 + 14] = 0.0f, c[0x70 / 4 + 15] = 1.0f;
    check(!camera_block(c, 2560, 1440), "not an orthographic one (the shadow cascades)");
    block(c, 2560, 1440);
    c[0x70 / 4 + 0] *= 1.5f;
    check(!camera_block(c, 2560, 1440), "not one of another aspect (the inventory's model view)");
    block(c, 2560, 1440);
    c[0x124 / 4] = 720.0f;
    check(!camera_block(c, 2560, 1440), "not one whose size is not the target's (a dynamic-resolution step)");
    check(!camera_block(nullptr, 2560, 1440) && !camera_block(c, 0, 1440), "nothing from no block or no size");

    // (the engines that run before the bloom)
    namespace ur = mkwvk::upscaler_rows;
    for (int m : std::initializer_list<int>{ur::DLSS, ur::DLAA, ur::FSR3, ur::FSR4, ur::FSR4_AA, ur::XESS, ur::XESS_AA, ur::SGSR2})
        check(pre_bloom_mode(m), "an engine of the chain runs before TotK's bloom");
    for (int m : std::initializer_list<int>{ur::GAME, ur::OFF, ur::MAKO, 99}) check(!pre_bloom_mode(m), "the game's own, Off and MAKO do not");

    // (the bloom's first pass: frame 3600 of run taa-base at Lookout Landing, a 2560x1440 scene)
    check(!bloom_start(false, 2560, 1280, 1), "not the half-size copy of the scene (the refraction's)");
    check(bloom_start(false, 2560, 640, 1), "the bloom's first pass, 640x360");
    check(!bloom_start(true, 2560, 640, 1), "once a frame");
    check(!bloom_start(false, 2560, 2560, 1), "not the window's copy or a full-size reader");
    check(!bloom_start(false, 2560, 640, 0), "not a draw with no colour target");
    check(!bloom_start(false, 2560, 0, 1) && !bloom_start(false, 0, 640, 1), "not without sizes");

    // (the scale to the picture, TotK's FXAA draw: branch-dynres.md)
    check(scale_draw(1, true, 2880, 3840), "a 2880x1616 scene's FXAA into the 3840x2160 picture");
    check(!scale_draw(1, true, 3840, 3840), "not the in-place FXAA at 100 %");
    check(!scale_draw(1, false, 2880, 3840) && !scale_draw(2, true, 2880, 3840), "not the scene itself, not two targets");
    check(!scale_draw(1, true, 2880, 640), "not the bloom");

    // (a scene drawn into its whole targets only)
    const float whole[4] = {0, 0, 2560, 1440}, none[4] = {0, 0, 0, 0}, part[4] = {0, 0, 1712, 968}, off[4] = {8, 0, 2560, 1440};
    check(whole_viewport(whole, 2560, 1440) && whole_viewport(none, 2560, 1440), "the whole target, or no viewport set");
    check(!whole_viewport(part, 2560, 1440), "not a 67 % scene in the top left of full-size targets");
    check(!whole_viewport(off, 2560, 1440), "not a moved viewport");

    // (native only for now)
    check(native_scene(2560, 1440, 2560, 1440), "a scene as large as the picture");
    check(native_scene(2560, 1440, 0, 0), "the scene's own size while the picture's is not known");
    check(!native_scene(1920, 1080, 2560, 1440), "not a smaller scene (no upscaling yet)");
    check(!native_scene(0, 0, 2560, 1440), "not no scene");

    // (the jitter: the same sequence as the chain's other engines, covering the pixel)
    float sum[2] = {0, 0};
    for (uint64_t f = 0; f < 8; f++) {
        float a[2], b[2];
        jitter_pixels(f, 8, a);
        dlss_jitter_pixels((unsigned)f, 8, b);
        check(a[0] == b[0] && a[1] == b[1], "the Halton (2, 3) phases of dlss_math");
        check(a[0] >= -0.5f && a[0] < 0.5f && a[1] >= -0.5f && a[1] < 0.5f, "within the pixel");
        sum[0] += a[0], sum[1] += a[1];
    }
    check(std::fabs(sum[0]) < 0.5f && std::fabs(sum[1]) < 0.5f, "centred over a sequence");
    float p8[2], p0[2];
    jitter_pixels(8, 8, p8), jitter_pixels(0, 8, p0);
    check(p8[0] == p0[0] && p8[1] == p0[1], "it repeats after its phases");

    // (pixels to clip and back, as the chain turns the camera's jitter into render pixels for the engine)
    const float px[2] = {0.25f, -0.375f};
    float clip[2], back[2];
    clip_from_pixels(px, 2560, 1440, clip);
    mkwvk::dlss_math::jitter_to_pixels(clip, 2560, 1440, back);
    check(std::fabs(back[0] - px[0]) < 1e-6f && std::fabs(back[1] - px[1]) < 1e-6f, "clip_from_pixels is jitter_to_pixels' inverse");

    // (the camera given the viewport's offset reads back as that jitter where the chain reads it, and its unjitter gives the
    // game's camera back)
    block(c, 2560, 1440);
    float proj[16], game[16];
    std::memcpy(proj, c + 0x70 / 4, sizeof proj), std::memcpy(game, proj, sizeof game);
    jitter_matrix(proj, clip);
    check(std::fabs(-proj[2] - clip[0]) < 1e-7f && std::fabs(-proj[6] - clip[1]) < 1e-7f,
          "the projection carries it where the chain reads it (-P[0][2], -P[1][2])");
    mkwvk::dlss_math::unjitter(proj, clip);
    bool same = true;
    for (int i = 0; i < 16; i++) same &= std::fabs(proj[i] - game[i]) < 1e-6f;
    check(same, "the chain's unjitter gives the game's projection back");

    // (a point drawn with the jittered camera lands where the viewport's move puts it: content moved by px pixels, x right
    // and y down in the target, whose rows run from clip y = +1 at the top)
    const float view_point[4] = {3.0f, -2.0f, -40.0f, 1.0f};
    const auto ndc = [&](const float* m, float out[2]) {
        float r[4];
        for (int i = 0; i < 4; i++) r[i] = m[i * 4] * view_point[0] + m[i * 4 + 1] * view_point[1] + m[i * 4 + 2] * view_point[2] +
                                           m[i * 4 + 3] * view_point[3];
        out[0] = r[0] / r[3], out[1] = r[1] / r[3];
    };
    float a[2], b[2];
    std::memcpy(proj, game, sizeof proj);
    ndc(game, a);
    jitter_matrix(proj, clip);
    ndc(proj, b);
    const float to_x = (b[0] - a[0]) * 0.5f * 2560.0f, to_y = -(b[1] - a[1]) * 0.5f * 1440.0f;
    check(std::fabs(to_x - px[0]) < 1e-3f && std::fabs(to_y - px[1]) < 1e-3f, "the camera moves the content as the viewport does");
    float vx = 0.0f, vy = 1440.0f;
    jitter_viewport(vx, vy, px);
    check(vx == px[0] && vy == 1440.0f + px[1], "the viewport moves by the pixels");

    // (fix/taa2: the effects point, before the particles after the fog and cloud composite; held kSteady frames first)
    check(point_from(nullptr) == Point::Effects && point_from("") == Point::Effects && point_from("effects") == Point::Effects,
          "the effects point by default");
    check(point_from("bloom") == Point::Bloom && point_from("0") == Point::Bloom, "=bloom: fix/taa's place");
    check(point_from("lighting") == Point::Lighting && point_from("2") == Point::Lighting, "=lighting: right after the lighting");
    // (one frame as the Switch 2 frame draws it after the G-buffer (run taa2-trace): the lighting with a depth of its own, the
    // sky and fog with the scene depth, the half-size layer's composite without depth, then the transparents with the scene
    // depth. The return: the draw the engine runs before)
    const auto frame = [](EffectsPoint& e, Point mode, uint64_t f, bool composite = true, bool gbuffer_after = false,
                          bool transparents = true) {
        int at = -1, i = 0;
        const auto d = [&](int n, Depth depth) {
            if (effects_draw(e, mode, f, n, depth) && at < 0) at = i;
            i++;
        };
        d(1, Depth::Scene), d(6, Depth::Scene);           // 0, 1: the depth prepass into the light target, the G-buffer
        d(1, Depth::Other);                               // 2: the lighting
        d(1, Depth::Scene);                               // 3: the sky and fog
        if (composite) d(1, Depth::None);                 // 4: the composite of the half-size layer
        if (transparents) d(1, Depth::Scene), d(1, Depth::Scene);   // 5, 6 (4, 5 without the composite): the transparents
        if (gbuffer_after) d(6, Depth::Scene);            // a G-buffer pass after them
        return at;
    };
    EffectsPoint e;
    uint64_t f = 100;
    for (uint32_t k = 0; k < kSteady; k++, f++)
        check(frame(e, Point::Effects, f) < 0, "not before the point has held kSteady frames");
    check(frame(e, Point::Effects, f++) == 5, "then before the first draw with the scene depth after the composite");
    check(frame(e, Point::Effects, f++) == 5, "and every frame after");
    check(frame(e, Point::Effects, f++, false) < 0, "a frame without a composite: at the bloom's start");
    effects_frame(e, f);
    check(e.steady == 0, "which starts the count again");
    for (uint32_t k = 0; k < kSteady; k++, f++) frame(e, Point::Effects, f);
    check(frame(e, Point::Effects, f++, true, true) == 5, "a frame with a G-buffer pass after the point ran there");
    check(frame(e, Point::Effects, f++) < 0 && e.steady == 0, "but it broke the point: the bloom's start again");
    for (uint32_t k = 0; k < kSteady; k++, f++) frame(e, Point::Effects, f);
    check(frame(e, Point::Effects, f++, true, false, false) < 0, "a frame with the composite and no transparents: nothing to run before");
    check(frame(e, Point::Effects, f++) == 5, "and it kept the count (its engine at the bloom's start took the same picture)");
    f += 5;
    check(frame(e, Point::Effects, f++) < 0, "frames without a scene (a menu) start the count again");
    EffectsPoint l;
    for (uint32_t k = 0; k < kSteady; k++, f++) frame(l, Point::Lighting, f);
    check(frame(l, Point::Lighting, f++) == 3, "=lighting: before the sky and fog, right after the lighting");
    EffectsPoint bl;
    for (uint32_t k = 0; k < kSteady + 5; k++, f++) check(frame(bl, Point::Bloom, f) < 0, "=bloom: never before it");
    EffectsPoint m;
    for (uint32_t k = 0; k < kSteady; k++, f++) frame(m, Point::Effects, f);
    check(!effects_draw(m, Point::Effects, f, 1, Depth::None), "the composite itself is not the point");
    check(!effects_draw(m, Point::Effects, f, 1, Depth::Other), "nor a draw with another depth");
    check(effects_draw(m, Point::Effects, f, 1, Depth::Scene), "the draw with the scene depth after it is");
    check(!effects_draw(m, Point::Effects, f, 1, Depth::Scene), "once a frame");

    // (issue 20: which draw of a frame the scene's camera and depth are taken from. A place whose frame starts with the
    // G-buffer (Hyrule Field), and one with a depth-only draw into the light target before it (Lookout Landing))
    constexpr int kD16 = 124, kD32 = 126;
    check(scene_depth_format(kD32) && scene_depth_format(130) && !scene_depth_format(kD16),
          "the scene's depth is a D32F one, not the lighting's own D16");
    int light = 0, other = 0, albedo = 0, old = 0;
    int scene_z = 0, light_z = 0;
    struct Draw { int* colors[6]; int n; int* depth; int format; };
    const Draw prepass{{&light}, 1, &scene_z, kD32}, gbuffer{{&albedo, &other, &light}, 3, &scene_z, kD32},
        lighting{{&light}, 1, &light_z, kD16}, sky{{&light}, 1, &scene_z, kD32};
    const auto noted = [&](std::initializer_list<Draw> frame, const int* known) {   // (the first draw taken: its number, or -1)
        int at = 0;
        for (const Draw& d : frame) {
            const int* c = d.n > 1 ? scene_among<int>(d.colors, d.n, known, &old) : d.colors[0];
            if (c && scene_depth_format(d.format)) return check(c == &light && d.depth == &scene_z, "the scene's own targets"), at;
            at++;
        }
        return -1;
    };
    check(noted({prepass, gbuffer, lighting, sky}, &light) == 0, "a depth-only draw into the light target, when there is one");
    check(noted({gbuffer, lighting, sky}, &light) == 0, "else the G-buffer's first draw, never the lighting's");
    check(noted({gbuffer, lighting, sky}, nullptr) == 2, "with the light target not known yet, the sky's draw");
    check(!scene_among<int>(gbuffer.colors, 2, &light, nullptr), "no target of a draw that does not write the light target");
    int* const unbound[2]{};
    check(!scene_among<int>(unbound, 2, nullptr, nullptr), "an unbound target is not an unknown scene");

    // (issue 29: the recording's jittered copy of the camera's block, asked for by every draw of the scene)
    const float here[2] = {0.25f, -0.125f}, there[2] = {0.25f, 0.125f};
    const uint8_t seen[4] = {1, 2, 3, 4}, moved[4] = {1, 2, 3, 5};
    CamCopy copy;
    check(!copy.of(0, 0, copy.clip) && !copy.stands(0, 0, copy.clip, 0, 0), "a recording starts with no copy");
    copy.addr = 0x1000, copy.n = 4, copy.updates = 7, copy.view = 9, copy.clip[0] = here[0], copy.clip[1] = here[1];
    copy.bytes.assign(seen, seen + 4), copy.on = true;
    check(copy.stands(0x1000, 4, here, 7, 9), "nothing changed: the copy stands, the block not read");
    check(copy.stands(0x1000, 2, here, 7, 9), "it serves a program that reads less of the block");
    check(!copy.of(0x1000, 5, here), "not one that reads more");
    check(!copy.of(0x2000, 4, here) && !copy.of(0x1000, 4, there), "nor another block, nor another frame's jitter");
    check(!copy.stands(0x1000, 4, here, 8, 9) && !copy.stands(0x1000, 4, here, 7, 10), "an update or a capture since: the block is read");
    check(copy.of(0x1000, 4, here) && copy.same(seen) && !copy.same(moved), "and the copy kept only with the same contents");

    if (failures) return std::printf("%d failed\n", failures), 1;
    std::printf("test_totk_taa: all passed\n");
    return 0;
}
