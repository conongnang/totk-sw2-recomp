//! Motion from a DSU server (the Cemuhook UDP protocol, version 1001), for a pad that has no motion sensors of its own:
//! an XInput pad whose buttons and rumble stay SDL's while PadForge, a phone or another program sends its gyroscope and
//! accelerometer. The builder asks the server, not the game, which has no network when it is confined; the game says
//! which server and pad it wants with each pads request ([`Want`]) and gets the newest reading back ([`Report`]).
//!
//! The protocol, from its description (github.com/v1993/cemuhook-protocol): a client sends `DSUC` messages, a server
//! `DSUS` ones: the magic, `u16` version, `u16` length of what follows the 16-byte header, `u32` CRC-32 of the whole
//! message with this field 0, `u32` sender's id, then `u32` type. A pad's data is sent to a client that asked for it in
//! the last few seconds, so the request is sent again each second.
//!
//! The rules here: nothing is opened while no server is wanted; the socket is connected, so the system hands over the
//! wanted server's packets alone, and each is checked whole (magic, version, length, CRC, slot, finite values) before
//! any of it is used; a server is an IPv4 address of this PC or a private network ([`allowed`]: the game's word is not
//! enough to send anything to the internet); the pads' thread only reads what this module's own thread left. A reading
//! that stops changing keeps its accelerometer and loses its rotation after [`HOLD_MS`], and is none after [`LOST_MS`]
//! without a packet, so a server that dies in the middle of a turn does not go on turning the camera.

use crate::pads::TARGET;
use std::net::{Ipv4Addr, SocketAddrV4, UdpSocket};
use std::sync::{Arc, Condvar, Mutex, MutexGuard, PoisonError};
use std::time::{Duration, Instant};

/// The protocol's version.
const VERSION: u16 = 1001;
/// The message types, the same both ways.
const PORT_INFO: u32 = 0x0010_0001;
const PAD_DATA: u32 = 0x0010_0002;
/// The slots a server has.
pub const SLOTS: u8 = 4;
/// The requests are sent this often (a server stops sending after about 5 s without one).
const ASK_MS: u64 = 1000;
/// With no new reading for this long the pad counts as not turning.
pub const HOLD_MS: u64 = 100;
/// With no motion packet for this long there is no motion.
pub const LOST_MS: u64 = 1000;
/// With no valid packet for this long the server is gone.
pub const SILENT_MS: u64 = 3000;
/// A packet numbered this many or fewer before the last one is late, not a server that started again.
const LATE: i32 = 100;
/// Values past these are no controller's: g, degrees a second.
const ACCEL_MAX: f32 = 64.0;
const GYRO_MAX: f32 = 10_000.0;

/// What the game wants: which server, and which of its pads.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Want {
    /// 0 no server, 1 the first pad with motion, 2 to 5 the pad in slot 0 to 3.
    pub pad: u32,
    /// The server's IPv4 address (`a.b.c.d` is `a << 24 | ...`).
    pub ip: u32,
    /// Its UDP port.
    pub port: u32,
}

impl Want {
    /// Whether it is one: nothing wanted (all 0), or a pad of a server that may be asked.
    #[must_use]
    pub fn valid(&self) -> bool {
        if self.pad == 0 {
            return self.ip == 0 && self.port == 0;
        }
        self.pad <= 1 + u32::from(SLOTS) && (1..=65535).contains(&self.port) && allowed(Ipv4Addr::from(self.ip))
    }
    fn slot(&self) -> Option<u8> {
        self.pad.checked_sub(2).and_then(|s| u8::try_from(s).ok())
    }
    fn addr(&self) -> SocketAddrV4 {
        SocketAddrV4::new(Ipv4Addr::from(self.ip), self.port as u16)
    }
}

/// Whether a server may be at `ip`: this PC, a private network or a link's own addresses.
#[must_use]
pub fn allowed(ip: Ipv4Addr) -> bool {
    ip.is_loopback() || ip.is_private() || ip.is_link_local()
}

/// How the server is doing.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u32)]
pub enum State {
    /// None wanted.
    #[default]
    Off = 0,
    /// Nothing valid came from it lately.
    Silent = 1,
    /// It answers, with no motion for the wanted pad.
    NoMotion = 2,
    /// Its motion is read.
    Motion = 3,
}

