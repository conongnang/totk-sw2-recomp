//! `longshot-builder dev motion`: what motion a controller gives this PC, for a controller whose motion does not reach
//! the game (docs/dev/reference/input.md, "Motion from a DSU server").
//!
//! Three looks, one line a second each: the HID interfaces of Flydigi's controllers (or of `--vendor`'s) with the
//! reports they send, opened for reading alone, so nothing is sent to the controller; a DSU server's motion, as the
//! game's Motion from a DSU server asks for it; and with `--sdl`, the controllers and sensors SDL3 finds as the game
//! finds them. The last is not only a look: SDL3's drivers talk to the controllers they know, and its Flydigi one takes
//! the controller from its own program while that allows it. SDL3 is the one beside the builder, or in `--sdl-from`'s
//! folder.

use build_core::dsu;
use build_core::hid_imu::{Hid, Read, Sys};
use build_core::pads::{self, Devices};
use std::net::{Ipv4Addr, SocketAddrV4};
use std::path::PathBuf;
use std::process::ExitCode;
use std::time::{Duration, Instant};

/// The command's words.
pub const USAGE: &str =
    "longshot-builder dev motion [--server <a.b.c.d>[:<port>]] [--pad 1-4] [--vendor <hex>] [--seconds N]
                                   [--sdl | --sdl-from <folder>]";
/// Flydigi's USB vendor, and the one its older controllers use.
const FLYDIGI: [u16; 2] = [0x37d7, 0x04b4];
/// SDL 3.4.20's Flydigi driver: its input report's start (SDL_hidapi_flydigi.c, HandlePacketV2).
const INPUT: [u8; 3] = [0x5a, 0xa5, 0xef];

struct Asked {
    server: dsu::Want,
    vendors: Vec<u16>,
    seconds: u64,
    sdl: bool,
    sdl_from: Option<PathBuf>,
}

fn asked(args: &[String]) -> Option<Asked> {
    let mut a = Asked {
        server: dsu::Want { pad: 1, ip: Ipv4Addr::LOCALHOST.into(), port: 26760 },
        vendors: FLYDIGI.to_vec(),
        seconds: 15,
        sdl: false,
        sdl_from: None,
    };
    let mut it = args.iter();
    while let Some(k) = it.next() {
        match k.as_str() {
            "--sdl" => a.sdl = true,
            "--sdl-from" => (a.sdl, a.sdl_from) = (true, Some(it.next()?.into())),
            "--seconds" => a.seconds = it.next()?.parse().ok().filter(|n| (1..=3600).contains(n))?,
            "--vendor" => a.vendors = vec![u16::from_str_radix(it.next()?.trim_start_matches("0x"), 16).ok()?],
            "--pad" => a.server.pad = 1 + it.next()?.parse::<u32>().ok().filter(|n| (1..=4).contains(n))?,
            "--server" => {
                let v = it.next()?;
                let at = v.parse().ok().or_else(|| Some(SocketAddrV4::new(v.parse().ok()?, 26760)))?;
                (a.server.ip, a.server.port) = ((*at.ip()).into(), at.port().into());
            }
            _ => return None,
        }
    }
    a.server.valid().then_some(a)
}

/// A Flydigi input report's motion as SDL 3.4.20 reads it (gyroscope in degrees a second, accelerometer in g, SDL's
/// axes): `None` for another report. SDL's reading of it, not checked against a controller here.
fn flydigi(report: &[u8]) -> Option<([f32; 3], [f32; 3])> {
    let p = if report.first() == Some(&INPUT[0]) { report } else { report.get(1..)? };
    if p.len() < 31 || p[..3] != INPUT {
        return None;
    }
    let v = |i: usize| f32::from(i16::from_le_bytes([p[i], p[i + 1]]));
    let turn = |x: f32| x * 2000.0 / 32768.0;
    Some(([turn(v(17)), turn(v(21)), turn(-v(19))], [v(23) / 4096.0, v(27) / 4096.0, -v(25) / 4096.0]))
}

struct Node<D> {
    name: String,
    dev: D,
    reports: u32,
    last: Vec<u8>,
}

