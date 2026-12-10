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
    /// `totk.audioDrain`: TotK's audio thread back to its command ring after each list (host/totk_frame.c).
    totk_audio_drain => hos_site_totk_audio_drain;
    /// `totk.pickTargetCamera`, `totk.pickTargetB`, `totk.pickTargetC`: the object pick's target loaded, or 0 where the
    /// game would fault on it (host/totk_pick.c).
    totk_pick_camera => hos_site_totk_pick_camera;
    totk_pick_b => hos_site_totk_pick_b;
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
    /// `totk.canvasSize: the picture in the display settings object` (host/totk_display.c).
    totk_canvas => hos_site_totk_canvas;
    /// `totk.sceneSize: the scene at 100 % in the display settings object` (host/totk_display.c).
    totk_scene => hos_site_totk_scene;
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
    /// (fix/gameplay60) `totk.orbitState`: the free orbit's automatic distance kept for the mouse (host/totk_camera.c).
    totk_orbit_state => hos_site_totk_orbit_state;
}
