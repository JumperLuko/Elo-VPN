// SPDX-License-Identifier: GPL-3.0-or-later
//! Where C and Rust meet, and the only file with `unsafe`. The other side is
//! src/rust.h. The memory is always of C: it lends it for the time of a call,
//! nothing here keeps a pointer, and there is nothing for C to free.
#![allow(unsafe_code)]
use crate::{
    book::{Book, MAX},
    council, desk,
    forward::{Forward, Rule},
    names, onion, tree,
};
use core::{ffi::c_int, slice};

/// See src/rust.h. The length of the joined book, or -1.
///
/// # Safety
/// `a` and `b` can be read for `an` and `bn` bytes, `out` can be written for
/// `cap`, and `out` is apart from both.
#[no_mangle]
pub unsafe extern "C" fn rust_book_join(a: *const u8, an: usize, b: *const u8, bn: usize, out: *mut u8, cap: usize) -> c_int {
    if a.is_null() || b.is_null() || out.is_null() || an > MAX || bn > MAX {
        return -1;
    }
    // SAFETY: not null and not longer than MAX, looked at above; the rest is what C promises
    let (a, b, out) = unsafe { (slice::from_raw_parts(a, an), slice::from_raw_parts(b, bn), slice::from_raw_parts_mut(out, cap.min(MAX))) };
    let joined = Book::read(a).zip(Book::read(b)).and_then(|(a, b)| a.join(b, out));
    joined.and_then(|n| c_int::try_from(n).ok()).unwrap_or(-1)
}

/// See src/rust.h. Where the book begins, or -1.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_council_book(b: *const u8, n: usize) -> c_int {
    if b.is_null() || n > council::MOST {
        return -1;
    }
    // SAFETY: not null and not longer than MOST, looked at above; the rest is what C promises
    let b = unsafe { slice::from_raw_parts(b, n) };
    council::book_at(b).and_then(|at| c_int::try_from(at).ok()).unwrap_or(-1)
}

/// See src/rust.h. How many slips there are, or -1.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_desk_slips(b: *const u8, n: usize) -> c_int {
    if b.is_null() || n > desk::MOST {
        return -1;
    }
    // SAFETY: not null and not longer than MOST, looked at above; the rest is what C promises
    let b = unsafe { slice::from_raw_parts(b, n) };
    desk::read(b).and_then(|slips| c_int::try_from(slips).ok()).unwrap_or(-1)
}

/// See src/rust.h. The length of the joined posts, or -1.
///
/// # Safety
/// `a` and `b` can be read for `an` and `bn` bytes, `out` can be written for
/// `cap`, and `out` is apart from both.
#[no_mangle]
pub unsafe extern "C" fn rust_posts_join(a: *const u8, an: usize, b: *const u8, bn: usize, out: *mut u8, cap: usize) -> c_int {
    if a.is_null() || b.is_null() || out.is_null() || an > desk::POSTS_MAX || bn > desk::POSTS_MAX {
        return -1;
    }
    // SAFETY: not null and not longer than POSTS_MAX, looked at above; the rest is what C promises
    let (a, b, out) = unsafe { (slice::from_raw_parts(a, an), slice::from_raw_parts(b, bn), slice::from_raw_parts_mut(out, cap.min(desk::POSTS_MAX))) };
    desk::join(a, b, out).and_then(|n| c_int::try_from(n).ok()).unwrap_or(-1)
}

/// See src/rust.h. The length of the first line, or -1.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_tree_line(b: *const u8, n: usize) -> c_int {
    if b.is_null() {
        return -1;
    }
    // SAFETY: not null, looked at above; the rest is what C promises
    let b = unsafe { slice::from_raw_parts(b, n.min(tree::LINE_MAX)) };
    tree::length(b).and_then(|n| c_int::try_from(n).ok()).unwrap_or(-1)
}

/// See src/rust.h. The length of the joined line, or -1.
///
/// # Safety
/// `a` and `b` can be read for `an` and `bn` bytes, `out` can be written for
/// `cap`, and `out` is apart from both.
#[no_mangle]
pub unsafe extern "C" fn rust_tree_join(a: *const u8, an: usize, b: *const u8, bn: usize, out: *mut u8, cap: usize) -> c_int {
    if a.is_null() || b.is_null() || out.is_null() {
        return -1;
    }
    // SAFETY: not null, looked at above; the rest is what C promises
    let (a, b, out) = unsafe { (slice::from_raw_parts(a, an.min(tree::LINE_MAX)), slice::from_raw_parts(b, bn.min(tree::LINE_MAX)), slice::from_raw_parts_mut(out, cap.min(tree::LINE_MAX))) };
    tree::join(a, b, out).and_then(|n| c_int::try_from(n).ok()).unwrap_or(-1)
}

/// See src/rust.h. 1 for a name that is as it should be.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_name_good(b: *const u8, n: usize) -> c_int {
    if b.is_null() || n > names::MOST {
        return 0;
    }
    // SAFETY: not null and not longer than MOST, looked at above; the rest is what C promises
    c_int::from(names::good(unsafe { slice::from_raw_parts(b, n) }))
}

