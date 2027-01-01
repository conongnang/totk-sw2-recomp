#!/usr/bin/env python3
"""Every row the Insert menu shows in TotK acts there: the list of them, each with the file that reads it. No game, no
compiler.

The menu came with Ocarina of Time's rows. A row can be shown and do nothing in TotK: its hook sites are the other
game's, or its value goes to code that only the other game runs. Which rows are shown is worked out here as the game does
(a built-in mod with none of its hook sites here, or written for another build, is held back and its rows are not in the
menu: game/crates/api/src/loader/mod.rs native_not_here and start; `hideWhen`), and held to ACTS. So a new row, one of
Longshot's by a merge above all, fails here until someone has looked whether it does something in TotK:

  - it does: add it to ACTS, under the file that reads it and is run in TotK;
  - it does not: `hideWhen = "game.totk"` in its mod.toml, with why.
"""
import re
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOTK = "6fc84352f8ff29908d3e708f11be183a9593c8e6"
MODS = ROOT / "game" / "mods"

# By mod, the file that reads each row's value (or takes its press), and the rows
ACTS = {
    "audio": {
        "host/nn_audio.c": "audio_output volume mute_in_background",
        "game/crates/longshot-game/src/options_store.rs": "output_device",
        "host/pad_speaker.c": "pad_speaker_headphones pad_speaker_headphone_volume",
    },
    # (TotK's own cheats; the inventory, flight and the rest behind Enable cheats are Ocarina of Time's)
    "cheats": {
        "game/crates/cheat-code/src/builtin.rs": """
            cheat_health cheat_stamina cheat_sword_stamina cheat_battery cheat_temperature cheat_gloom cheat_stealth
            cheat_food_time cheat_damage cheat_weapon_charge cheat_bow_charge cheat_bow_rapid cheat_companions
            cheat_moon_jump cheat_speed cheat_glider cheat_dive cheat_jump cheat_run cheat_horse cheat_items
            cheat_shopping cheat_durability cheat_arrows cheat_food cheat_devices cheat_device_time cheat_device_limit
            cheat_amiibo cheat_time cheat_clock cheat_blood_moon cheat_map_shrines_caves cheat_map_shrines_roots
            cheat_map_caves cheat_map_towers cheat_map_temples cheat_map_villages cheat_map_places cheat_map_fields
            cheat_map_koroks cheat_map_tears cheat_map_fairies cheat_map_statues cheat_map_old_maps
            cheat_map_dispensers""",
    },
    "colour-vision": {"game/mods/colour-vision/src/*": "colour_vision"},
    "controls": {
        "game/crates/longshot-game/src/settings_now.rs": "layout_preset face_ab face_xy keyboard_layout",
        "host/totk_menu.c": "menu_mouse talk_mouse",
        "host/prompts.c": "button_prompts",
        "host/totk_camera.c": "mouse_camera invert_mouse_vertical invert_mouse_horizontal",
        "host/nn_hid.c": "mouse_sensitivity invert_camera_x invert_camera_y controller_in_background keyboard "
                         "stick_dead_zone stick_range",
        "host/pad_sdl.c": """
            vibration rumble_strength dualsense_hd_haptics totk_dualsense_triggers touchpad_map_pause touchpad_mouse dualsense_crisp_notes rumble_low_boost
            xbox_rumble_direct xbox_rumble_detail xbox_rumble_accents xbox_trigger_mix motion_controls
            motion_sensitivity_x motion_sensitivity_y invert_motion_x invert_motion_y motion_deadzone
            motion_server motion_server_pad""",
        "game/crates/api/src/settings/motion_server.rs": "motion_server_address",
        "game/crates/api/src/services/devices.rs": "test_vibration",
        "game/crates/api/src/services/settings_host.rs": "bindings_reset",
        "host/totk_quicksave.c": "quicksave_key quickload_key",
        # (the bindings, by their labels: what the host takes of the keys and the controller, host/nn_hid.c, host/pad_sdl.c)
        "game/crates/host-sys/src/bindings.rs": """
            bind_a bind_b bind_x bind_y bind_l bind_r bind_zl bind_zr bind_plus bind_minus bind_ls bind_rs bind_up
            bind_down bind_left bind_right bind_move_up bind_move_down bind_move_left bind_move_right bind_cam_up
            bind_cam_down bind_cam_left bind_cam_right""",
    },
    "crt": {"game/mods/crt/src/*": "crt_filter crt_lines"},
    "developer": {
        "gpu/vk/vk_framegen.cpp": "frame_pacing",
        "gpu/vk/vk_texture.cpp": "astc_as_rgba8",
        "gpu/vk/settings/intel.cpp": "intel_shader_compiles intel_quick_compute_builds",
        "game/crates/api/src/services/devices.rs": "save_pipeline_list",
        "gpu/vk/settings/replay_cache.cpp": "descriptor_reuse sampler_cache",
        "gpu/vk/settings/threads.cpp": "threaded_rendering game_queue_priority",
        "gpu/vk/vk_main.cpp": "present_queue robust_buffers",
    },
    "fov": {"host/totk_display.c": "field_of_view"},
    "fps-counter": {
        "game/mods/fps-counter/src/*": """
            fps_counter fps_counter_position fps_counter_size version_and_hardware_at_every_level vram_line
            textures_line draws_line dispatches_line render_passes_line draws_skipped_line texture_uploads_line
            pipelines_built_line gpu_slot_waits_line queue_submits_line write-backs_line cpu_and_gpu_lines
            render_lines""",
    },
    "gameplay": {
        "gpu/vk/vk_bug_report.cpp": "bug_report",
        "host/nn_vi.c": "game_speed",
        "host/nn_hid.c": "fast_forward_trigger fast_forward_speed",
        "host/background_pause.c": "pause_in_background",
        "game/crates/api/src/services/devices.rs": "nfc_tag tap_tag remove_tag scan_tag restart quit",
    },
    "graphics": {
        "gpu/vk/settings/settings.cpp": "anisotropic_filtering",
        "host/display.c": "fullscreen fullscreen_monitor",
        "gpu/vk/vk_main.cpp": "fullscreen_mode gpu_device",
        "host/nn_vi.c": "vsync frame_rate_cap frame_rate_cap_custom",
        "gpu/vk/vk_draw.cpp": "upscaling",
        "gpu/vk/settings/framegen.cpp": "frame_generation frame_generation_multiplier frame_generation_target "
                                        "frame_generation_by nvidia_reflex amd_anti-lag_2",
        "gpu/vk/vk_dlssg.cpp": "dlss_fg_through",
        "gpu/vk/vk_headset.cpp": "headset",
        "host/hos_main.c": "ultrawide",
        "host/nn_applet.c": "output_res handheld_profile",
        "game/crates/longshot-game/src/engine_rules.rs": "quality_preset",
        "gpu/vk/settings/reshade.cpp": "reshade_preset reshade_user_pick reshade_rescan",
        "gpu/vk/vk_dlss.cpp": "dlss dlss_model upscaler_fixed_exposure",
        "gpu/vk/vk_fsr4.cpp": "fsr4_model",
        # (the 3D's one size for the run: Render resolution, and Auto by the row over it)
        "game/crates/longshot-game/src/settings_now.rs": "dynamic_resolution",
        "host/totk_display.c": "resolution",
        "game/crates/api/src/services/settings_host.rs": "custom_output_size",
        "host/totk_fog.c": "fog_clarity",
        # (DLSS 5 draws over the picture of the Upscaler that runs, vk_temporal.cpp: TotK's too)
        "gpu/vk/settings/dlss5.cpp": """
            dlss5 dlss5_resolution dlss5_detail dlss5_colour dlss5_style dlss5_strengths dlss5_intensity
            dlss5_local_structure dlss5_local_tone dlss5_skin dlss5_auto_mask dlss5_highlight dlss5_model""",
        "host/totk_distance.c": "totk_draw_distance",
        "game/crates/api/src/services/settings_push.rs": "dlss5_preset",
        "host/totk_quality.c": "totk_shadow_resolution totk_shadow_range totk_grass_range totk_lod_steady",
    },
    "hdr": {
        "host/nn_vi.c": "hdr hdr_paper_white hdr_peak_brightness",
        "gpu/vk/vk_framegen.cpp": "hdr_contrast",
        "game/mods/hdr/src/lib.rs": "hdr_totk_tone_mapper",
    },
    "interface": {
        "host/nn_applet.c": "game_language",
        "gpu/vk/vk_lang.cpp": "menu_language",
        "game/crates/longshot-game/src/menu_input.rs": "menu_size menu_shortcut controller_menu_button compact_menu_key",
        "game/crates/longshot-game/src/ui.rs": "compact_menu menu_theme",
    },
    "mod-inspector": {"game/mods/mod-inspector/src/*": "overlay"},
}
# A page of the menu whose rows are all hidden in TotK, and a row of it: its link must go with them
EMPTY = {"cheats": "debug_tools", "discord_settings": "modsMaySet", "fog_settings": "fog_preset",
         "recordings": "record_input", "sim_turf_settings": "sim_turf_actor_preset"}