/// What the game is told.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Report {
    /// How the server is doing.
    pub state: State,
    /// Another number when the reading is another server's or slot's (0 without motion).
    pub serial: u32,
    /// The accelerometer (m/s²) and the gyroscope (rad/s), SDL's frame; 0 without motion.
    pub m: [f32; 6],
}

/// A CRC-32 (IEEE) over parts.
fn crc32(parts: &[&[u8]]) -> u32 {
    let mut crc = 0xffff_ffffu32;
    for &b in parts.iter().copied().flatten() {
        crc ^= u32::from(b);
        for _ in 0..8 {
            crc = (crc >> 1) ^ (0xedb8_8320 & 0u32.wrapping_sub(crc & 1));
        }
    }
    !crc
}

/// A message with its header.
#[must_use]
pub fn message(magic: &[u8; 4], id: u32, ty: u32, payload: &[u8]) -> Vec<u8> {
    let mut m = magic.to_vec();
    m.extend_from_slice(&VERSION.to_le_bytes());
    m.extend_from_slice(&(payload.len() as u16 + 4).to_le_bytes());
    m.extend_from_slice(&[0; 4]);
    m.extend_from_slice(&id.to_le_bytes());
    m.extend_from_slice(&ty.to_le_bytes());
    m.extend_from_slice(payload);
    let crc = crc32(&[&m]);
    m[8..12].copy_from_slice(&crc.to_le_bytes());
    m
}

/// One pad's motion as a packet has it: g and degrees a second, the protocol's axes.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Raw {
    /// The packet's number.
    pub packet: u32,
    /// The motion's own clock, µs (0 from a server that has none).
    pub timestamp: u64,
    /// The accelerometer's X, Y, Z.
    pub accel: [f32; 3],
    /// The gyroscope's pitch, yaw, roll.
    pub gyro: [f32; 3],
}

/// A valid packet of a server.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Packet {
    /// What is in a slot.
    Info {
        /// The server's id.
        server: u32,
        /// The slot.
        slot: u8,
        /// Whether a pad is there.
        connected: bool,
    },
    /// A slot's data.
    Data {
        /// As `Info`'s.
        server: u32,
        /// As `Info`'s.
        slot: u8,
        /// `None` when no pad is there or it sends no motion.
        raw: Option<Raw>,
    },
}

/// A datagram read: `None` unless it is whole and right.
#[must_use]
pub fn parse(d: &[u8]) -> Option<Packet> {
    let u16_at = |i: usize| Some(u16::from_le_bytes(d.get(i..i + 2)?.try_into().ok()?));
    let u32_at = |i: usize| Some(u32::from_le_bytes(d.get(i..i + 4)?.try_into().ok()?));
    let f32_at = |i: usize| u32_at(i).map(f32::from_bits);
    if d.get(..4)? != b"DSUS" || u16_at(4)? != VERSION {
        return None;
    }
    // (a longer datagram than it says is cut to its length, a shorter one dropped: the protocol's rule)
    let d = d.get(..16 + usize::from(u16_at(6)?))?;
    if d.len() < 20 || crc32(&[&d[..8], &[0; 4], &d[12..]]) != u32_at(8)? {
        return None;
    }
    let (server, ty) = (u32_at(12)?, u32_at(16)?);
    let (need, info) = match ty {
        PORT_INFO => (32, true),
        PAD_DATA => (100, false),
        _ => return None,
    };
    if d.len() < need || d[20] >= SLOTS {
        return None;
    }
    let slot = d[20];
    if info {
        return Some(Packet::Info { server, slot, connected: d[21] == 2 });
    }
    let v = |i: usize| Some([f32_at(i)?, f32_at(i + 4)?, f32_at(i + 8)?]);
    let raw = Raw {
        packet: u32_at(32)?,
        timestamp: u64::from(u32_at(68)?) | u64::from(u32_at(72)?) << 32,
        accel: v(76)?,
        gyro: v(88)?,
    };
    // (`contains` is false for a NaN)
    if !raw.accel.iter().all(|a| (-ACCEL_MAX..=ACCEL_MAX).contains(a))
        || !raw.gyro.iter().all(|g| (-GYRO_MAX..=GYRO_MAX).contains(g))
    {
        return None;
    }
    // (every value 0: a pad without sensors, whatever model the server gives it; a real accelerometer never reads that)
    let moves = raw.accel.iter().chain(&raw.gyro).any(|x| *x != 0.0);
    Some(Packet::Data { server, slot, raw: (d[21] != 0 && d[31] != 0 && moves).then_some(raw) })
}

