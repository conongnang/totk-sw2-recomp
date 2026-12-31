//! The motion server's client: its packets, the rules on what comes back, and a real socket against a server here.

use super::*;

/// A pad's data as a server sends it.
fn data(slot: u8, packet: u32, timestamp: u64, accel: [f32; 3], gyro: [f32; 3]) -> Vec<u8> {
    let mut p = vec![slot, 2, 2, 1, 0, 0, 0, 0, 0, 1, 5, 1];
    p.extend_from_slice(&packet.to_le_bytes());
    p.extend_from_slice(&[0; 32]);
    p.extend_from_slice(&timestamp.to_le_bytes());
    for v in accel.into_iter().chain(gyro) {
        p.extend_from_slice(&v.to_le_bytes());
    }
    message(b"DSUS", 77, PAD_DATA, &p)
}
fn info(slot: u8, state: u8) -> Vec<u8> {
    message(b"DSUS", 77, PORT_INFO, &[slot, state, 2, 1, 0, 0, 0, 0, 0, 1, 5, 0])
}
/// `d` with a change, its CRC made right again.
fn again(d: &[u8], f: impl FnOnce(&mut Vec<u8>)) -> Vec<u8> {
    let mut d = d.to_vec();
    f(&mut d);
    d[8..12].fill(0);
    let crc = crc32(&[&d]);
    d[8..12].copy_from_slice(&crc.to_le_bytes());
    d
}

const FLAT: [f32; 3] = [0.0, -1.0, 0.0];
const STILL: [f32; 3] = [0.0; 3];

#[test]
fn the_crc_is_the_protocol_s_and_the_requests_its_bytes() {
    assert_eq!(crc32(&[b"1234", b"56789"]), 0xcbf4_3926, "CRC-32's check value");
    let m = ask_data(0x0102_0304, Some(2));
    assert_eq!(m.len(), 28);
    assert_eq!(&m[..8], b"DSUC\xe9\x03\x0c\x00", "the magic, version 1001, 12 bytes after the header");
    assert_eq!(&m[12..22], &[4, 3, 2, 1, 2, 0, 0x10, 0, 1, 2], "the id, the type, by slot, slot 2");
    assert_eq!(&ask_data(1, None)[20..], &[0; 8], "every pad");
    let i = ask_info(1);
    assert_eq!((i.len(), &i[20..]), (28, &[4, 0, 0, 0, 0, 1, 2, 3][..]));
}

#[test]
fn a_packet_is_taken_whole_and_right_or_not_at_all() {
    let ok = data(1, 5, 9, FLAT, [1.0, 2.0, 3.0]);
    assert_eq!(ok.len(), 100);
    let raw = Raw { packet: 5, timestamp: 9, accel: FLAT, gyro: [1.0, 2.0, 3.0] };
    assert_eq!(parse(&ok), Some(Packet::Data { server: 77, slot: 1, raw: Some(raw) }));
    let mut longer = ok.clone();
    longer.push(0);
    assert_eq!(parse(&longer), parse(&ok), "past its length: cut there");
    for n in 0..ok.len() {
        assert_eq!(parse(&ok[..n]), None, "{n} bytes of it");
    }
    for i in 0..ok.len() {
        let mut bad = ok.clone();
        bad[i] ^= 0x40;
        assert_eq!(parse(&bad), None, "byte {i} wrong");
    }
    let bad: [(&str, Vec<u8>); 8] = [
        ("a client's", again(&ok, |d| d[3] = b'C')),
        ("version 1002", again(&ok, |d| d[4] = 0xea)),
        ("a type not known", again(&ok, |d| d[16] = 3)),
        ("slot 4", again(&ok, |d| d[20] = 4)),
        ("a length of 0", again(&ok[..20], |d| d[6..8].fill(0))),
        ("a length too short for its type", again(&ok[..99], |d| d[6] = 83)),
        ("not a number", data(1, 5, 9, [f32::NAN, 0.0, 0.0], STILL)),
        ("past any controller's", data(1, 5, 9, FLAT, [1e9, 0.0, 0.0])),
    ];
    for (why, d) in bad {
        assert_eq!(parse(&d), None, "{why}");
    }
    let none = |d: &[u8]| matches!(parse(d), Some(Packet::Data { raw: None, .. }));
    assert!(none(&data(0, 1, 9, STILL, STILL)), "a pad without sensors");
    assert!(none(&again(&ok, |d| d[31] = 0)) && none(&again(&ok, |d| d[21] = 0)), "no pad there");
    assert_eq!(parse(&info(3, 2)), Some(Packet::Info { server: 77, slot: 3, connected: true }));
    assert_eq!(parse(&info(3, 2)[..31]), None);
}