/// See src/rust.h. How long the frame is that b begins with, 0 when it is not
/// whole yet, or -1.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_onion_frame(b: *const u8, n: usize) -> c_int {
    if b.is_null() {
        return -1;
    }
    // SAFETY: not null, looked at above; the rest is what C promises
    let b = unsafe { slice::from_raw_parts(b, n.min(onion::FRAME + 2)) };
    onion::frame(b).and_then(|n| c_int::try_from(n).ok()).unwrap_or(-1)
}

/// See src/rust.h. How to use this invitation, or -1.
///
/// # Safety
/// `b` can be read for `n` bytes.
#[no_mangle]
pub unsafe extern "C" fn rust_onion_text(b: *const u8, n: usize) -> c_int {
    if b.is_null() {
        return -1;
    }
    // SAFETY: not null, looked at above; the rest is what C promises
    onion::text(unsafe { slice::from_raw_parts(b, n.min(onion::FRAME)) }).map_or(-1, c_int::from)
}

/// The compiler wants one. Nothing gets here: tests/rust.sh looks that no code
/// that can panic is left in the library.
#[cfg(not(test))]
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    extern "C" {
        fn abort() -> !;
    }
    // SAFETY: abort() of the C library takes nothing and does not come back
    unsafe { abort() }
}

/// See src/rust.h. How much memory `rust_forward` needs, all zero.
#[no_mangle]
pub extern "C" fn rust_forward_room() -> usize {
    core::mem::size_of::<Forward>()
}

/// See src/rust.h. Comes back when the service is gone.
///
/// # Safety
/// `room` is `rust_forward_room()` bytes, all zero, at the beginning of a page,
/// and nobody else uses them.
#[no_mangle]
pub unsafe extern "C" fn rust_forward(room: *mut u8, ip: u32, port: u16, ports: u16, protos: c_int, net: u32, mask: u32) {
    if room.is_null() {
        return;
    }
    // SAFETY: all zero is a good Forward, which has only numbers, and `bool`s that are false; the rest is what C promises
    let f = unsafe { &mut *room.cast::<Forward>() };
    f.run(&Rule { ip, port, ports, tcp: protos & 1 != 0, udp: protos & 2 != 0, net, mask });
}

