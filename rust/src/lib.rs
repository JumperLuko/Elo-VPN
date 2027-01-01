// SPDX-License-Identifier: GPL-3.0-or-later
//! What is written in Rust in the service of Enlace. The rest is the C of Elo.
//!
//! Only `core`: no operating system, no memory of its own, no threads. C lends
//! the bytes and gets bytes back, so this costs nothing while nobody calls it.
#![cfg_attr(not(test), no_std)]

mod book;
mod border;
mod council;
mod desk;
mod forward;
mod names;
mod onion;
mod tree;