/// SDL's frame, by a controller moved in the hand: gravity's reading turns as the gyroscope says it must
/// (d(up)/dt = up x w for a vector fixed in the world), and each protocol axis is the direction it names.
#[test]
fn the_axes_are_sdl_s() {
    let g = 9.806_65f32;
    assert_eq!(to_sdl(FLAT, STILL)[..3], [0.0, g, 0.0], "face up: +1 g out of the buttons");
    // (its right side down: gravity's reaction toward its left, the protocol's X +1)
    assert_eq!(to_sdl([1.0, 0.0, 0.0], STILL)[..3], [-g, 0.0, 0.0], "the right side down");
    // (its front up, the back toward the ground: the reaction toward its front, the protocol's Z +1)
    assert_eq!(to_sdl([0.0, 0.0, 1.0], STILL)[..3], [0.0, 0.0, -g], "the front up");
    let cross =
        |a: &[f32], b: &[f32]| [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    // (flat, turning: which protocol axis the reading moves along next)
    for (gyro, next, what) in [
        ([90.0, 0.0, 0.0], [0.0, 0.0, 1.0], "pitch: the front goes up"),
        ([0.0, 0.0, 90.0], [1.0, 0.0, 0.0], "roll: the right side goes down"),
    ] {
        let m = to_sdl(FLAT, gyro);
        let d = cross(&m[..3], &m[3..]);
        let want = to_sdl(next, STILL);
        let r = 90f32.to_radians();
        assert!((0..3).all(|i| (d[i] - want[i] * r).abs() < 1e-3), "{what}: {d:?}, {want:?}");
    }
    // (through host/hos_motion.h's own step to the Switch's frame, what yuzu makes of a server's values: its
    // udp_client.cpp OnPadData, but for its scale, a 1/312 made for one server where the protocol's degrees are 1/360)
    let (acc, gyr) = ([0.1f32, 0.2, 0.3], [40.0f32, 50.0, 60.0]);
    let m = to_sdl(acc, gyr);
    let tau = std::f32::consts::TAU;
    let host = [-m[0] / g, m[2] / g, -m[1] / g, m[3] / tau, -m[5] / tau, m[4] / tau];
    let yuzu = [acc[0], -acc[2], acc[1], gyr[0] / 360.0, gyr[2] / 360.0, -gyr[1] / 360.0];
    assert!((0..6).all(|i| (host[i] - yuzu[i]).abs() < 1e-5), "{host:?}, {yuzu:?}");
    let yaw = to_sdl(FLAT, [0.0, 90.0, 0.0]);
    assert!(yaw[4] < 0.0 && yaw[3] == 0.0 && yaw[5] == 0.0, "a turn to the right is about SDL's -Y");
}

#[test]
fn a_reading_that_stops_stops_the_turn_and_then_the_motion() {
    let mut r = Reception::new(None, 0);
    assert_eq!(r.report(0).state, State::Silent);
    r.take(&info(0, 2), 10);
    assert_eq!(r.report(20).state, State::NoMotion);
    let turn = data(0, 1, 100, FLAT, [0.0, 50.0, 0.0]);
    r.take(&turn, 100);
    let now = r.report(100);
    assert!(now.state == State::Motion && now.serial == 1 && now.m[4] < -0.8);
    assert_eq!(r.report(100 + HOLD_MS - 1), now);
    let held = r.report(100 + HOLD_MS);
    assert_eq!((held.state, held.serial, held.m[4]), (State::Motion, 1, 0.0), "no new packet: not turning");
    assert_eq!(held.m[..3], now.m[..3], "and held as it was");
    // (a server that sends its last reading again and again, its pad gone)
    for t in (110..900).step_by(10) {
        r.take(&data(0, 2 + t, 100, FLAT, [0.0, 50.0, 0.0]), t.into());
    }
    let same = r.report(900);
    assert_eq!((same.state, same.m[4]), (State::Motion, 0.0), "the same reading again is not a turn going on");
    assert_eq!(r.report(890 + LOST_MS).state, State::NoMotion);
    assert_eq!(r.report(890 + SILENT_MS).state, State::Silent);
    // (started again, its numbers from 0: the same pad, so its drift learned holds)
    r.take(&data(0, 0, 5, FLAT, [0.0, 10.0, 0.0]), 9000);
    let back = r.report(9000);
    assert_eq!((back.state, back.serial), (State::Motion, 1));
}

#[test]
fn a_late_packet_is_dropped_and_a_server_that_starts_again_is_not() {
    let mut r = Reception::new(None, 0);
    let yaw = |r: &Reception, t| -r.report(t).m[4].to_degrees().round();
    r.take(&data(0, u32::MAX, 1, FLAT, [0.0, 1.0, 0.0]), 0);
    r.take(&data(0, 0, 2, FLAT, [0.0, 2.0, 0.0]), 4);
    assert_eq!(yaw(&r, 4), 2.0, "the number went round");
    r.take(&data(0, u32::MAX - 3, 0, FLAT, [0.0, 9.0, 0.0]), 5);
    assert_eq!(yaw(&r, 5), 2.0, "late");
    r.take(&data(0, 5000, 3, FLAT, [0.0, 3.0, 0.0]), 8);
    r.take(&data(0, 1, 4, FLAT, [0.0, 4.0, 0.0]), 12);
    assert_eq!(yaw(&r, 12), 4.0, "from the start again");
    r.take(&data(0, 1, 5, FLAT, [0.0, 5.0, 0.0]), 16);
    assert_eq!(yaw(&r, 16), 5.0, "a server that numbers nothing");
    r.take(&data(0, 0, 6, FLAT, [0.0, 6.0, 0.0]), 16 + HOLD_MS);
    assert_eq!(yaw(&r, 16 + HOLD_MS), 6.0, "a small step back after a gap");
}

#[test]
fn a_slot_is_the_wanted_one_or_the_first_with_motion() {
    let at = |slot, v| data(slot, v, u64::from(v), FLAT, [0.0, v as f32, 0.0]);
    let mut r = Reception::new(Some(2), 4);
    r.take(&at(0, 1), 0);
    assert_eq!(r.report(0).state, State::NoMotion, "another slot's");
    r.take(&at(2, 1), 1);
    assert_eq!((r.reading(), r.report(1).serial), (Some(2), 5));
    assert_eq!(r.asks(9, 1), [ask_info(9), ask_data(9, Some(2))]);

    let mut r = Reception::new(None, 0);
    r.take(&info(1, 2), 0);
    assert_eq!(
        r.asks(9, 0),
        [ask_info(9), ask_data(9, None), ask_data(9, Some(1))],
        "and by slot, for a server that needs it"
    );
    r.take(&data(0, 1, 1, STILL, STILL), 0);
    r.take(&at(1, 1), 1);
    r.take(&at(3, 2), 2);
    assert_eq!(r.reading(), Some(1), "one pad at a time");
    assert_eq!(r.asks(9, 2).len(), 2);
    r.take(&again(&at(1, 2), |d| d[31] = 0), 3);
    assert_eq!(r.report(3).state, State::NoMotion, "unplugged");
    r.take(&at(3, 3), 4);
    assert_eq!((r.reading(), r.report(4).serial), (Some(3), 2), "the next, another serial");
}

#[test]
fn only_this_pc_and_private_networks_are_asked() {
    let w = |ip: [u8; 4], port, pad| Want { pad, ip: u32::from_be_bytes(ip), port }.valid();
    assert!(
        w([127, 0, 0, 1], 26760, 1)
            && w([192, 168, 1, 9], 1, 5)
            && w([10, 1, 1, 1], 65535, 2)
            && w([169, 254, 1, 1], 9, 1)
    );
    assert!(
        !w([8, 8, 8, 8], 26760, 1)
            && !w([0, 0, 0, 0], 26760, 1)
            && !w([255; 4], 26760, 1)
            && !w([224, 0, 0, 1], 26760, 1)
    );
    assert!(!w([127, 0, 0, 1], 0, 1) && !w([127, 0, 0, 1], 65536, 1) && !w([127, 0, 0, 1], 26760, 6));
    assert!(Want::default().valid() && !w([127, 0, 0, 1], 26760, 0));
}

fn until(c: &Client, want: Want, state: State) -> Report {
    let began = Instant::now();
    loop {
        let r = c.report(want);
        if r.state == state {
            return r;
        }
        assert!(began.elapsed() < Duration::from_secs(20), "{state:?} never came: {r:?}");
        std::thread::sleep(Duration::from_millis(5));
    }
}

/// Answers one round of requests from `s`, with a yaw of `v`: the requests seen.
fn answer(s: &UdpSocket, v: f32) -> usize {
    let mut b = [0u8; 256];
    let mut asked = 0;
    while let Ok((n, from)) = s.recv_from(&mut b) {
        assert!(&b[..4] == b"DSUC" && crc32(&[&b[..8], &[0; 4], &b[12..n]]).to_le_bytes() == b[8..12]);
        asked += 1;
        if b[16] == 2 {
            s.send_to(&data(0, 1, 1, FLAT, [0.0, v, 0.0]), from).unwrap();
        }
    }
    asked
}

/// The whole client: no socket while off, a server that starts late, stops and starts again, one that is not asked not
/// heard, and the socket let go of.
#[test]
fn a_server_may_start_late_stop_and_come_back() {
    let bind = |port| {
        let s = UdpSocket::bind((Ipv4Addr::LOCALHOST, port)).unwrap();
        s.set_read_timeout(Some(Duration::from_millis(1300))).unwrap();
        s
    };
    let port = bind(0).local_addr().unwrap().port();
    let c = Client::default();
    assert_eq!(c.report(Want::default()), Report::default());
    assert!(!c.open() && guard(&c.thread).is_none(), "off: no thread, no socket");
    let want = Want { pad: 1, ip: 0x7f00_0001, port: port.into() };
    assert_eq!(c.report(want).state, State::Silent);
    std::thread::sleep(Duration::from_millis(300)); // (asked, with nothing there)
    let s = bind(port);
    s.set_read_timeout(Some(Duration::from_millis(1500))).unwrap();
    let t = std::thread::spawn(move || s.recv_from(&mut [0; 256]).map(|(_, from)| (s, from)));
    let (s, from) = t.join().unwrap().expect("asked again");
    assert!(from.ip().is_loopback());
    // (another program's packet to the client's port: not the server's, so the system drops it)
    bind(0).send_to(&data(0, 1, 1, FLAT, [0.0, 7.0, 0.0]), from).unwrap();
    std::thread::sleep(Duration::from_millis(50));
    assert_eq!(c.report(want).state, State::Silent, "a stranger's packet");
    s.set_read_timeout(Some(Duration::from_millis(1100))).unwrap();
    s.send_to(&data(0, 1, 1, FLAT, [0.0, 30.0, 0.0]), from).unwrap();
    let r = until(&c, want, State::Motion);
    assert!(c.open() && r.m[4] < -0.5);
    drop(s);
    assert_eq!(until(&c, want, State::NoMotion).m, [0.0; 6], "stopped");
    let s = bind(port);
    let h = std::thread::spawn(move || answer(&s, 60.0));
    until(&c, want, State::Motion);
    assert_eq!(c.report(Want::default()), Report::default());
    let began = Instant::now();
    while c.open() {
        assert!(began.elapsed() < Duration::from_secs(5), "the socket stays open");
        std::thread::sleep(Duration::from_millis(5));
    }
    assert!(h.join().unwrap() >= 2);
}