/// The protocol's axes as SDL's (+X right, +Y out of the face buttons, +Z toward the player; the gyroscope by the right
/// hand's rule; an accelerometer at rest reading +1 g up). A pad lying face up reads Y -1 g in the protocol: all three
/// accelerometer axes are the other way round. The gyroscope is positive for the front going up, a turn to the right and
/// a roll to the right; SDL's is positive for the first, and for a turn and a roll to the left. (Dolphin's
/// `DualShockUDPClient.cpp` names each of these directions, and yuzu's `udp_client.cpp` and `sdl_driver.cpp`, whose frame
/// host/hos_motion.h uses, give the same map: the tests check it against that frame.)
#[must_use]
pub fn to_sdl(accel: [f32; 3], gyro: [f32; 3]) -> [f32; 6] {
    const G: f32 = 9.806_65;
    let r = f32::to_radians;
    [-accel[0] * G, -accel[1] * G, -accel[2] * G, r(gyro[0]), -r(gyro[1]), -r(gyro[2])]
}

/// The client's requests: what is in each slot, and the wanted pad's data (`slot`; `None` every pad's).
#[must_use]
pub fn ask_info(id: u32) -> Vec<u8> {
    message(b"DSUC", id, PORT_INFO, &[4, 0, 0, 0, 0, 1, 2, 3])
}
/// As [`ask_info`], for a pad's data.
#[must_use]
pub fn ask_data(id: u32, slot: Option<u8>) -> Vec<u8> {
    message(b"DSUC", id, PAD_DATA, &[u8::from(slot.is_some()), slot.unwrap_or(0), 0, 0, 0, 0, 0, 0])
}

/// The motion read now, and when.
#[derive(Clone, Copy, Debug)]
struct Now {
    slot: u8,
    raw: Raw,
    serial: u32,
    /// When its last packet came, and the last that said something new.
    packet_ms: u64,
    changed_ms: u64,
}

/// What came from the server, by the rules above (no socket and no clock of its own: the tests').
#[derive(Clone, Copy, Debug, Default)]
pub struct Reception {
    slot: Option<u8>,
    server: Option<u32>,
    heard_ms: Option<u64>,
    connected: [bool; SLOTS as usize],
    now: Option<Now>,
    serial: u32,
}

impl Reception {
    /// Nothing yet; `slot` the wanted one, `None` the first with motion; `serial` the last reading's.
    fn new(slot: Option<u8>, serial: u32) -> Self {
        Self { slot, serial, ..Self::default() }
    }

    /// One datagram at `now_ms`.
    pub fn take(&mut self, d: &[u8], now_ms: u64) {
        let Some(p) = parse(d) else { return };
        self.heard_ms = Some(now_ms);
        let (Packet::Info { server, .. } | Packet::Data { server, .. }) = p;
        let restarted = self.server.replace(server) != Some(server);
        let (slot, raw) = match p {
            Packet::Info { slot, connected, .. } => {
                self.connected[usize::from(slot)] = connected;
                return;
            }
            Packet::Data { slot, raw, .. } => (slot, raw),
        };
        if self.slot.is_some_and(|s| s != slot) {
            return;
        }
        // (the pad read keeps being read while its packets come, so two pads don't take turns)
        let same = self.now.filter(|n| n.slot == slot);
        if same.is_none() && self.now.is_some_and(|n| now_ms.saturating_sub(n.packet_ms) < LOST_MS) {
            return;
        }
        let Some(raw) = raw else {
            if same.is_some() {
                self.now = None; // (its pad went)
            }
            return;
        };
        let live = same.filter(|n| now_ms.saturating_sub(n.packet_ms) < LOST_MS);
        if let Some(n) = live.filter(|n| !restarted && now_ms.saturating_sub(n.packet_ms) < HOLD_MS)
            && (-LATE..0).contains(&(raw.packet.wrapping_sub(n.raw.packet) as i32))
        {
            return; // (overtaken on the way)
        }
        let changed =
            same.is_none_or(|n| (raw.timestamp, raw.accel, raw.gyro) != (n.raw.timestamp, n.raw.accel, n.raw.gyro));
        // (the same pad after a gap goes on under its serial: what was learned of its gyroscope's drift still holds)
        let serial = same.map_or_else(
            || {
                self.serial = self.serial.wrapping_add(1).max(1);
                self.serial
            },
            |n| n.serial,
        );
        let changed_ms = same.filter(|_| !changed).map_or(now_ms, |n| n.changed_ms);
        self.now = Some(Now { slot, raw, serial, packet_ms: now_ms, changed_ms });
    }

