# Used by packaging/build.sh, which hands over the installed files in %%{stage}.
# No %%{?dist} in the release: one package for Fedora, openSUSE and the others.
%global debug_package %{nil}
%global _build_id_links none
# enlace-card uses the libva of the system; without it, the processor does its work
%global __requires_exclude ^libva(-drm)?\\.so
Name:           enlace-vpn
Version:        %{elo_version}
Release:        1
Summary:        Direct virtual network between friends, with no servers in the middle
License:        GPL-3.0-or-later AND (BSD-2-Clause OR CC0-1.0) AND BSD-3-Clause AND CC0-1.0 AND BSD-2-Clause AND LGPL-2.1-or-later AND (MIT OR Apache-2.0)
URL:            https://github.com/JumperLuko/Enlace
ExclusiveArch:  x86_64
# the same files and the same service: one or the other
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
Suggests:       tor
Suggests:       (google-noto-color-emoji-fonts or google-noto-coloremoji-fonts)

%description
Enlace joins the computers of friends in a private network over the Internet, as
if they were in the same room. The connection is direct and encrypted from end
to end by WireGuard in the kernel. There is no account, no central service and
no relay. A small service finds the path, a tray icon and a Qt window control it.

%install
cp -a %{stage}/. %{buildroot}/
mv %{buildroot}/usr/share/licenses/enlace %{buildroot}/usr/share/licenses/enlace-vpn

%pre
@FUNCTIONS@
if [ "$1" -gt 1 ]; then enlace_1x; fi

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
/usr/bin/enlace
/usr/bin/enlaced
/usr/bin/enlace-cli
/usr/lib/enlace
/usr/lib/systemd/system/enlace.service
/usr/lib/systemd/system/enlace.socket
/usr/lib/NetworkManager/conf.d/enlace.conf
/usr/share/applications/enlace.desktop
/usr/share/polkit-1/actions/io.github.jumperluko.enlace.policy
/usr/share/icons/hicolor/scalable/apps/enlace-vpn*.svg
/usr/share/icons/hicolor/scalable/apps/enlace-vpn.svg