def load(path):
    return tomllib.loads(path.read_text(encoding="utf-8"))


def here(site):
    return TOTK[:8] in site.get("builds", {})


CORE = {s["name"] for s in load(ROOT / "game/sites/sites.toml")["site"] if here(s)}


def runs(folder, manifest):
    """Whether the mod runs in TotK, as the loader decides (native_not_here, sites_not_here, resolve.rs)."""
    builds = manifest.get("game", {}).get("builds", ["*"])
    own = load(folder / "sites.toml")["site"] if (folder / "sites.toml").exists() else []
    return (("*" in builds or TOTK in builds) and not (own and not any(map(here, own)))
            and all(s in CORE for s in manifest.get("sites", [])))


def hidden(row):
    """Whether a row is hidden in TotK whatever else is set. The ray tracing rows are by their capability, which the
    renderer gives in Ocarina of Time alone (gpu/vk/rt_offered.h, tests/test_rt_offered.py)."""
    terms = [t.strip() for t in row.get("hideWhen", "").split("||")]
    return "game.totk" in terms or "!game.oot" in terms or row.get("needs") == "rayTracing"


def shown_rows():
    out = {}
    for path in sorted(MODS.glob("*/mod.toml")):
        manifest = load(path)
        if runs(path.parent, manifest):
            rows = [s["id"] for s in manifest.get("settings", []) if "place" in s and not hidden(s)]
            if rows:
                out[path.parent.name] = rows
    return out