    /// The report at `now_ms`.
    #[must_use]
    pub fn report(&self, now_ms: u64) -> Report {
        let since = |t: u64| now_ms.saturating_sub(t);
        let state = |state| Report { state, ..Report::default() };
        match self.now {
            Some(n) if since(n.packet_ms) < LOST_MS => {
                let gyro = if since(n.changed_ms) < HOLD_MS { n.raw.gyro } else { [0.0; 3] };
                Report { state: State::Motion, serial: n.serial, m: to_sdl(n.raw.accel, gyro) }
            }
            _ if self.heard_ms.is_some_and(|t| since(t) < SILENT_MS) => state(State::NoMotion),
            _ => state(State::Silent),
        }
    }

    /// The slot read now.
    #[must_use]
    pub fn reading(&self) -> Option<u8> {
        self.now.map(|n| n.slot)
    }

    /// The requests to send at `now_ms`. With no slot chosen every pad's data is asked for; a server that knows
    /// slots alone is then asked for the first it says has a pad.
    #[must_use]
    pub fn asks(&self, id: u32, now_ms: u64) -> Vec<Vec<u8>> {
        let mut v = vec![ask_info(id), ask_data(id, self.slot)];
        if self.slot.is_none()
            && self.report(now_ms).state != State::Motion
            && let Some(s) = (0..SLOTS).find(|s| self.connected[usize::from(*s)])
        {
            v.push(ask_data(id, Some(s)));
        }
        v
    }
}

#[derive(Debug, Default)]
struct Shared {
    want: Want,
    rx: Reception,
    quit: bool,
    /// Whether the thread has a socket open.
    open: bool,
}

fn guard<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(PoisonError::into_inner)
}

/// The client: its thread starts the first time a server is wanted, and has a socket only while one is.
#[derive(Debug)]
pub struct Client {
    shared: Arc<(Mutex<Shared>, Condvar)>,
    thread: Mutex<Option<std::thread::JoinHandle<()>>>,
    began: Instant,
}

impl Default for Client {
    fn default() -> Self {
        Self { shared: Arc::default(), thread: Mutex::default(), began: Instant::now() }
    }
}

fn ms(began: Instant) -> u64 {
    u64::try_from(began.elapsed().as_millis()).unwrap_or(u64::MAX)
}

impl Client {
    /// `want` stored for the thread, and how its server is doing. Waits on no network.
    pub fn report(&self, want: Want) -> Report {
        let want = if want.valid() { want } else { Want::default() };
        let out = {
            let mut s = guard(&self.shared.0);
            if s.want != want {
                s.want = want;
                s.rx = Reception::new(want.slot(), s.rx.serial);
                self.shared.1.notify_all();
            }
            s.rx.report(ms(self.began))
        };
        if want.pad == 0 {
            return Report::default();
        }
        let mut t = guard(&self.thread);
        if t.is_none() {
            let (shared, began) = (Arc::clone(&self.shared), self.began);
            match std::thread::Builder::new().name("pads-dsu".into()).spawn(move || run(&shared, began)) {
                Ok(h) => *t = Some(h),
                Err(e) => tracing::warn!(target: TARGET, "pads: motion server: no thread for it ({e})"),
            }
        }
        out
    }

    /// Whether a socket is open now.
    #[must_use]
    pub fn open(&self) -> bool {
        guard(&self.shared.0).open
    }
}

