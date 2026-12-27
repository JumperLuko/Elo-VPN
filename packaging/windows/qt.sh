#!/bin/sh
# Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# qt.sh: what the Windows version needs from others, in /opt/elo. Runs once,
# while the image is made.
#
#   x86_64, i686    Qt (Core, Gui and Widgets) to go inside elo-window.exe
#   wintun          the network card, signed by its authors: never changed
#   licenses        the terms of all of it
set -eu
qt=6.12.1 qt_sum=cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53
wintun=0.14.1 wintun_sum=07c256185d6ee3652e09fa55c0b673e2624b565e02c4b9091c79ca7d2f24ef51
get() { curl -fsSL --retry 3 -o "$2" "$1"; echo "$3  $2" | sha256sum -c --quiet; }

mkdir -p /opt/elo/licenses /opt/elo/wintun; work=$(mktemp -d); cd "$work"
get "https://download.qt.io/official_releases/qt/${qt%.*}/$qt/submodules/qtbase-everywhere-src-$qt.tar.xz" qt.tar.xz $qt_sum
get "https://www.wintun.net/builds/wintun-$wintun.zip" wintun.zip $wintun_sum
unzip -q wintun.zip; tar -xf qt.tar.xz; src=$work/qtbase-everywhere-src-$qt
cp wintun/bin/amd64/wintun.dll /opt/elo/wintun/x86_64.dll
cp wintun/bin/x86/wintun.dll /opt/elo/wintun/i686.dll

# Everything Elo does not use stays out. -O2 and not -Os: Defender takes the
# QtCore for 32 bits that this compiler makes with -Os for a "Tedy" trojan.
off=''; for f in sql network testlib xml dbus printsupport concurrent opengl opengles2 opengl_dynamic vulkan openssl icu glib \
  system_zlib system_png system_pcre2 system_freetype system_harfbuzz jpeg fontconfig zstd; do off="$off -DQT_FEATURE_$f=OFF"; done
for a in x86_64 i686; do
  case $a in x86_64) cpu=AMD64 ;; *) cpu=x86 ;; esac
  cat > /opt/elo/$a.cmake <<T
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR $cpu)
set(CMAKE_C_COMPILER $a-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER $a-w64-mingw32-g++)
set(CMAKE_RC_COMPILER $a-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH /usr/$a-w64-mingw32/sys-root/mingw)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
T
  cmake -S "$src" -B $a -G Ninja -DCMAKE_TOOLCHAIN_FILE=/opt/elo/$a.cmake -DQT_HOST_PATH=/usr -DQT_QMAKE_TARGET_MKSPEC=win32-g++ \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX=/opt/elo/$a -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF \
    -DQT_GENERATE_SBOM=OFF -DINPUT_opengl=no -DBUILD_WITH_PCH=OFF \
    -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections" -DCMAKE_CXX_FLAGS="-ffunction-sections -fdata-sections" $off > $a.log 2>&1 || { tail -50 $a.log; exit 1; }
  nice -n 19 cmake --build $a --parallel "${JOBS:-8}" > $a.log 2>&1 || { tail -50 $a.log; exit 1; }
  cmake --install $a --strip > /dev/null
  rm -r $a
done

# what goes in licenses.txt of the installation
cd /opt/elo/licenses
cp "$work/wintun/LICENSE.txt" wintun
cp "$src/LICENSES/LGPL-3.0-only.txt" "$src/LICENSES/GPL-3.0-only.txt" .
{ echo "Qt $qt, https://www.qt.io, Copyright (C) The Qt Company Ltd. and other contributors."
  echo "Elo uses it, unchanged, under the GNU Lesser General Public License version 3."
  echo "Its source: https://download.qt.io/official_releases/qt/${qt%.*}/$qt/submodules/qtbase-everywhere-src-$qt.tar.xz"
  echo "packaging/windows in the source of Elo builds elo-window.exe again, with this Qt or with another one."; } > qt
(cd "$src/src/3rdparty" && for d in double-conversion freetype harfbuzz-ng libpng pcre2 zlib md4c easing tinycbor; do [ -d $d ] || continue
  find $d -maxdepth 2 -type f \( -iname 'LICEN[CS]E*' -o -iname 'COPYING*' -o -name 'FTL.TXT' -o -name '*_LICENSE.txt' \) | sort | while read -r f; do printf '\n---- %s, inside Qt\n\n' "$f"; cat "$f"; done; done) > qt-parts
rm -rf "$work"
