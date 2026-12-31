// SPDX-License-Identifier: GPL-3.0-or-later
//! Where C and Rust meet, and the only file with `unsafe`. The other side is
//! src/rust.h. The memory is always of C: it lends it for the time of a call,
//! nothing here keeps a pointer, and there is nothing for C to free.
#![allow(unsafe_code)]
use crate::{
    book::{Book, MAX},
    council, desk, names, onion, tree,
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
