// SPDX-License-Identifier: GPL-3.0-or-later
//! Who is in a network, when more than one person decides it.
//!
//! A book has one line for each person of whom something was decided: the key,
//! and two numbers that grow. The first says who is in: even = in, odd = out.
//! The second says who is an administrator: odd = yes, even = no. Each new
//! decision takes the next number of its kind. Two books become one by keeping
//! the higher of each number of each person. So it does not matter in which
//! order the books arrive, or how many times, and of two decisions made at the
//! same moment the one that takes somebody out is the one that stays.
//!
//! On the wire: lines of 36 bytes, the key and the two numbers in big endian,
//! with the keys in order and none twice.
use core::cmp::Ordering;

const KEY: usize = 32;
const LINE: usize = KEY + 4;
/// 255 members, and as many that left and one more
pub const MAX: usize = 511 * LINE;

/// A book that was checked. It only borrows the bytes.
#[derive(Clone, Copy)]
pub struct Book<'a>(&'a [u8]);

type Half = [u8; 2]; // big endian: the bytes compare as the number does

fn split(line: &[u8]) -> Option<(&[u8], Half, Half)> {
    let (key, numbers) = (line.get(..KEY)?, line.get(KEY..LINE)?);
    Some((key, numbers.get(..2)?.try_into().ok()?, numbers.get(2..)?.try_into().ok()?))
}

impl<'a> Book<'a> {
    /// None when it is not a book: too long, cut, out of order or with somebody twice.
    pub fn read(b: &'a [u8]) -> Option<Self> {
        if b.len() > MAX || !b.chunks_exact(LINE).remainder().is_empty() {
            return None;
        }
        let mut last: Option<&[u8]> = None;
        for line in b.chunks_exact(LINE) {
            let (key, ..) = split(line)?;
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
            let (key, is_in, runs) = match (a.peek().copied(), b.peek().copied()) {
                (None, None) => return Some(n),
                (Some(_), None) => split(a.next()?)?,
                (None, Some(_)) => split(b.next()?)?,
                (Some(x), Some(y)) => {
                    let (x, y) = (split(x)?, split(y)?);
                    match x.0.cmp(y.0) {
                        Ordering::Less => split(a.next()?)?,
                        Ordering::Greater => split(b.next()?)?,
                        Ordering::Equal => {
                            a.next();
                            b.next();
                            (x.0, x.1.max(y.1), x.2.max(y.2))
                        }
                    }
                }
            };
            for (to, from) in room.next()?.iter_mut().zip(key.iter().chain(&is_in).chain(&runs)) {
                *to = *from;
            }
            n = n.checked_add(LINE).filter(|n| *n <= MAX)?;
        }
    }
}
