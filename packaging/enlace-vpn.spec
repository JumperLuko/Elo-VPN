# Used by packaging/build.sh, which hands over the installed files in %%{stage}.
# No %%{?dist} in the release: one package for Fedora, openSUSE and the others.
%global debug_package %{nil}
%global _build_id_links none
# elo-card uses the libva and the libdrm of the system; without them, the processor does its work
%global __requires_exclude ^lib(va|va-drm|drm)\\.so
Name:           enlace-vpn
Version:        %{elo_version}
Release:        1
Summary:        Direct virtual network between friends, with no servers in the middle
License:        GPL-3.0-or-later AND (BSD-2-Clause OR CC0-1.0) AND BSD-3-Clause AND CC0-1.0 AND BSD-2-Clause AND LGPL-2.1-or-later AND (MIT OR Apache-2.0)
URL:            https://github.com/JumperLuko/Enlace
ExclusiveArch:  x86_64
# the same files and the same service: one or the other
Conflicts:      elo-vpn
Conflicts:      enlace-server
Requires:       systemd
Requires:       libpulse.so.0()(64bit)
Requires:       nftables
Requires:       (iproute or iproute2)
Requires:       curl
Requires:       /usr/bin/pkexec
Recommends:     (qt6-qtsvg or libQt6Svg6)
Recommends:     (qt6-qtwayland or qt6-wayland)
Recommends:     jq
Recommends:     libva
Suggests:       xdg-desktop-portal
Suggests:       (google-noto-color-emoji-fonts or google-noto-coloremoji-fonts)

%description
Enlace joins the computers of friends in a private network over the Internet, as
if they were in the same room. The connection is direct and encrypted from end
to end by WireGuard in the kernel. There is no account, no central service and
no relay. A small service finds the path, a tray icon and a Qt window control it.
It is a fork of Elo, by Kxinha, and connects with friends who have it.

%install
cp -a %{stage}/. %{buildroot}/
mv %{buildroot}/usr/share/licenses/elo %{buildroot}/usr/share/licenses/enlace-vpn

%post
@FUNCTIONS@
if [ "$1" -gt 1 ]; then elo_renew; else elo_start; fi

%preun
@FUNCTIONS@
if [ "$1" -eq 0 ]; then elo_stop; fi

%postun
@FUNCTIONS@
if [ "$1" -eq 0 ]; then elo_gone; fi

%files
%license /usr/share/licenses/enlace-vpn
/usr/bin/elo
/usr/bin/elod
/usr/bin/enlace-cli
/usr/lib/elo
/usr/lib/systemd/system/elo.service
/usr/lib/systemd/system/elo.socket
/usr/lib/NetworkManager/conf.d/elo.conf
/usr/share/applications/elo.desktop
/usr/share/polkit-1/actions/com.kxinha.elo.policy
/usr/share/icons/hicolor/scalable/apps/elo-vpn*.svg
/usr/share/icons/hicolor/scalable/apps/enlace-vpn.svg
