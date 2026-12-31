//! Motion from a DSU (Cemuhook UDP) server, the game's side: what the Motion server rows say goes to the builder with
//! each pads request, and its newest reading comes back in the snapshot (build_core::dsu asks the server; the game, which
//! has no network when it is confined, opens nothing).

use core::ffi::c_int;
use std::sync::{Mutex, PoisonError};

/// How the server is doing, past the wire's 0 to 3 (build_core::dsu `State`): the address typed is not one the builder
/// takes. host/motion_server.h's MOTION_SERVER_* are the same.
const BAD_ADDRESS: c_int = 4;

/// The server wanted (the request's last three words; build_core::dsu `Want`).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Want {
    /// 0 none, 1 its first pad with motion, 2 to 5 its pad 1 to 4.
    pub pad: u32,
    /// Its IPv4 address (`a << 24 | ...`).
    pub ip: u32,
    /// Its port.
    pub port: u32,
}

/// The snapshot's last part (build_core::dsu `Report`).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Report {
    /// 0 none wanted, 1 no answer, 2 it answers without motion, 3 motion.
    pub state: u32,
    /// Another number when the reading is another pad's.
    pub serial: u32,
    /// The accelerometer then the gyroscope, SDL's frame and units (m/s², rad/s).
    pub m: [f32; 6],
}

impl Report {
    /// Its bytes on the wire.
    pub const BYTES: usize = 32;
    /// None.
    pub const NONE: Report = Report { state: 0, serial: 0, m: [0.0; 6] };

    /// `b`'s first [`Report::BYTES`] read: `None` for a state that is none, values not finite, or a reading without the
    /// state for one.
    pub fn parse(b: &[u8]) -> Option<Report> {
        let u = |i: usize| b.get(4 * i..4 * i + 4)?.try_into().ok().map(u32::from_le_bytes);
        let mut r = Report { state: u(0)?, serial: u(1)?, m: [0.0; 6] };
        for (i, m) in r.m.iter_mut().enumerate() {
            *m = f32::from_bits(u(2 + i)?);
        }
        let ok = match r.state {
            0..=2 => r.serial == 0 && r.m.iter().all(|v| *v == 0.0),
            3 => r.serial != 0 && r.m.iter().all(|v| v.is_finite()),
            _ => false,
        };
        ok.then_some(r)
    }
}

/// The address row's text read, as (address, port), kept until the settings change (the poll asks every 4 ms).
fn address() -> Option<(u32, u32)> {
    type Read = (u64, Option<(u32, u32)>);
    static KEPT: Mutex<Option<Read>> = Mutex::new(None);
    let revision = crate::settings_now::revision();
    let mut kept = KEPT.lock().unwrap_or_else(PoisonError::into_inner);
    if let Some((at, v)) = *kept
        && at == revision
    {
        return v;
    }
    let text = crate::settings_now::opened()
        .and_then(|d| api::settings::OptionsFile::line(&*d, api::settings::motion_server::ADDRESS))
        .unwrap_or_default();
    let v = api::settings::motion_server::address(&text).ok().map(|(ip, port)| (ip.into(), port.into()));
    *kept = Some((revision, v));
    v
}

/// game/game.h `game_builder_motion_server`: the Motion server wanted of the builder from the next poll on (`on` 0
/// none, and the builder lets go of it; else `pad` 0 its first pad with motion, 1 to 4 one of its pads, at the Motion
/// server address row's address), and how it is doing at the last poll: 0 none wanted, 1 no answer, 2 it answers
/// without motion, 3 motion, with the reading into `accel` and `gyro` (SDL's frame and units: m/s², rad/s) and `serial`
/// (another when it is another pad's, never 0), 4 the address is not one that can be asked. The poll thread.
///
/// # Safety
///
/// `accel` and `gyro` are each null or point at three writable floats, `serial` null or at one writable `uint32_t`.
#[unsafe(no_mangle)]
#[allow(unsafe_code)]
pub unsafe extern "C" fn game_builder_motion_server(
    on: c_int,
    pad: c_int,
    accel: *mut f32,
    gyro: *mut f32,
    serial: *mut u32,
) -> c_int {
    let want = if on == 0 {
        Some(Want::default())
    } else {
        address().map(|(ip, port)| Want { pad: 1 + u32::try_from(pad).unwrap_or(0).min(4), ip, port })
    };
    let r = super::pads::motion_server(want.unwrap_or_default());
    if want.is_none() {
        return BAD_ADDRESS;
    }
    if r.state == 3 {
        // SAFETY: the caller's contract: three writable floats each, one writable uint32_t, or null.
        unsafe {
            if !accel.is_null() {
                core::ptr::copy_nonoverlapping(r.m.as_ptr(), accel, 3);
            }
            if !gyro.is_null() {
                core::ptr::copy_nonoverlapping(r.m[3..].as_ptr(), gyro, 3);
            }
            if !serial.is_null() {
                serial.write(r.serial);
            }
        }
    }
    r.state as c_int
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_report_is_read_whole_or_not_at_all() {
        let bytes = |state: u32, serial: u32, v: f32| {
            let mut b = state.to_le_bytes().to_vec();
            b.extend_from_slice(&serial.to_le_bytes());
            (0..6).for_each(|_| b.extend_from_slice(&v.to_le_bytes()));
            b
        };
        assert_eq!(Report::parse(&bytes(0, 0, 0.0)), Some(Report::NONE));
        assert_eq!(Report::parse(&bytes(3, 7, 1.5)), Some(Report { state: 3, serial: 7, m: [1.5; 6] }));
        for (b, why) in [
            (bytes(4, 0, 0.0), "a state past the last"),
            (bytes(3, 0, 1.0), "motion without a serial"),
            (bytes(3, 1, f32::NAN), "not finite"),
            (bytes(1, 0, 1.0), "values without motion"),
            (bytes(3, 1, 1.0)[..31].to_vec(), "short"),
        ] {
            assert_eq!(Report::parse(&b), None, "{why}");
        }
    }
}