/// `dev motion`.
pub fn run(args: &[String]) -> ExitCode {
    let Some(a) = asked(args) else {
        crate::output::error(format_args!(
            "usage: {USAGE}\n(the server: this PC's or a private network's IPv4 address)"
        ));
        return ExitCode::from(2);
    };
    let say = |s: String| crate::output::stdout(format_args!("{s}"));
    let mut nodes = Vec::new();
    for n in Sys.every().into_iter().filter(|n| a.vendors.contains(&n.vendor)) {
        // (which of the device's interfaces and collections: `mi_02&col01`, without its instance id)
        let part = n.path.split('#').nth(1).unwrap_or(&n.path).to_owned();
        let name = format!("{:04x}:{:04x} {part}", n.vendor, n.product);
        match Sys.open(&n.path, false) {
            Some(dev) => nodes.push(Node { name, dev, reports: 0, last: Vec::new() }),
            None => say(format!("hid: {name}: not readable (no input reports, or another program holds it alone)")),
        }
    }
    for n in &nodes {
        say(format!("hid: {}: opened for reading", n.name));
    }
    if nodes.is_empty() {
        let v: Vec<String> = a.vendors.iter().map(|v| format!("{v:04x}")).collect();
        say(format!("hid: no readable interface of vendor {}", v.join(" or ")));
    }
    let sdl = a.sdl.then(|| pads::shared(a.sdl_from.as_deref(), Vec::new)).filter(|s| s.available() && s.start());
    if a.sdl && sdl.is_none() {
        say("sdl: SDL3 was not found beside the builder (--sdl-from <folder> names another place)".to_owned());
    }
    let mut held: Vec<(u32, usize)> = Vec::new();
    let client = dsu::Client::default();
    let began = Instant::now();
    let mut told = 0;
    let mut buf = [0u8; 256];
    while told < a.seconds {
        for n in &mut nodes {
            while let Read::Got(len) = Sys.read(&mut n.dev, &mut buf) {
                n.reports += 1;
                n.last = buf[..len].to_vec();
            }
        }
        if let Some(s) = sdl {
            s.update();
            for id in s.list() {
                if !held.iter().any(|h| h.0 == id)
                    && let Some(pad) = s.open(id)
                {
                    (1..=2).filter(|t| s.has_sensor(pad, *t)).for_each(|t| {
                        s.sensor_enable(pad, t, true);
                    });
                    held.push((id, pad));
                }
            }
        }
        let r = client.report(a.server);
        if began.elapsed().as_secs() > told {
            told += 1;
            for n in &mut nodes {
                let hex: String = n.last.iter().take(32).map(|b| format!("{b:02x}")).collect();
                let read = flydigi(&n.last)
                    .map(|(g, a)| format!("; read as SDL does: gyro {g:.1?} deg/s, accel {a:.2?} g"))
                    .unwrap_or_default();
                say(format!("{told:3} s hid {}: {} reports/s {hex}{read}", n.name, n.reports));
                n.reports = 0;
            }
            for (_, pad) in &held {
                let Some(s) = sdl else { break };
                let i = s.info(*pad);
                let (acc, gyr) = (s.sensor(*pad, 1), s.sensor(*pad, 2));
                say(format!(
                    "{told:3} s sdl {:04x}:{:04x} {}: gyro {gyr:.2?} rad/s, accel {acc:.2?} m/s2",
                    i.vendor, i.product, i.name
                ));
            }
            let at = SocketAddrV4::new(a.server.ip.into(), a.server.port as u16);
            say(match r.state {
                dsu::State::Motion => {
                    format!("{told:3} s dsu {at}: gyro {:.2?} rad/s, accel {:.2?} m/s2", &r.m[3..], &r.m[..3])
                }
                dsu::State::NoMotion => format!("{told:3} s dsu {at}: answers, no motion"),
                _ => format!("{told:3} s dsu {at}: no answer"),
            });
        }
        std::thread::sleep(Duration::from_millis(4));
    }
    for (_, pad) in held {
        if let Some(s) = sdl {
            s.close(pad);
        }
    }
    nodes.into_iter().for_each(|n| Sys.close(n.dev));
    ExitCode::SUCCESS
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_words_and_the_report_are_read() {
        let words = |s: &str| asked(&s.split_whitespace().map(str::to_owned).collect::<Vec<_>>());
        let a = words("--server 192.168.1.5 --pad 2 --seconds 3 --vendor 0x37d7").unwrap();
        assert_eq!((a.server.pad, a.server.port, a.seconds, a.sdl), (3, 26760, 3, false));
        assert_eq!(a.vendors, [0x37d7]);
        assert!(words("--server 8.8.8.8").is_none() && words("--pad 5").is_none() && words("--what").is_none());
        let mut p = vec![0u8; 32];
        p[..3].copy_from_slice(&INPUT);
        p[17..19].copy_from_slice(&16384i16.to_le_bytes());
        p[27..29].copy_from_slice(&4096i16.to_le_bytes());
        let want = Some(([1000.0, 0.0, 0.0], [0.0, 1.0, 0.0]));
        assert_eq!(flydigi(&p), want);
        p.insert(0, 4);
        assert_eq!(flydigi(&p), want, "behind a report number");
        assert_eq!(flydigi(&p[..20]), None);
        assert_eq!(flydigi(&[]), None);
    }
}
