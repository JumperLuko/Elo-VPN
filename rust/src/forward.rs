// SPDX-License-Identifier: GPL-3.0-or-later
//! What comes to a port of this PC goes to another PC, and the answers back.
//!
//! It runs in a process of its own, one for each rule of src/forward.h, without
//! any permission, and ends with the rule. The bytes are not looked at. The one
//! at the other end only sees this PC.
//!
//! One loop sleeps until something arrives: nothing runs while nobody uses it.
//! Each connection has room for what one side did not take yet, and the other
//! side is not read again before it is gone, so a slow one holds back whoever
//! sends to it, and nobody else.
use crate::border::sys::{self, Answer, Fd, PollFd, IN, OUT};

const CONNS: usize = 256;
const EACH: usize = 64; // of one address: a single one does not take all the places
const LISTEN: usize = 128;
const BUF: usize = 32768;
const BIG: usize = 65536; // the longest datagram
const CONNECT: i64 = 10_000;
const QUIET: i64 = 120_000; // a UDP one ends when nobody speaks for this long
const TOLD: i64 = 1000;
const TURNS: u32 = 8; // of one connection, before the others have theirs
const FIRST: Fd = 4; // the sockets that listen, and before them the one that tells

/// From one side to the other.
struct Way {
    at: usize,
    len: usize,
    end: bool, // nothing else comes, and the other side knows
    buf: [u8; BUF],
}

struct Conn {
    used: bool,
    udp: bool,
    asking: bool, // the other PC did not answer yet
    a: Fd,        // who came; of UDP the one that listens
    b: Fd,        // the other PC
    ip: u32,
    port: u16,
    seen: i64,
    go: Way,
    back: Way,
}

/// All zero is a good one: that is how C lends it.
pub struct Forward {
    conns: [Conn; CONNS],
    polls: [PollFd; 1 + LISTEN + 2 * CONNS],
    big: [u8; BIG],
    told: [u8; 2 + 6 * EACH],
    last: u8, // 1 = the other PC answers, 2 = it does not
    news: bool,
    told_at: i64,
}

/// Where it goes: the first port that listens goes to `port`, the next to the next.
pub struct Rule {
    pub ip: u32,
    pub port: u16,
    pub ports: u16,
    pub tcp: bool,
    pub udp: bool,
    /// Who may come: `ip & mask == net`. 0 and 0 when the firewall decides.
    pub net: u32,
    pub mask: u32,
}

impl Rule {
    fn lets(&self, ip: u32) -> bool {
        ip & self.mask == self.net
    }
    fn protos(&self) -> usize {
        usize::from(self.tcp).wrapping_add(usize::from(self.udp))
    }
    fn listens(&self) -> usize {
        usize::from(self.ports).saturating_mul(self.protos()).min(LISTEN)
    }
    /// of the socket number i: its port there, and whether it is UDP
    fn of(&self, i: usize) -> (u16, bool) {
        let both = self.protos() == 2;
        let n = if both { i >> 1 } else { i };
        (self.port.wrapping_add(n as u16), if both { i & 1 == 1 } else { self.udp })
    }
}

enum Step {
    Wait,
    More,
    Dead,
}

impl Way {
    fn clear(&mut self) {
        (self.at, self.len, self.end) = (0, 0, false);
    }
    fn step(&mut self, from: Fd, to: Fd) -> Step {
        if self.len == 0 {
            if self.end {
                return Step::Wait;
            }
            match sys::recv(from, &mut self.buf) {
                Answer::Some(0) => {
                    self.end = true;
                    sys::no_more(to);
                    return Step::Wait;
                }
                Answer::Some(n) => (self.at, self.len) = (0, n.min(BUF)),
                Answer::Later => return Step::Wait,
                Answer::Bad => return Step::Dead,
            }
        }
        let full = self.len == BUF;
        let Some(rest) = self.buf.get(self.at..self.at.saturating_add(self.len)) else { return Step::Dead };
        match sys::send(to, rest) {
            Answer::Some(n) if n >= self.len => self.len = 0,
            Answer::Some(n) => {
                self.at = self.at.saturating_add(n);
                self.len = self.len.saturating_sub(n);
                return Step::Wait;
            }
            Answer::Later => return Step::Wait,
            Answer::Bad => return Step::Dead,
        }
        if full { Step::More } else { Step::Wait }
    }
    fn pump(&mut self, from: Fd, to: Fd) -> bool {
        for _ in 0..TURNS {
            match self.step(from, to) {
                Step::More => {}
                Step::Wait => return true,
                Step::Dead => return false,
            }
        }
        true
    }
}

