//! The Motion server address row (`motion_server_address`): a DSU (Cemuhook UDP) server's address as the player types
//! it, for the builder, which asks the server (build_core::dsu; its own rules hold there too).

use std::net::Ipv4Addr;

/// The row's key.
pub const ADDRESS: &str = "motion_server_address";
/// The protocol's usual port, and the address meant by an empty text: this PC's.
pub const PORT: u16 = 26760;

/// `a.b.c.d`, `a.b.c.d:port`, `localhost` or `localhost:port` read; empty, this PC and the usual port. Only an address of
/// this PC or a private network, as the builder takes no other; a name would have to be looked up on the network.
pub fn address(text: &str) -> Result<(Ipv4Addr, u16), String> {
    let t = text.trim();
    let (host, port) = match t.rsplit_once(':') {
        Some((h, p)) => (h.trim_end(), p.trim_start().parse().ok().filter(|p| *p != 0)),
        None => (t, Some(PORT)),
    };
    let ip = if t.is_empty() || host.eq_ignore_ascii_case("localhost") {
        Some(Ipv4Addr::LOCALHOST)
    } else {
        host.parse::<Ipv4Addr>().ok().filter(|ip| ip.is_loopback() || ip.is_private() || ip.is_link_local())
    };
    ip.zip(port).ok_or_else(|| {
        "Type the IPv4 address of this PC or of a device on your home network, then a colon and the port: 127.0.0.1:26760."
            .to_owned()
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_address_is_this_pc_s_or_a_private_network_s() {
        let ok = |t: &str, ip: [u8; 4], port| assert_eq!(address(t), Ok((Ipv4Addr::from(ip), port)), "{t:?}");
        ok("127.0.0.1:26760", [127, 0, 0, 1], 26760);
        ok("", [127, 0, 0, 1], PORT);
        ok(" 192.168.1.20 ", [192, 168, 1, 20], PORT);
        ok("LocalHost:26761", [127, 0, 0, 1], 26761);
        ok("10.0.0.2:65535", [10, 0, 0, 2], 65535);
        for bad in [
            "8.8.8.8",
            "8.8.8.8:26760",
            "127.0.0.1:0",
            "127.0.0.1:65536",
            "127.0.0.1:",
            ":26760",
            "phone",
            "1.2.3",
            "::1",
            "0.0.0.0",
            "255.255.255.255",
        ] {
            assert!(address(bad).is_err(), "{bad:?}");
        }
    }
}