def sources(where):
    paths = [p for p in (ROOT.glob(where) if "*" in where else [ROOT / where]) if p.is_file()]
    return "\n".join(p.read_text(encoding="utf-8") for p in paths)


def main():
    bad = []
    shown = shown_rows()
    for mod in sorted(set(shown) | set(ACTS)):
        listed = [r for rows in ACTS.get(mod, {}).values() for r in rows.split()]
        now = shown.get(mod, [])
        bad += [f"{mod}: {r} is shown in TotK and not known to act there (this file's head says what to do)"
                for r in now if r not in listed]
        bad += [f"{mod}: {r} is listed as acting in TotK and not shown there" for r in listed if r not in now]
        bad += [f"{mod}: {r} is listed twice" for r in set(listed) if listed.count(r) > 1]
        for where, rows in ACTS.get(mod, {}).items():
            text = sources(where)
            names = {r: rf"\b(?:{re.escape(r)}|{re.escape(r.replace('-', '_'))})\b" for r in rows.split()}
            if mod == "controls":
                names |= {s["id"]: re.escape(f'"{s["label"]}"') for s in load(MODS / mod / "mod.toml")["settings"]
                          if s["type"] == "binding" and s["id"] in names}
            bad += [f"{mod}: {r} is not read in {where} any more" for r, n in names.items() if not re.search(n, text)]

    layout = (MODS / "menu/src/layout.ts").read_text(encoding="utf-8")
    placed = {}
    for path in MODS.glob("*/mod.toml"):
        manifest = load(path)
        for s in manifest.get("settings", []):
            if "place" in s:
                placed.setdefault(s["place"]["tab"], []).append((path.parent.name, s["id"]))
    for page, rows in placed.items():
        dead = not any(r in shown.get(mod, []) for mod, r in rows)
        link = re.search(rf'\{{ link: "{page}".*?\}}', layout, re.S)
        if dead and link and not page.startswith(("inv_", "ray_tracing")):
            if page not in EMPTY or f'shownWith: "{EMPTY[page]}"' not in link[0] or "whateverValue: true" not in link[0]:
                bad.append(f"the page {page} has no row in TotK, and its link shows without them (layout.ts shownWith)")

    host = (ROOT / "game/crates/api/src/services/settings_host.rs").read_text(encoding="utf-8")
    choices = re.search(r"const TOTK_DEAD_CHOICES[^;]*;(?=\n)", host)
    for key, dead in (("dlss", "6, 10"), ("pad_speaker_headphones", "1")):
        if not choices or f'("{key}", &[{dead}])' not in choices[0]:
            bad.append(f"{key}: its choices {dead} do nothing in TotK and are offered there (TOTK_DEAD_CHOICES)")

    # The guide's table lists the rows of these tabs that are shown, and no other (its order and its cells: the menu
    # mod's test, game/mods/menu/test/menu.test.ts)
    guide = (ROOT / "docs/user/graphics-and-controls.md").read_text(encoding="utf-8")
    table = guide[guide.index("| Tab | Option |"):].split("\n\n")[0].splitlines()[2:]
    listed = [line.split("|")[2].strip() for line in table]
    ours = {}
    for path in MODS.glob("*/mod.toml"):
        for s in load(path).get("settings", []):
            if s.get("place", {}).get("tab") in ("graphics", "audio", "gameplay", "controls", "controls_page", "nfc") \
                    and s["type"] != "binding" and s["id"] not in ("restart", "quit"):
                ours.setdefault(s["label"], []).append(s["id"] in shown.get(path.parent.name, []))
    bad += [f"the guide's table has no line for {label}" for label, on in ours.items() if any(on) and label not in listed]
    bad += [f"the guide's table has {label}, which TotK's menu does not show" for label, on in ours.items()
            if not any(on) and label in listed]

    if bad:
        print("\n".join(f"FAIL: {b}" for b in bad), file=sys.stderr)
        return 1
    print(f"The {sum(map(len, shown.values()))} rows shown in TotK are the ones known to act there")
    return 0


if __name__ == "__main__":
    sys.exit(main())
