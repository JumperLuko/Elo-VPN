// SPDX-License-Identifier: GPL-3.0-or-later
//! What comes over Tor, before anybody looks inside: see src/onion.h. A stream
//! is a row of frames, and an invitation has the place where to ask in it.

/// The longest frame, without the two bytes of its length: what fits in a
/// datagram too.
pub const FRAME: usize = 1400;
/// An invitation: its kind, how, where to ask (32), and then what every
/// invitation has: the network (32), a secret (16), a name and a card.
const KIND: u8 = 13;
/// The same, between two that are in the mode Ultra: see src/ultra.h.
const ULTRA: u8 = 14;
const INNER: usize = 34;
const LEAST: usize = INNER + 32 + 16 + 1;

/// What a stream begins with. `Some(0)`: it is not whole yet. `Some(n)`: the
/// frame is in the first `n` bytes, after the two of its length. `None`: nothing
/// that an Enlace says.
pub fn frame(b: &[u8]) -> Option<usize> {
    let [hi, lo, rest @ ..] = b else { return Some(0) };
    let n = usize::from(*hi) << 8 | usize::from(*lo);
    if !(12..=FRAME).contains(&n) {
        return None;
    }
    // four bytes that all of them have, and then what it is
    if rest.get(4).is_some_and(|k| !(3..=6).contains(k)) {
        return None;
    }
    if rest.len() < n { Some(0) } else { n.checked_add(2) }
}

/// How to use an invitation that goes over Tor: 1 with a PIN, 2 of a network
/// that belongs to nobody, 4 of the mode Ultra. `None`: it is not one.
pub fn text(b: &[u8]) -> Option<u8> {
    let how = *b.get(1)?;
    let ultra = match *b.first()? {
        KIND => 0,
        ULTRA => 4,
        _ => return None,
    };
    (how & 0x3f == 0 && b.len() > LEAST).then_some((how >> 7) | (how >> 5 & 2) | ultra)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn frames() {
        let mut b = vec![0, 12, 1, 2, 3, 4, 3, 0, 0, 0, 0, 0, 0, 0, 9];
        assert_eq!(frame(&b), Some(14));
        for n in 0..14 {
            assert_eq!(frame(&b[..n]), Some(0));
        }
        for kind in 0..=255 {
            b[6] = kind;
            assert_eq!(frame(&b).is_some(), (3..=6).contains(&kind));
        }
        for n in 0..=u16::MAX {
            let [hi, lo] = n.to_be_bytes();
            assert_eq!(frame(&[hi, lo]), (12..=1400).contains(&n).then_some(0));
        }
    }

    #[test]
    fn invitations() {
        let mut b = vec![0; LEAST + 1];
        b[0] = KIND;
        for how in 0..=255u8 {
            b[1] = how;
            let want = [(0, 0), (0x40, 2), (0x80, 1), (0xc0, 3)].iter().find(|x| x.0 == how).map(|x| x.1);
            b[0] = ULTRA;
            assert_eq!(text(&b), want.map(|x| x | 4));
            b[0] = KIND;
            assert_eq!(text(&b), want);
        }
        b[1] = 0;
        assert_eq!(text(&b[..LEAST]), None);
        assert_eq!(text(&[]), None);
        b[0] = 1;
        assert_eq!(text(&b), None);
    }
}
