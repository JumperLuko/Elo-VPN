# Changelog

## 0.5.0

- Ping a friend from the window: right click, Ping. It shows the delay each second, with the lowest, the average, the highest and the lost ones.
- Properties of a friend: addresses, kind of connection, speed, traffic, version of Elo, keys and more.
- IPv6 inside the network: every PC also has a fixed address that starts with fd66:e10, even when the provider has no IPv6. Both friends need this version.
- The protection covers IPv6 too, and a friend's PC cannot pose as your router.
- In the terminal: elod ping NAME.

## 0.4.0

- First public version.
- Networks between friends with one invitation code, up to 32 members each.
- Direct paths over IPv6, IPv4 and TCP, encrypted by WireGuard in the kernel. No accounts and no relay.
- Protection on by default: friends reach only the ports you allow, TCP and UDP together or apart.
- Updates inside the app, from GitHub or GitLab, installed only when signed by the project.
