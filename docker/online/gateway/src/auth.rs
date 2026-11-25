//! Two passwords: the game's lets people see, download and join; the owner's also lets them change things.
//! Every request carries one of them, so there are no cookies that another website could make use of.
use axum::http::HeaderMap;
use std::collections::HashMap;
use std::net::IpAddr;
use std::sync::Mutex;
use std::time::{Duration, Instant};

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct User {
    pub admin: bool,
}

#[derive(Debug, PartialEq)]
pub enum Check {
    Welcome(User),
    Wrong,
    /// too many wrong passwords from there
    Wait,
}

const WINDOW: Duration = Duration::from_secs(600);
const ATTEMPTS: usize = 12;
const SHORTEST_OWNER: usize = 12;

pub struct Login {
    game: String,
    owner: String,
    failures: Mutex<HashMap<String, Vec<Instant>>>,
}

fn same(a: &str, b: &str) -> bool {
    // takes equally long wherever they differ
    a.len() == b.len() && a.bytes().zip(b.bytes()).fold(0, |d, (x, y)| d | (x ^ y)) == 0
}

impl Login {
    pub fn new(game: &str, owner: &str) -> Login {
        Login { game: game.trim().into(), owner: owner.trim().into(), failures: Default::default() }
    }

    pub fn describe(&self) -> &'static str {
        match (self.game.is_empty(), self.owner.len() >= SHORTEST_OWNER) {
            (true, _) => "website: closed until PASSWORD is set",
            (_, false) => "website: no owner functions, since OWNER_PASSWORD has fewer than 12 characters",
            _ => "website: game and owner password are set",
        }
    }

    pub fn check(&self, from: &str, password: &str) -> Check {
        let mut failures = self.failures.lock().unwrap();
        let now = Instant::now();
        if failures.len() > 10_000 {
            failures.retain(|_, times| times.last().map_or(false, |t| now - *t < WINDOW));
        }
        let times = failures.entry(from.to_string()).or_default();
        times.retain(|t| now - *t < WINDOW);
        if times.len() >= ATTEMPTS {
            return Check::Wait;
        }
        if !self.game.is_empty() {
            if self.owner.len() >= SHORTEST_OWNER && same(password, &self.owner) {
                failures.remove(from);
                return Check::Welcome(User { admin: true });
            }
            if same(password, &self.game) {
                failures.remove(from);
                return Check::Welcome(User { admin: false });
            }
        }
        if !password.is_empty() {
            times.push(now);
        }
        Check::Wrong
    }
}

/// Somebody at home, whose browser opened the server by its number: the owner, without a password.
/// Every sign of a tunnel, of another name (a website that points its name here), or of another container rules that out.
pub fn is_home(peer: IpAddr, gateway: Option<IpAddr>, headers: &HeaderMap) -> bool {
    let home = match peer {
        IpAddr::V4(ip) => ip.octets()[0] == 10 || (ip.octets()[0] == 192 && ip.octets()[1] == 168),
        IpAddr::V6(_) => false,
    };
    // the machine itself, where the tunnel runs, shows up as the container's gateway
    let is_machine = gateway.map_or(true, |g| g == peer);
    let foreign = ["cf-connecting-ip", "cf-ray", "cf-visitor", "cdn-loop", "x-forwarded-for", "x-forwarded-proto", "forwarded", "x-real-ip"];
    let host = headers.get("host").and_then(|h| h.to_str().ok()).unwrap_or("");
    let by_number = host.rsplit_once(':').map_or(host, |x| x.0).parse::<std::net::Ipv4Addr>().is_ok();
    home && !is_machine && by_number && !foreign.iter().any(|f| headers.contains_key(*f)) && headers.contains_key("x-alice-key")
}

/// The container's way out, from the kernel's table.
pub fn gateway() -> Option<IpAddr> {
    parse_gateway(&std::fs::read_to_string("/proc/net/route").ok()?)
}
fn parse_gateway(table: &str) -> Option<IpAddr> {
    let line = table.lines().skip(1).map(|l| l.split_whitespace().collect::<Vec<_>>()).find(|f| f.len() > 2 && f[1] == "00000000")?;
    Some(IpAddr::from(u32::from_str_radix(line[2], 16).ok()?.to_le_bytes()))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn home_is_recognised() {
        let ip = |t: &str| t.parse::<IpAddr>().unwrap();
        let g = parse_gateway("Iface Destination Gateway Flags\neth0 00000000 010011AC 0003\neth0 000011AC 00000000 0001\n");
        assert_eq!(g, Some(ip("172.17.0.1")));
        let headers = |list: &[(&'static str, &'static str)]| {
            let mut h = HeaderMap::new();
            for (k, v) in list {
                h.insert(*k, v.parse().unwrap());
            }
            h
        };
        let good = [("host", "192.168.68.83:18084"), ("x-alice-key", "")];
        let pc = ip("192.168.68.50");
        assert!(is_home(pc, g, &headers(&good)));
        for other in ["172.17.0.1", "172.17.0.5", "8.8.8.8", "127.0.0.1", "100.64.0.1", "::1"] {
            assert!(!is_home(ip(other), g, &headers(&good)), "{other}");
        }
        assert!(!is_home(pc, None, &headers(&good)), "unknown gateway");
        assert!(!is_home(pc, Some(pc), &headers(&good)), "the tunnel's machine");
        for sign in ["cf-connecting-ip", "cf-ray", "x-forwarded-for", "cdn-loop"] {
            assert!(!is_home(pc, g, &headers(&[good[0], good[1], (sign, "x")])), "{sign}");
        }
        assert!(!is_home(pc, g, &headers(&[("host", "vicky.example.com"), good[1]])), "by name");
        assert!(!is_home(pc, g, &headers(&[good[0]])), "a foreign website's form");
    }

    #[test]
    fn passwords() {
        let l = Login::new("game", "a long owner password");
        assert_eq!(l.check("a", "game"), Check::Welcome(User { admin: false }));
        assert_eq!(l.check("a", "a long owner password"), Check::Welcome(User { admin: true }));
        for wrong in ["", "gam", "games", "Game", "a long owner passwore"] {
            assert_eq!(l.check("a", wrong), Check::Wrong, "{wrong}");
        }
    }

    #[test]
    fn short_owner_password_gives_nothing_and_no_password_lets_nobody_in() {
        assert_eq!(Login::new("game", "short").check("a", "short"), Check::Wrong);
        assert_eq!(Login::new("game", "").check("a", ""), Check::Wrong);
        assert_eq!(Login::new("", "").check("a", ""), Check::Wrong);
        assert_eq!(Login::new("", "a long owner password").check("a", "a long owner password"), Check::Wrong);
    }

    #[test]
    fn guessing_is_stopped_for_that_visitor_only() {
        let l = Login::new("game", "");
        for _ in 0..ATTEMPTS {
            assert_eq!(l.check("bad", "guess"), Check::Wrong);
        }
        assert_eq!(l.check("bad", "game"), Check::Wait);
        assert_eq!(l.check("good", "game"), Check::Welcome(User { admin: false }));
        for _ in 0..100 {
            assert_eq!(l.check("visitor", ""), Check::Wrong); // just opening the page
        }
        assert_eq!(l.check("visitor", "game"), Check::Welcome(User { admin: false }));
    }
}
