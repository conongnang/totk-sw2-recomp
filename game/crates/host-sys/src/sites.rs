use core::ffi::c_int;

/// A C site callback of the host's.
pub type CSiteFn = unsafe extern "C" fn(*mut crate::Ctx) -> c_int;

/// The stand-in host's callback for every site: nothing done.
#[cfg(feature = "fake")]
unsafe extern "C" fn none(_: *mut crate::Ctx) -> c_int {
    0
}

macro_rules! site_fns {
    ($($(#[$m:meta])* $name:ident => $c:ident;)*) => {$(
        $(#[$m])*
        #[must_use]
        pub fn $name() -> CSiteFn {
            #[cfg(not(feature = "fake"))]
            {
                crate::ffi::$c
            }
            #[cfg(feature = "fake")]
            {
                none
            }
        }
    )*};
}

site_fns! {
    /// `zstd.stream`: the decode on the host's libzstd (host/hos_zstd.c).
    zstd_stream => hos_zstd_stream;
    /// `zstd.frames`: the whole-buffer decode (host/hos_zstd.c).
    zstd_frames => hos_zstd_frames;
    /// `present.eventPoll` and `present.eventPollLoop`: the game's present poll answered at once with the render thread,
    /// else the call made (host/nvn_native.c).
    present_event_poll => hos_site_present_event_poll;
    /// `frame.limiterWait`: the frame limiter's wait up to the frame before's upscale with HOS_FRAME_SKIP_TAIL, else the call
    /// made (host/nvn_native.c).
    frame_limiter_wait => hos_site_frame_limiter_wait;
    /// `present.pollSleep`: the next sleep counted as the present poll's (host/hos_thread.c).
    present_poll_sleep => hos_site_present_poll_sleep;
    /// `present.queueWait`: the presentation thread's idle wait watched (host/nvn_native.c).
    present_queue_wait => hos_site_present_queue_wait;
    /// `present.preAcquire`: the preview window published or swapped back (host/nvn_native.c).
    present_pre_acquire => hos_site_present_pre_acquire;
    /// `present.windowMade`: the call made, the window's owner recorded (host/nvn_native.c).
    present_window_made => hos_site_present_window_made;
    /// `output.nativeRebuild`: the native output's rebuild deferred while a detached output is published
    /// (host/nvn_native.c, which keeps that state).
    defer_native_output_rebuild => hos_defer_native_output_rebuild;
    /// `totk.bounceTest`: TotK's bounce test at its 60 fps value while the real-time step is on (host/totk_frame.c).
    totk_bounce => hos_site_totk_bounce;
    /// `totk.fontFrame`: the game's texts made to ask for their glyphs again after a change of the button prompts
    /// (host/totk_prompts_live.c).
    totk_font_frame => hos_site_totk_font_frame;
    /// `totk.glyphFind` and `totk.glyphAdd`: a button's glyph kept by the icon it shows now (host/totk_prompts_live.c).
    totk_glyph => hos_site_totk_glyph;
    /// `totk.layoutBuild`: the action prompt's layout and its archive found (host/totk_prompts_live.c).
    totk_layout_build => hos_site_totk_layout_build;
    /// `totk.layoutCalc`: the action prompt's buttons moved to the sides of the controls now (host/totk_prompts_live.c).
    totk_layout_calc => hos_site_totk_layout_calc;
    /// `totk.audioDrain`: TotK's audio thread back to its command ring after each list (host/totk_frame.c).
    totk_audio_drain => hos_site_totk_audio_drain;
    /// `totk.pickTargetCamera`: the object pick's target loaded, or 0 where the game would fault on it
    /// (host/totk_pick.c).
    totk_pick_camera => hos_site_totk_pick_camera;
    /// `totk.pickTargetB`: the same at the pick's second load (host/totk_pick.c).
    totk_pick_b => hos_site_totk_pick_b;
    /// `totk.pickTargetC`: the same at the pick's third load (host/totk_pick.c).
    totk_pick_c => hos_site_totk_pick_c;
    /// `totk.pickReadback`: the object pick's read-back texel logged with HOS_TOTK_PICK_LOG=1 (host/totk_pick.c).
    totk_pick_readback => hos_site_totk_pick_readback;
    /// `totk.abilityTarget`: an ability's target loaded, or 0 where the game would fault on it (host/totk_guards.c).
    totk_ability_target => hos_site_totk_ability_target;
    /// `totk.reportHandle`: the model scene's report handle loaded, or reset to -1 where the game would follow it out
    /// of its rows (host/totk_guards.c).
    totk_report_handle => hos_site_totk_report_handle;
    /// `totk.hitListEmpty`: a weapon's empty hit list sent to the game's count check, not its stale first item to the
    /// hit handler (host/totk_guards.c).
    totk_hit_list_empty => hos_site_totk_hit_list_empty;
    /// `totk.brokenVariant`: a destructible actor with every piece broken sent past the read of its first model variant
    /// (host/totk_guards.c).
    totk_broken_variant => hos_site_totk_broken_variant;
    /// `totk.shadowSize`: TotK's sun shadow map at the fixed Shadow resolution (host/totk_quality.c).
    totk_shadow_size => hos_site_totk_shadow_size;
    /// `totk.cameraInput`: the camera input update took the mouse (host/totk_camera.c).
    totk_camera_input => hos_site_totk_camera_input;
    /// `totk.cameraActivity`: a mouse step counted as camera input (host/totk_camera.c).
    totk_camera_activity => hos_site_totk_camera_activity;
    /// `totk.orbitBegin`: the free orbit's stick without the mouse (host/totk_camera.c).
    totk_orbit_begin => hos_site_totk_orbit_begin;
    /// `totk.orbitAngles`: the free orbit's final angles turned by the mouse (host/totk_camera.c).
    totk_orbit_angles => hos_site_totk_orbit_angles;
    /// `totk.aimStickY`: the aiming camera's stick y, the pad's share (host/totk_camera.c).
    totk_aim_stick_y => hos_site_totk_aim_stick_y;
    /// `totk.aimPitch`: the aiming camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_aim_pitch => hos_site_totk_aim_pitch;
    /// `totk.aimStickX`: the aiming camera's stick x, the pad's share (host/totk_camera.c).
    totk_aim_stick_x => hos_site_totk_aim_stick_x;
    /// `totk.aimYaw`: the aiming camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_aim_yaw => hos_site_totk_aim_yaw;
    /// `totk.finderStickY`: the Purah Pad camera's stick y, the pad's share (host/totk_camera.c).
    totk_finder_stick_y => hos_site_totk_finder_stick_y;
    /// `totk.finderPitch`: the Purah Pad camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_finder_pitch => hos_site_totk_finder_pitch;
    /// `totk.finderStickX`: the Purah Pad camera's stick x, the pad's share (host/totk_camera.c).
    totk_finder_stick_x => hos_site_totk_finder_stick_x;
    /// `totk.finderYaw`: the Purah Pad camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_finder_yaw => hos_site_totk_finder_yaw;
    /// `totk.abilityStickX`: the ability camera's stick x, the pad's share (host/totk_camera.c).
    totk_ability_stick_x => hos_site_totk_ability_stick_x;
    /// `totk.abilityStickY`: the ability camera's stick y, the pad's share (host/totk_camera.c).
    totk_ability_stick_y => hos_site_totk_ability_stick_y;
    /// `totk.abilityPitch`: the ability camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_ability_pitch => hos_site_totk_ability_pitch;
    /// `totk.abilityYaw`: the ability camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_ability_yaw => hos_site_totk_ability_yaw;
    /// `totk.handInput`: Ultrahand's held-object input after its power curves plus the mouse's share (host/totk_camera.c).
    totk_hand_input => hos_site_totk_hand_input;
    /// (fix/cameras) `totk.scopeStickX`: the scope's stick x, the pad's share (host/totk_camera.c).
    totk_scope_stick_x => hos_site_totk_scope_stick_x;
    /// (fix/cameras) `totk.scopeStickY`: the scope's stick y, the pad's share (host/totk_camera.c).
    totk_scope_stick_y => hos_site_totk_scope_stick_y;
    /// (fix/cameras) `totk.scopePitch`: the scope's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_scope_pitch => hos_site_totk_scope_pitch;
    /// (fix/cameras) `totk.scopeYaw`: the scope's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_scope_yaw => hos_site_totk_scope_yaw;
    /// (fix/cameras) `totk.horseStickX`: the horse camera's stick x, the pad's share (host/totk_camera.c).
    totk_horse_stick_x => hos_site_totk_horse_stick_x;
    /// (fix/cameras) `totk.horseYaw`: the horse camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_horse_yaw => hos_site_totk_horse_yaw;
    /// (fix/cameras) `totk.horseStickY`: the horse camera's stick y, the pad's share (host/totk_camera.c).
    totk_horse_stick_y => hos_site_totk_horse_stick_y;
    /// (fix/cameras) `totk.horsePitch`: the horse camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_horse_pitch => hos_site_totk_horse_pitch;
    /// (fix/cameras) `totk.lockOnStickX`: the lock-on camera's stick x, the pad's share (host/totk_camera.c).
    totk_lock_on_stick_x => hos_site_totk_lock_on_stick_x;
    /// (fix/cameras) `totk.lockOnYawTurn`: the lock-on camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_lock_on_yaw_turn => hos_site_totk_lock_on_yaw_turn;
    /// (fix/cameras) `totk.lockOnYaw`: the lock-on camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_lock_on_yaw => hos_site_totk_lock_on_yaw;
    /// (fix/cameras) `totk.lockOnStickY`: the lock-on camera's stick y, the pad's share (host/totk_camera.c).
    totk_lock_on_stick_y => hos_site_totk_lock_on_stick_y;
    /// (fix/cameras) `totk.lockOnPitchTurn`: the lock-on camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_lock_on_pitch_turn => hos_site_totk_lock_on_pitch_turn;
    /// (fix/cameras) `totk.lockOnPitch`: the lock-on camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_lock_on_pitch => hos_site_totk_lock_on_pitch;
    /// (fix/cameras) `totk.bowLockOnStickY`: the locked-on bow camera's stick y, the pad's share (host/totk_camera.c).
    totk_bow_lock_on_stick_y => hos_site_totk_bow_lock_on_stick_y;
    /// (fix/cameras) `totk.bowLockOnPitch`: the locked-on bow camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_bow_lock_on_pitch => hos_site_totk_bow_lock_on_pitch;
    /// (fix/cameras) `totk.bowLockOnStickX`: the locked-on bow camera's stick x, the pad's share (host/totk_camera.c).
    totk_bow_lock_on_stick_x => hos_site_totk_bow_lock_on_stick_x;
    /// (fix/cameras) `totk.bowLockOnYaw`: the locked-on bow camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_bow_lock_on_yaw => hos_site_totk_bow_lock_on_yaw;
    /// (fix/cameras) `totk.shieldStickX`: the shield-surfing camera's stick x, the pad's share (host/totk_camera.c).
    totk_shield_stick_x => hos_site_totk_shield_stick_x;
    /// (fix/cameras) `totk.shieldStickY`: the shield-surfing camera's stick y, the pad's share (host/totk_camera.c).
    totk_shield_stick_y => hos_site_totk_shield_stick_y;
    /// (fix/cameras) `totk.shieldPitch`: the shield-surfing camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_shield_pitch => hos_site_totk_shield_pitch;
    /// (fix/cameras) `totk.shieldPitchTurn`: the shield-surfing camera's pitch turn, cut to the pad's share (host/totk_camera.c).
    totk_shield_pitch_turn => hos_site_totk_shield_pitch_turn;
    /// (fix/cameras) `totk.shieldYaw`: the shield-surfing camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_shield_yaw => hos_site_totk_shield_yaw;
    /// (fix/cameras) `totk.wakeboardStickX`: the wakeboard camera's stick x, the pad's share (host/totk_camera.c).
    totk_wakeboard_stick_x => hos_site_totk_wakeboard_stick_x;
    /// (fix/cameras) `totk.wakeboardStickY`: the wakeboard camera's stick y, the pad's share (host/totk_camera.c).
    totk_wakeboard_stick_y => hos_site_totk_wakeboard_stick_y;
    /// (fix/cameras) `totk.wakeboardPitch`: the wakeboard camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_wakeboard_pitch => hos_site_totk_wakeboard_pitch;
    /// (fix/cameras) `totk.wakeboardPitchTurn`: the wakeboard camera's pitch turn, cut to the pad's share (host/totk_camera.c).
    totk_wakeboard_pitch_turn => hos_site_totk_wakeboard_pitch_turn;
    /// (fix/cameras) `totk.wakeboardYaw`: the wakeboard camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_wakeboard_yaw => hos_site_totk_wakeboard_yaw;
    /// (fix/cameras) `totk.tailStickX`: the climbing camera's stick x, the pad's share (host/totk_camera.c).
    totk_tail_stick_x => hos_site_totk_tail_stick_x;
    /// (fix/cameras) `totk.tailStickY`: the climbing camera's stick y, the pad's share (host/totk_camera.c).
    totk_tail_stick_y => hos_site_totk_tail_stick_y;
    /// (fix/cameras) `totk.tailYaw`: the climbing camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_tail_yaw => hos_site_totk_tail_yaw;
    /// (fix/cameras) `totk.tailPitch`: the climbing camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_tail_pitch => hos_site_totk_tail_pitch;
    /// (fix/cameras) `totk.climbStickY`: the object-climbing camera's stick y, the pad's share (host/totk_camera.c).
    totk_climb_stick_y => hos_site_totk_climb_stick_y;
    /// (fix/cameras) `totk.climbPitch`: the object-climbing camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_climb_pitch => hos_site_totk_climb_pitch;
    /// (fix/cameras) `totk.climbStickX`: the object-climbing camera's stick x, the pad's share (host/totk_camera.c).
    totk_climb_stick_x => hos_site_totk_climb_stick_x;
    /// (fix/cameras) `totk.climbYaw`: the object-climbing camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_climb_yaw => hos_site_totk_climb_yaw;
    /// (fix/cameras) `totk.waterfallStickX`: the waterfall-climbing camera's stick x, the pad's share (host/totk_camera.c).
    totk_waterfall_stick_x => hos_site_totk_waterfall_stick_x;
    /// (fix/cameras) `totk.waterfallYaw`: the waterfall-climbing camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_waterfall_yaw => hos_site_totk_waterfall_yaw;
    /// (fix/cameras) `totk.talkStickY`: the dialogue camera's stick y, the pad's share (host/totk_camera.c).
    totk_talk_stick_y => hos_site_totk_talk_stick_y;
    /// (fix/cameras) `totk.talkPitch`: the dialogue camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_talk_pitch => hos_site_totk_talk_pitch;
    /// (fix/cameras) `totk.talkStickX`: the dialogue camera's stick x, the pad's share (host/totk_camera.c).
    totk_talk_stick_x => hos_site_totk_talk_stick_x;
    /// (fix/cameras) `totk.talkYaw`: the dialogue camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_talk_yaw => hos_site_totk_talk_yaw;
    /// (fix/cameras) `totk.talkManualStickY`: the dialogue camera's stick y, the pad's share (host/totk_camera.c).
    totk_talk_manual_stick_y => hos_site_totk_talk_manual_stick_y;
    /// (fix/cameras) `totk.talkManualPitch`: the dialogue camera's pitch plus the mouse's degrees (host/totk_camera.c).
    totk_talk_manual_pitch => hos_site_totk_talk_manual_pitch;
    /// (fix/cameras) `totk.talkManualStickX`: the dialogue camera's stick x, the pad's share (host/totk_camera.c).
    totk_talk_manual_stick_x => hos_site_totk_talk_manual_stick_x;
    /// (fix/cameras) `totk.talkManualYaw`: the dialogue camera's yaw plus the mouse's degrees (host/totk_camera.c).
    totk_talk_manual_yaw => hos_site_totk_talk_manual_yaw;
    /// (fix/cameras) `totk.freeCamera`: the free camera's pose in the camera component's overrides (host/totk_camera.c).
    totk_free_camera => hos_site_totk_free_camera;
    /// `totk.canvasSize: the picture in the display settings object` (host/totk_display.c).
    totk_canvas => hos_site_totk_canvas;
    /// `totk.sceneSize: the scene at 100 % in the display settings object` (host/totk_display.c).
    totk_scene => hos_site_totk_scene;
    /// `totk.frameObject: the frame object, for the frame controller's log line` (host/nn_vi.c).
    totk_frame_object => hos_site_totk_frame_object;
    /// `totk.dynresScale: the dynamic resolution's tier scale held at 1.0` (host/totk_dynres.c).
    totk_dynres => hos_site_totk_dynres;
    /// `totk.sceneLimit: the renderer's render size, the picture and the scene buffer` (host/totk_dynres.c).
    totk_scene_limit => hos_site_totk_scene_limit;
    /// `totk.windowSize: the window's textures large enough for the picture` (host/totk_display.c).
    totk_window => hos_site_totk_window;
    /// `totk.cameraAspect, totk.cameraAspectSetup, totk.viewportAspect, totk.viewportAspectOther: a 16:9 ratio the picture's` (host/totk_display.c).
    totk_aspect => hos_site_totk_aspect;
    /// `totk.cameraFov, totk.cameraFovSetup: the camera's vertical angle times the field of view's factor` (host/totk_display.c).
    totk_fov => hos_site_totk_fov;
    /// `the totk.map* sites with their bound in w8: the screen's half size` (host/totk_display.c).
    totk_map_w8 => hos_site_totk_map_w8;
    /// `the totk.map*Icons sites with their bound in w10: the screen's half size` (host/totk_display.c).
    totk_map_w10 => hos_site_totk_map_w10;
    /// (fix/realtime2) `totk.climbFactor`: TotK's climb factor at its fit above 60 (host/totk_frame.c).
    totk_climb => hos_site_totk_climb;
    /// (fix/gameplay60) `totk.shutterSpeed`: a Tenbez Shrine launcher's speed scaled above 60 (host/totk_frame.c).
    totk_shutter => hos_site_totk_shutter;
    /// (fix/ports) `totk.spurChime`: a recovering horse spur's animation started once (host/totk_frame.c).
    totk_spur_chime => hos_site_totk_spur_chime;
    /// (fix/gameplay60) `totk.orbitState`: the free orbit's automatic distance kept for the mouse (host/totk_camera.c).
    totk_orbit_state => hos_site_totk_orbit_state;
}