/// The few things of the system that forward.rs asks for. Addresses and ports
/// are numbers here, and in the order of the network only in this file.
pub mod sys {
    use core::ffi::{c_int, c_short, c_ulong, c_void};
    pub type Fd = c_int;
    pub const IN: i16 = 1;
    pub const OUT: i16 = 4;
    #[repr(C)]
    pub struct PollFd {
        pub fd: Fd,
        pub wants: c_short,
        pub got: c_short,
    }
    #[repr(C)]
    #[derive(Default)]
    struct Addr {
        family: u16,
        port: u16, // as the network has it
        ip: u32,   // and this one
        rest: [u8; 8],
    }
    #[repr(C)]
    #[derive(Default)]
    struct Time {
        s: i64,
        ns: i64,
    }
    pub enum Answer {
        Some(usize),
        Later,
        Bad,
    }
    const ADDR: u32 = core::mem::size_of::<Addr>() as u32;
    const INET: c_int = 2;
    const STREAM: c_int = 1;
    const DGRAM: c_int = 2;
    const QUIET: c_int = 0o4000 | 0o2000000; // SOCK_NONBLOCK, SOCK_CLOEXEC
    const NOSIGNAL: c_int = 0x4000;
    const EINTR: c_int = 4;
    const EAGAIN: c_int = 11;
    const EINPROGRESS: c_int = 115;
    extern "C" {
        fn __errno_location() -> *mut c_int;
        #[link_name = "poll"]
        fn poll_(p: *mut PollFd, n: c_ulong, ms: c_int) -> c_int;
        fn recvfrom(fd: Fd, b: *mut c_void, n: usize, flags: c_int, a: *mut Addr, an: *mut u32) -> isize;
        fn sendto(fd: Fd, b: *const c_void, n: usize, flags: c_int, a: *const Addr, an: u32) -> isize;
        fn accept4(fd: Fd, a: *mut Addr, an: *mut u32, flags: c_int) -> Fd;
        fn socket(family: c_int, kind: c_int, proto: c_int) -> Fd;
        #[link_name = "connect"]
        fn connect_(fd: Fd, a: *const Addr, an: u32) -> c_int;
        fn setsockopt(fd: Fd, level: c_int, name: c_int, v: *const c_void, n: u32) -> c_int;
        fn getsockopt(fd: Fd, level: c_int, name: c_int, v: *mut c_void, n: *mut u32) -> c_int;
        fn shutdown(fd: Fd, how: c_int) -> c_int;
        #[link_name = "close"]
        fn close_(fd: Fd) -> c_int;
        fn clock_gettime(clock: c_int, t: *mut Time) -> c_int;
    }
    fn errno() -> c_int {
        // SAFETY: the C library always has one for this thread
        unsafe { *__errno_location() }
    }
    fn answer(n: isize) -> Answer {
        match usize::try_from(n) {
            Ok(n) => Answer::Some(n),
            Err(_) if matches!(errno(), EAGAIN | EINTR) => Answer::Later,
            Err(_) => Answer::Bad,
        }
    }
    pub fn now() -> i64 {
        let mut t = Time::default();
        // SAFETY: t is ours, and has the shape that the system writes
        unsafe { clock_gettime(1, &mut t) };
        t.s.wrapping_mul(1000).wrapping_add(t.ns >> 20) // close to milliseconds, and always forward
    }
    /// false when nothing happened
    pub fn poll(p: &mut [PollFd], ms: i64) -> bool {
        // SAFETY: the system writes `got` of each one, and there are as many as it is told
        unsafe { poll_(p.as_mut_ptr(), p.len() as c_ulong, c_int::try_from(ms).unwrap_or(c_int::MAX)) > 0 }
    }
    pub fn recv(fd: Fd, b: &mut [u8]) -> Answer {
        // SAFETY: the system writes at most the length of b; without an address nothing else
        answer(unsafe { recvfrom(fd, b.as_mut_ptr().cast(), b.len(), 0, core::ptr::null_mut(), core::ptr::null_mut()) })
    }
    pub fn recv_from(fd: Fd, b: &mut [u8]) -> Option<(usize, u32, u16)> {
        let (mut a, mut an) = (Addr::default(), ADDR);
        // SAFETY: as in recv, and at most an bytes of a, which has as many
        let n = unsafe { recvfrom(fd, b.as_mut_ptr().cast(), b.len(), 0, &mut a, &mut an) };
        Some((usize::try_from(n).ok()?, u32::from_be(a.ip), u16::from_be(a.port)))
    }
    pub fn send(fd: Fd, b: &[u8]) -> Answer {
        // SAFETY: the system reads the length of b, and there is no address
        answer(unsafe { sendto(fd, b.as_ptr().cast(), b.len(), NOSIGNAL, core::ptr::null(), 0) })
    }
    fn addr(ip: u32, port: u16) -> Addr {
        Addr { family: INET as u16, port: port.to_be(), ip: ip.to_be(), rest: [0; 8] }
    }
    pub fn send_to(fd: Fd, b: &[u8], ip: u32, port: u16) {
        let a = addr(ip, port);
        // SAFETY: the system reads the length of b, and a, which is as long as it is told
        unsafe { sendto(fd, b.as_ptr().cast(), b.len(), NOSIGNAL, &a, ADDR) };
    }
    fn option(fd: Fd, level: c_int, name: c_int, v: c_int) {
        // SAFETY: the system reads one int, and v is one
        unsafe { setsockopt(fd, level, name, core::ptr::addr_of!(v).cast(), 4) };
    }
    /// a game does not wait for more bytes, and who vanished without a word is noticed in two minutes
    fn lively(fd: Fd) {
        for (level, name, v) in [(6, 1, 1), (1, 9, 1), (6, 4, 60), (6, 5, 15), (6, 6, 4)] {
            option(fd, level, name, v);
        }
    }
    pub fn accept(fd: Fd) -> Option<(Fd, u32, u16)> {
        let (mut a, mut an) = (Addr::default(), ADDR);
        // SAFETY: the system writes at most an bytes of a, which has as many
        let c = unsafe { accept4(fd, &mut a, &mut an, QUIET) };
        if c < 0 {
            return None;
        }
        lively(c);
        Some((c, u32::from_be(a.ip), u16::from_be(a.port)))
    }
    /// The way to the other PC. Of TCP it is only asked for: see connected().
    pub fn connect(ip: u32, port: u16, udp: bool) -> Option<Fd> {
        // SAFETY: only numbers
        let fd = unsafe { socket(INET, QUIET | if udp { DGRAM } else { STREAM }, 0) };
        if fd < 0 {
            return None;
        }
        if !udp {
            lively(fd);
        }
        let a = addr(ip, port);
        // SAFETY: the system reads a, which is as long as it is told
        if unsafe { connect_(fd, &a, ADDR) } < 0 && errno() != EINPROGRESS {
            close(fd);
            return None;
        }
        Some(fd)
    }
    pub fn connected(fd: Fd) -> bool {
        let (mut e, mut n): (c_int, u32) = (0, 4);
        // SAFETY: the system writes one int, and e is one
        unsafe { getsockopt(fd, 1, 4, core::ptr::addr_of_mut!(e).cast(), &mut n) == 0 && e == 0 }
    }
    pub fn no_more(fd: Fd) {
        // SAFETY: only numbers
        unsafe { shutdown(fd, 1) };
    }
    pub fn close(fd: Fd) {
        // SAFETY: only a number, and forward.rs forgets it here
        unsafe { close_(fd) };
    }
}
