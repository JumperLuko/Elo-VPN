// SPDX-License-Identifier: GPL-3.0-or-later
//! Who the managers of a network are, and what they decided while no
//! administrator was there to write it in the list. See src/manager.h.
//!
//! On the wire: length of the first part 2, then
//!   'M', key of the network 32, the posts, signature 64
//!   and the slips, each one with a signature of its own.
//! A post is a line of 67 bytes: the key of the person, a number that grows 2,
//! what this person may do 1 (0 = nothing any more), and the key that the PC of
//! this person signs with 32. A slip is 130 bytes: the key of the person that
//! it is about, the number that this person gets in the book 2, the key of the
//! manager 32, signature 64. Both are in order, and none is there twice. The
//! numbers are in big endian, so the bytes compare as the numbers do.
use core::cmp::Ordering;

const KEY: usize = 32;
const POST: usize = KEY + 2 + 1 + KEY;
const SLIP: usize = KEY + 2 + KEY + 64;
const SLIP_ID: usize = KEY + 2 + KEY;
const HEAD: usize = 1 + KEY;
const SIGNATURE: usize = 64;
/// people that were a manager at some time, and slips
pub const POSTS_MAX: usize = 64 * POST;
const SLIPS_MAX: usize = 64 * SLIP;
pub const MOST: usize = 2 + HEAD + POSTS_MAX + SIGNATURE + SLIPS_MAX;

/// Whole lines, no more than there may be, in order and none twice.
fn lines(b: &[u8], line: usize, id: usize, most: usize) -> Option<usize> {
    if b.len() > most || !b.chunks_exact(line).remainder().is_empty() {
        return None;
    }
    let mut last: Option<&[u8]> = None;
    let mut n = 0usize;
    for l in b.chunks_exact(line) {
        let key = l.get(..id)?;
        if last.is_some_and(|l| l >= key) {
            return None;
        }
        last = Some(key);
        n = n.checked_add(1)?;
    }
    Some(n)
}

/// How many slips it has, when all of it is as it should be. C looks at the signatures.
pub fn read(b: &[u8]) -> Option<usize> {
    let size: [u8; 2] = b.get(..2)?.try_into().ok()?;
    let end = usize::from(u16::from_be_bytes(size)).checked_add(2)?;
    let first = b.get(2..end)?;
    if first.first() != Some(&b'M') {
        return None;
    }
    let posts = first.get(HEAD..first.len().checked_sub(SIGNATURE)?)?;
    lines(posts, POST, KEY, POSTS_MAX)?;
    lines(b.get(end..)?, SLIP, SLIP_ID, SLIPS_MAX)
}

/// Two lists of posts as one: of each person the higher number, and of two
/// decisions with the same number the one that allows less.
pub fn join(a: &[u8], b: &[u8], out: &mut [u8]) -> Option<usize> {
    lines(a, POST, KEY, POSTS_MAX)?;
    lines(b, POST, KEY, POSTS_MAX)?;
    let mut a = a.chunks_exact(POST).peekable();
    let mut b = b.chunks_exact(POST).peekable();
    let mut room = out.chunks_exact_mut(POST);
    let mut n = 0usize;
    loop {
        let line = match (a.peek().copied(), b.peek().copied()) {
            (None, None) => return Some(n),
            (Some(_), None) => a.next()?,
            (None, Some(_)) => b.next()?,
            (Some(x), Some(y)) => match x.get(..KEY)?.cmp(y.get(..KEY)?) {
                Ordering::Less => a.next()?,
                Ordering::Greater => b.next()?,
                Ordering::Equal => {
                    a.next();
                    b.next();
                    let (nx, ny) = (x.get(KEY..KEY + 2)?, y.get(KEY..KEY + 2)?);
                    let (rest_x, rest_y) = (x.get(KEY + 2..)?, y.get(KEY + 2..)?);
                    if nx.cmp(ny).then(rest_y.cmp(rest_x)).is_ge() { x } else { y }
                }
            },
        };
        for (to, from) in room.next()?.iter_mut().zip(line) {
            *to = *from;
        }
        n = n.checked_add(POST).filter(|n| *n <= POSTS_MAX)?;
    }
}