impl Drop for Client {
    fn drop(&mut self) {
        guard(&self.shared.0).quit = true;
        self.shared.1.notify_all();
        if let Some(t) = guard(&self.thread).take() {
            let _ = t.join();
        }
    }
}

/// A socket for `to` alone: from this PC's own address to a server on it, so no firewall has a say.
fn socket(to: SocketAddrV4) -> std::io::Result<UdpSocket> {
    let from = if to.ip().is_loopback() { Ipv4Addr::LOCALHOST } else { Ipv4Addr::UNSPECIFIED };
    let s = UdpSocket::bind((from, 0))?;
    s.connect(to)?;
    s.set_read_timeout(Some(Duration::from_millis(50)))?;
    Ok(s)
}

/// The thread: a server wanted, a socket to it, the requests each second and what comes back; none wanted, asleep with
/// no socket. An error (Windows says so on the socket when nothing listens at the port yet) is waited out.
fn run(shared: &(Mutex<Shared>, Condvar), began: Instant) {
    let (lock, cv) = shared;
    // (only to tell this client from another at the server)
    let id = std::process::id() ^ std::time::SystemTime::UNIX_EPOCH.elapsed().map_or(0, |d| d.subsec_nanos());
    let mut buf = [0u8; 2048];
    let mut told = Want::default(); // (the log's lines once a server wanted, not once a socket)
    let mut s = guard(lock);
    loop {
        if s.quit {
            return;
        }
        let want = s.want;
        if want.pad == 0 {
            s = cv.wait(s).unwrap_or_else(PoisonError::into_inner);
            continue;
        }
        drop(s);
        let to = want.addr();
        let sock = socket(to);
        s = guard(lock);
        let sock = match sock {
            Ok(sock) => sock,
            Err(e) => {
                tracing::debug!(target: TARGET, "pads: motion server {to}: no socket ({e})");
                s = cv.wait_timeout(s, Duration::from_secs(1)).unwrap_or_else(PoisonError::into_inner).0;
                continue;
            }
        };
        s.open = true;
        if told != want {
            told = want;
            tracing::info!(target: TARGET, "pads: motion server {to}: asked for motion");
        }
        let mut said = State::Silent;
        let (mut ask_at, mut errors) = (0u64, 0u32);
        // (a new socket after errors in a row: the network the old one was bound to may have gone. Nothing listening at
        // the port yet is no such error: it is told by Windows as a reset, by Linux as refused, once a request)
        while !s.quit && s.want == want && errors < 20 {
            let now = ms(began);
            let r = s.rx.report(now);
            if r.state != said {
                said = r.state;
                match (said, s.rx.reading()) {
                    (State::Motion, Some(slot)) => {
                        tracing::info!(target: TARGET, "pads: motion server {to}: motion from its pad {}", slot + 1);
                    }
                    (State::NoMotion, _) => {
                        tracing::info!(target: TARGET, "pads: motion server {to}: it answers, with no motion");
                    }
                    _ => tracing::info!(target: TARGET, "pads: motion server {to}: no answer"),
                }
            }
            let asks = if now >= ask_at { s.rx.asks(id, now) } else { Vec::new() };
            drop(s);
            let mut failed = false;
            let nobody = |e: &std::io::Error| {
                matches!(e.kind(), std::io::ErrorKind::ConnectionReset | std::io::ErrorKind::ConnectionRefused)
            };
            if !asks.is_empty() {
                ask_at = now + ASK_MS;
                failed = asks.iter().any(|m| sock.send(m).is_err_and(|e| !nobody(&e)));
            }
            let got = sock.recv(&mut buf);
            s = guard(lock);
            match got {
                Ok(n) if s.want == want => {
                    s.rx.take(&buf[..n], ms(began));
                    errors = 0;
                }
                Ok(_) => {}
                Err(e) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => {}
                Err(e) => failed |= !nobody(&e),
            }
            if failed {
                errors += 1;
                s = cv.wait_timeout(s, Duration::from_millis(100)).unwrap_or_else(PoisonError::into_inner).0;
            }
        }
        drop(sock);
        s.open = false;
        if s.want != want {
            tracing::info!(target: TARGET, "pads: motion server {to}: let go");
        }
    }
}

#[cfg(test)]
mod tests;
