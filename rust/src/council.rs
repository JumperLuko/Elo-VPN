// SPDX-License-Identifier: GPL-3.0-or-later
//! The decisions of the administrators of a network, as one signed piece that
//! any member can carry. See src/council.h.
//!
//! 'B', key of the network 32, version of the list of members 4, invitations 4,
//! number of the name 2, length of the name 1, name, the book, signature 64.
//! The numbers are in big endian. A list of members begins with 1, so nobody
//! can take the signature of one for the other.
use crate::book::{Book, MAX};

const NAME: usize = 44;
const NAME_MOST: usize = 32;
const SIGNATURE: usize = 64;
/// the longest one
pub const MOST: usize = NAME + NAME_MOST + MAX + SIGNATURE;

/// Where the book begins, when all of it is as it should be. It goes on until
/// the signature, which C checks: this only says that it can be read.
pub fn book_at(b: &[u8]) -> Option<usize> {
    if b.first() != Some(&b'B') || b.len() > MOST {
        return None;
    }
    let name = usize::from(*b.get(NAME.checked_sub(1)?)?);
    let at = NAME.checked_add(name).filter(|_| (1..=NAME_MOST).contains(&name))?;
    let text = b.get(NAME..at)?;
    if text.iter().any(|c| *c < b' ') || core::str::from_utf8(text).is_err() {
        return None;
    }
    let book = b.get(at..b.len().checked_sub(SIGNATURE)?)?;
    Book::read(book).map(|_| at)
}
