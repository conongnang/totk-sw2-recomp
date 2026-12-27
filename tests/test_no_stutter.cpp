// fix/nostutter's decisions (gpu/vk/no_stutter.h; no game, no GPU): the stage libraries on by default for TotK NS2E and
// while the build is not known, RX_VK_GPL deciding when set; and what a draw whose pipeline is not ready does.
#include "../gpu/vk/no_stutter.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %s\n", what), failures++;
}

int main() {
    using namespace no_stutter;
    const char* totk = "6fc84352f8ff29908d3e708f11be183a9593c8e6";
    const char* oot = "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";

    // (the switch's reading, longshot_env.h's rule)
    for (const char* off : {"", "0", "false", "OFF", " no ", "No\r\n"}) check(value_off(off), "reads as off");
    for (const char* on : {"1", "yes", "on", "2", "true"}) check(!value_off(on), "reads as on");

    // (the stage libraries: TotK's default, and the setup's preparation, which runs without the game module)
    check(totk_default(nullptr, totk), "on for TotK NS2E when unset");
    check(totk_default(nullptr, nullptr), "on while the build is not known (the preparation)");
    check(totk_default(nullptr, ""), "on with an empty build id");
    check(!totk_default(nullptr, oot), "off for another game when unset");
    check(!totk_default("0", totk), "RX_VK_GPL=0 turns them off for TotK");
    check(!totk_default("off", nullptr), "RX_VK_GPL=off turns them off in the preparation");
    check(totk_default("1", oot), "RX_VK_GPL=1 turns them on for another game");
    check(totk_or_unknown("6fc84352f8ff29908d3e708f11be183a9593c8e6\n"), "the id's 40 digits decide");
    check(!totk_or_unknown("6fc84352f8ff2990"), "a prefix of the id is not the id");

    // (the links of a frame: past the budget the next ones are the workers', and a new frame begins with all of it)
    LinkBudget links;
    check(!links.spent(7, 3.0), "a frame's first link is the draw's");
    links.spend(7, 2.9);
    check(!links.spent(7, 3.0), "so is one begun inside the budget");
    links.spend(7, 1.2);
    check(links.spent(7, 3.0), "past the budget a link is a worker's");
    check(!links.spent(7, 0.0) && !links.spent(7, -1.0), "RX_VK_LINK_BUDGET_MS=0: never");
    check(!links.spent(8, 3.0), "the next frame has its own budget");
    links.spend(9, 3.5);
    check(links.spent(9, 3.0) && links.used == 3.5, "nothing is carried over from the frame before");

    // (a draw whose pipeline is not ready and has none to draw with)
    Draw d;
    d.persistent = true;
    check(decide(d) == Unready::kSkip, "a draw on an earlier frame's picture is left out");
    d.persistent = false;
    check(decide(d) == Unready::kQuick, "a draw into a target made this frame is not left out (a baked tile drawn once)");
    for (int why = 0; why < 3; why++) {
        Draw m;
        m.persistent = true;
        (why == 0 ? m.writes_memory : why == 1 ? m.actor_turf : m.read_back) = true;
        check(decide(m) == Unready::kQuick, "memory writes, the turf pools and a target the CPU reads back get their pipeline");
        m.always_wait = true;
        check(decide(m) == Unready::kWait, "RX_VK_PIPE_SKIP=0 waits for every pipeline");
    }
    Draw w;
    w.persistent = true, w.always_wait = true;
    check(decide(w) == Unready::kWait, "RX_VK_PIPE_SKIP=0 waits even where it could leave out");
    Draw r;
    r.persistent = true, r.read_back = true;
    check(decide(r, false) == Unready::kSkip, "RX_VK_PIPE_READ_BACK=0: a read-back target's draw is left out, as before");

    // (an item's icon: the preview's depth buffer is an earlier frame's, the colour targets are not the frame before's)
    Pass icon;
    icon.colors = 2, icon.depth = true, icon.square_d32 = true;
    check(one_shot(icon), "an icon into an earlier item's colour targets is taken once");
    Pass fresh = icon;
    fresh.color_new = true, fresh.square_d32 = false;
    check(one_shot(fresh), "new colour targets beside an old depth buffer are taken once");
    Pass every = icon;
    every.color_recent = true;
    check(!one_shot(every), "a square pass drawn each frame is not");
    Pass cube = icon;
    cube.colors = 1;
    check(!one_shot(cube), "a rotating cube map's face, one colour target, is not");
    Pass finish = cube;
    finish.icon_depth = true;
    check(one_shot(finish), "a pass into one colour target with the depth target the icon's parts were drawn with is");
    finish.color_recent = true;
    check(!one_shot(finish), "such a pass into a target drawn each frame is not");
    Pass wide = icon;
    wide.square_d32 = false;
    check(!one_shot(wide), "an earlier frame's screen-shaped targets are not");
    Pass shadow = icon;
    shadow.colors = 0;
    check(!one_shot(shadow), "a depth-only pass is not");
    Draw i;
    i.persistent = true, i.one_shot = true;
    check(decide(i) == Unready::kQuick, "an icon's draw gets its pipeline");

    if (failures) return std::printf("%d failed\n", failures), 1;
    std::printf("PASS: no_stutter.h's decisions\n");
    return 0;
}
