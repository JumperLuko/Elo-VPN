// SPDX-License-Identifier: GPL-3.0-or-later
//! Who is in a network that belongs to nobody: see src/organic.h.
//!
//! One line for each person who ever was in it. In order:
//!   the key of the person 32
//!   a number that grows 2: even is in, odd is out. It begins with 2
//!   how far from who began the network 1, letters of the name 1,
//!   who let this person in 32, signature of that one 64, the name
//!   from 3 on: the signature of the person, who left 64
//!   when it came back, 4, 6...: who let it in again 32, signature 64
//! Who began the network is at distance 0, and was let in by nobody.
//!
//! Two lines of a person join in any order, and so do two trees. The first
//! part never points further away than it did, so nobody stands on somebody
//! who stands on them. C looks at the signatures.

const KEY: usize = 32;
const NUMBER: usize = KEY;
const DEPTH: usize = KEY + 2;
const LETTERS: usize = DEPTH + 1;
const BY: usize = LETTERS + 1;
const SIGN: usize = BY + KEY;
const NAME: usize = SIGN + 64;
const NAME_MAX: usize = 32;
const LEFT: usize = 64;
const BACK: usize = KEY + 64;
pub const LINE_MAX: usize = NAME + NAME_MAX + LEFT + BACK;

struct Line<'a> {
    number: u16,
    /// from the distance to the name: how the person came the first time
    first: &'a [u8],
    /// and how it is now, when that is not the same
    rest: &'a [u8],
    len: usize,
}

/// The line that `b` begins with, when it is as it should be.
fn line(b: &[u8]) -> Option<Line<'_>> {
    let person = b.get(..KEY)?;
    let number = u16::from_be_bytes(b.get(NUMBER..DEPTH)?.try_into().ok()?);
    let letters = usize::from(*b.get(LETTERS)?);
    let by = b.get(BY..SIGN)?;
    let began = *b.get(DEPTH)? == 0;
    if number < 2 || letters > NAME_MAX || began != (by == person) {
        return None;
    }
    // nobody let this one in: nothing else is said there
    if began && (letters != 0 || b.get(SIGN..NAME)?.iter().any(|x| *x != 0)) {
        return None;
    }
    let mid = NAME.checked_add(letters)?;
    let back = number > 3 && number % 2 == 0;
    let len = mid.checked_add(if number > 2 { LEFT } else { 0 })?.checked_add(if back { BACK } else { 0 })?;
    let rest = b.get(mid..len)?;
    if back && rest.get(LEFT..LEFT + KEY)? == person {
        return None;
    }
    Some(Line { number, first: b.get(DEPTH..mid)?, rest, len })
}

/// How long the line is that `b` begins with.
pub fn length(b: &[u8]) -> Option<usize> {
    line(b).map(|l| l.len)
}

/// Two lines of the same person as one: the nearer first part, and the higher
/// number. Of two that say the same in another way, the smaller one.
pub fn join(a: &[u8], b: &[u8], out: &mut [u8]) -> Option<usize> {
    let (x, y) = (line(a)?, line(b)?);
    let person = a.get(..KEY)?;
    if person != b.get(..KEY)? {
        return None;
    }
    let first = if x.first <= y.first { x.first } else { y.first };
    let now = if x.number.cmp(&y.number).then_with(|| y.rest.cmp(x.rest)).is_ge() { &x } else { &y };
    let mut n = 0usize;
    let mut room = out.iter_mut();
    for from in person.iter().chain(&now.number.to_be_bytes()).chain(first).chain(now.rest) {
        *room.next()? = *from;
        n = n.checked_add(1)?;
    }
    Some(n)
}
