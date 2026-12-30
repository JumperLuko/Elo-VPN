// SPDX-License-Identifier: GPL-3.0-or-later
//! Who is in a network, when more than one person decides it.
//!
//! A book has one line for each person of whom something was decided: the key,
//! and a number that grows. Even = in, odd = out, and each new decision takes
//! the next number of its kind. Two books become one by keeping the higher
//! number of each person. So it does not matter in which order the books
//! arrive, or how many times, and of two decisions made at the same moment the
//! one that takes somebody out is the one that stays.
//!
//! On the wire: lines of 36 bytes, the key and the number in big endian, with
//! the keys in order and none twice.
use core::cmp::Ordering;

const KEY: usize = 32;
const LINE: usize = KEY + 4;
/// 255 members, and as many that left and one more
pub const MAX: usize = 511 * LINE;

/// A book that was checked. It only borrows the bytes.
#[derive(Clone, Copy)]
pub struct Book<'a>(&'a [u8]);

fn split(line: &[u8]) -> Option<(&[u8], u32)> {
    let number = line.get(KEY..LINE)?.try_into().ok()?;
    Some((line.get(..KEY)?, u32::from_be_bytes(number)))
}

impl<'a> Book<'a> {
    /// None when it is not a book: too long, cut, out of order or with somebody twice.
    pub fn read(b: &'a [u8]) -> Option<Self> {
        if b.len() > MAX || !b.chunks_exact(LINE).remainder().is_empty() {
            return None;
        }
        let mut last: Option<&[u8]> = None;
        for line in b.chunks_exact(LINE) {
            let (key, _) = split(line)?;
            if last.is_some_and(|l| l >= key) {
                return None;
            }
            last = Some(key);
        }
        Some(Book(b))
    }

    /// Writes both as one in `out` and says how long it is. None when it does not fit.
    pub fn join(self, other: Book, out: &mut [u8]) -> Option<usize> {
        let mut a = self.0.chunks_exact(LINE).peekable();
        let mut b = other.0.chunks_exact(LINE).peekable();
        let mut room = out.chunks_exact_mut(LINE);
        let mut n = 0usize;
        loop {
            let line = match (a.peek().copied(), b.peek().copied()) {
                (None, None) => return Some(n),
                (Some(_), None) => a.next()?,
                (None, Some(_)) => b.next()?,
                (Some(x), Some(y)) => {
                    let ((kx, nx), (ky, ny)) = (split(x)?, split(y)?);
                    match kx.cmp(ky) {
                        Ordering::Less => a.next()?,
                        Ordering::Greater => b.next()?,
                        Ordering::Equal => {
                            a.next();
                            b.next();
                            if nx >= ny { x } else { y }
                        }
                    }
                }
            };
            for (to, from) in room.next()?.iter_mut().zip(line) {
                *to = *from;
            }
            n = n.checked_add(LINE).filter(|n| *n <= MAX)?;
        }
    }
}
