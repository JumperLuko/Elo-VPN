// SPDX-License-Identifier: GPL-3.0-or-later
//! A name of the Internet that a friend told: see src/domain.h. It goes to the
//! resolver of the system, to the state file and to the window, so only what a
//! name can have gets in.

pub const MOST: usize = 253;

/// Whether these bytes are a whole name, such as `ana.duckdns.org`: small
/// letters, digits, `-` and `_`, with a dot somewhere, and no part of it empty,
/// longer than 63 or with a `-` at an end.
pub fn good(name: &[u8]) -> bool {
    let part = |p: &[u8]| {
        !p.is_empty()
            && p.len() <= 63
            && p.first() != Some(&b'-')
            && p.last() != Some(&b'-')
            && p.iter().all(|c| matches!(c, b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_'))
    };
    name.len() <= MOST && name.contains(&b'.') && name.split(|c| *c == b'.').all(part)
}
