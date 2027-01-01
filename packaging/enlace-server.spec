# Used by packaging/build.sh, as enlace-vpn.spec: the same service, without the
# window, the tray icon and what they need.
%global debug_package %{nil}
%global _build_id_links none
Name:           enlace-server
Version:        %{elo_version}
Release:        1
Summary:        Enlace for a server: the service and its menus in the terminal, without a window
License:        GPL-3.0-or-later AND (BSD-2-Clause OR CC0-1.0) AND (MIT OR Apache-2.0)
URL:            https://github.com/JumperLuko/Enlace
ExclusiveArch:  x86_64
Conflicts:      enlace-vpn
Requires:       systemd
Requires:       nftables
Requires:       (iproute or iproute2)
Requires:       curl
Requires:       jq
Suggests:       tor

%description
The same private network between friends as enlace-vpn, for a PC without a
desktop. It starts with the PC and stays on. Run enlace-cli for the menus.

%install
cp -a %{stage}/. %{buildroot}/
mv %{buildroot}/usr/share/licenses/enlace %{buildroot}/usr/share/licenses/enlace-server

%pre
@FUNCTIONS@
if [ "$1" -gt 1 ]; then enlace_1x; fi

%post
@FUNCTIONS@
if [ "$1" -gt 1 ]; then elo_renew; else elo_start; elo_serve; fi

%preun
@FUNCTIONS@
if [ "$1" -eq 0 ]; then elo_stop; fi

%postun
@FUNCTIONS@
if [ "$1" -eq 0 ]; then elo_gone; fi

%files
%license /usr/share/licenses/enlace-server
/usr/bin/enlaced
/usr/bin/enlace-cli
/usr/lib/enlace
/usr/lib/systemd/system/enlace.service
/usr/lib/systemd/system/enlace.socket
/usr/lib/NetworkManager/conf.d/enlace.conf