impl Conn {
    fn close(&mut self) {
        if !self.udp {
            sys::close(self.a);
        }
        sys::close(self.b);
        self.used = false;
    }
    fn begin(&mut self, a: Fd, b: Fd, ip: u32, port: u16, now: i64, udp: bool) {
        (self.used, self.udp, self.asking, self.a, self.b, self.ip, self.port, self.seen) = (true, udp, !udp, a, b, ip, port, now);
        self.go.clear();
        self.back.clear();
    }
    /// what to wait for, of who came and of the other PC
    fn waits(&self) -> (i16, i16) {
        if self.udp {
            return (0, IN);
        }
        if self.asking {
            return (0, OUT);
        }
        let side = |reads: &Way, writes: &Way| (if reads.len == 0 && !reads.end { IN } else { 0 }) | if writes.len > 0 { OUT } else { 0 };
        (side(&self.go, &self.back), side(&self.back, &self.go))
    }
    fn ends(&self) -> i64 {
        if self.udp {
            self.seen.saturating_add(QUIET)
        } else if self.asking {
            self.seen.saturating_add(CONNECT)
        } else {
            i64::MAX
        }
    }
}

impl Forward {
    fn count(&self, ip: u32) -> usize {
        self.conns.iter().filter(|c| c.used && c.ip == ip).count()
    }
    /// A place for this address, or none. Among its own UDP ones the oldest makes room.
    fn place(&mut self, ip: u32, udp: bool) -> Option<&mut Conn> {
        if self.count(ip) >= EACH || self.conns.iter().all(|c| c.used) {
            if !udp {
                return None;
            }
            let old = self.conns.iter_mut().filter(|c| c.used && c.udp && c.ip == ip).min_by_key(|c| c.seen)?;
            old.close();
            return Some(old);
        }
        self.conns.iter_mut().find(|c| !c.used)
    }
    fn came(&mut self, rule: &Rule, listen: Fd, port: u16, now: i64) {
        for _ in 0..TURNS {
            let Some((a, ip, from)) = sys::accept(listen) else { return };
            let Some(c) = (if rule.lets(ip) { self.place(ip, false) } else { None }) else {
                sys::close(a);
                continue;
            };
            let Some(b) = sys::connect(rule.ip, port, false) else {
                sys::close(a);
                continue;
            };
            c.begin(a, b, ip, from, now, false);
            self.news = true;
        }
    }
    fn datagrams(&mut self, rule: &Rule, listen: Fd, port: u16, now: i64) {
        for _ in 0..64 {
            let Some((n, ip, from)) = sys::recv_from(listen, &mut self.big) else { return };
            if !rule.lets(ip) {
                continue;
            }
            let known = self.conns.iter().position(|c| c.used && c.udp && c.a == listen && c.ip == ip && c.port == from);
            let c = match known.and_then(|i| self.conns.get_mut(i)) {
                Some(c) => c,
                None => {
                    let Some(c) = self.place(ip, true) else { continue };
                    let Some(b) = sys::connect(rule.ip, port, true) else { continue };
                    c.begin(listen, b, ip, from, now, true);
                    self.news = true;
                    let Some(c) = self.conns.iter_mut().find(|c| c.used && c.b == b) else { continue };
                    c
                }
            };
            c.seen = now;
            let Some(data) = self.big.get(..n) else { continue };
            sys::send(c.b, data);
        }
    }
    /// one connection, when something happened in it; the answer is whether it goes on
    fn turn(&mut self, i: usize, now: i64) {
        let Some(c) = self.conns.get_mut(i) else { return };
        let was = self.last;
        let mut on = true;
        if c.udp {
            for _ in 0..64 {
                match sys::recv(c.b, &mut self.big) {
                    Answer::Some(n) => {
                        (c.seen, self.last) = (now, 1);
                        if let Some(data) = self.big.get(..n) {
                            sys::send_to(c.a, data, c.ip, c.port);
                        }
                    }
                    Answer::Later => break,
                    Answer::Bad => {
                        self.last = 2; // nobody has this port there, now
                        break;
                    }
                }
            }
        } else {
            if c.asking {
                c.asking = false;
                on = sys::connected(c.b);
                self.last = if on { 1 } else { 2 };
            }
            on = on && c.go.pump(c.a, c.b) && c.back.pump(c.b, c.a) && !(c.go.end && c.back.end);
        }
        if !on {
            c.close();
            self.news = true;
        }
        self.news |= was != self.last;
    }
    /// who uses it, for the service: last, how many, and each address with its connections
    fn tell(&mut self) -> bool {
        let mut n: u8 = 0;
        let mut out = self.told.chunks_exact_mut(1);
        let (Some(h), Some(k)) = (out.next(), out.next()) else { return false };
        h.fill(self.last);
        for (i, c) in self.conns.iter().enumerate() {
            if !c.used || self.conns.iter().take(i).any(|x| x.used && x.ip == c.ip) {
                continue;
            }
            let many = self.conns.iter().filter(|x| x.used && x.ip == c.ip).count() as u16;
            if usize::from(n) >= EACH {
                break;
            }
            for (to, from) in out.by_ref().take(6).zip(c.ip.to_be_bytes().into_iter().chain(many.to_be_bytes())) {
                to.fill(from);
            }
            n = n.wrapping_add(1);
        }
        k.fill(n);
        let len = usize::from(n).wrapping_mul(6).wrapping_add(2);
        self.told.get(..len).is_some_and(|b| !matches!(sys::send(3, b), Answer::Bad))
    }
    /// Until the service goes, or takes the rule away by ending this process.
    pub fn run(&mut self, rule: &Rule) {
        let listens = rule.listens();
        loop {
            let now = sys::now();
            let mut until = i64::MAX;
            for c in self.conns.iter_mut().filter(|c| c.used) {
                if c.ends() <= now {
                    if c.asking {
                        self.last = 2;
                    }
                    c.close();
                    self.news = true;
                } else {
                    until = until.min(c.ends());
                }
            }
            if self.news {
                let next = self.told_at.saturating_add(TOLD);
                if next <= now {
                    (self.news, self.told_at) = (false, now);
                    if !self.tell() {
                        return;
                    }
                } else {
                    until = until.min(next);
                }
            }
            let mut polls = self.polls.iter_mut();
            let mut n: usize = 0;
            let mut add = |fd: Fd, wants: i16| {
                if let Some(p) = polls.next() {
                    *p = PollFd { fd, wants, got: 0 };
                    n = n.wrapping_add(1);
                }
            };
            add(3, IN);
            for i in 0..listens {
                add(FIRST.wrapping_add(i as Fd), IN);
            }
            for c in &self.conns {
                let (a, b) = c.waits();
                // one that waits for nothing is left out, or a side that went away would wake this up without end
                add(if c.used && a != 0 { c.a } else { -1 }, a);
                add(if c.used && b != 0 { c.b } else { -1 }, b);
            }
            let Some(list) = self.polls.get_mut(..n) else { return };
            if !sys::poll(list, if until == i64::MAX { -1 } else { until.saturating_sub(now).saturating_add(1) }) {
                continue;
            }
            let now = sys::now();
            if self.polls.first().is_some_and(|p| p.got != 0) {
                return; // the service is gone
            }
            for i in 0..listens {
                if self.polls.get(i.wrapping_add(1)).is_some_and(|p| p.got != 0) {
                    let (port, udp) = rule.of(i);
                    let fd = FIRST.wrapping_add(i as Fd);
                    if udp {
                        self.datagrams(rule, fd, port, now);
                    } else {
                        self.came(rule, fd, port, now);
                    }
                }
            }
            for i in 0..CONNS {
                let at = i.wrapping_mul(2).wrapping_add(listens).wrapping_add(1);
                // one that began just now has another number in its place: nothing was asked about it yet
                let got = self.conns.get(i).is_some_and(|c| {
                    let of = |k: usize, fd: Fd| self.polls.get(k).is_some_and(|p| p.got != 0 && p.fd == fd);
                    c.used && (of(at, c.a) || of(at.wrapping_add(1), c.b))
                });
                if got {
                    self.turn(i, now);
                }
            }
        }
    }
}
