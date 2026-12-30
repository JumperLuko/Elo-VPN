# Elo build.
#   make            service, tray and window
#   make LIBC=1     tray linked to the system C library (any architecture)
#   make check      the network lab (needs no root)
#   make install DESTDIR=... PREFIX=/usr
PREFIX ?= /usr
CC ?= cc
CARGO ?= cargo
WARN = -Wall -Wextra -Wshadow -Wformat=2
SVC_CFLAGS = -D_GNU_SOURCE -Os -std=gnu11 $(WARN) -fstack-protector-strong -fPIE -ffunction-sections -fdata-sections
ifeq ($(findstring FORTIFY,$(CPPFLAGS) $(CFLAGS)),)
SVC_CFLAGS += -D_FORTIFY_SOURCE=2
endif
SVC = src/elod.c src/chat.c src/nl.c src/code.c src/helper.c vendor/monocypher.c vendor/monocypher-ed25519.c
SVC += build/librust.a

TRAY_BASE = -Os -std=gnu11 $(WARN) -Wno-unused-function -fno-asynchronous-unwind-tables -fno-unwind-tables \
            -fno-ident -ffunction-sections -fdata-sections
ifeq ($(LIBC),1)
TRAY_CFLAGS = $(TRAY_BASE) -DELO_LIBC -D_FORTIFY_SOURCE=2 -fstack-protector-strong
TRAY_LDFLAGS = -Wl,--gc-sections -Wl,-z,relro,-z,now -s
else
TRAY_CFLAGS = $(TRAY_BASE) -ffreestanding -fno-builtin -fno-stack-protector -fno-pie \
              -fno-tree-loop-distribute-patterns -fcf-protection=none
TRAY_LDFLAGS = -nostdlib -static -no-pie -Wl,--gc-sections -Wl,--build-id=none \
               -Wl,-z,noexecstack -Wl,-z,norelro -s
endif

# The window needs Qt 6 Widgets; without it the rest is still built.
QT_CFLAGS := $(shell pkg-config --cflags Qt6Widgets Qt6DBus 2>/dev/null)
QT_LIBS := $(shell pkg-config --libs Qt6Widgets Qt6DBus 2>/dev/null)
PW_CFLAGS := $(shell pkg-config --cflags libpipewire-0.3 2>/dev/null)
PW_LIBS := $(shell pkg-config --libs libpipewire-0.3 2>/dev/null)
MOC := $(firstword $(wildcard $(shell pkg-config --variable=libexecdir Qt6Core 2>/dev/null)/moc /usr/lib/qt6/moc /usr/lib/qt6/libexec/moc /usr/lib64/qt6/libexec/moc))

# The sound, and the screen: the parts of the window that are compiled apart.
AUDIO = build/audio.o build/video.o build/capture.o build/video/libelovideo.a build/rnnoise/rnnoise.a
SOUND_LIBS = -lopus $(PW_LIBS) -ldl -pthread -Wl,--gc-sections
UI = src/window.cpp src/voice_ui.h src/front.h src/signs.h src/audio.h src/capture.h src/video.h src/chat_ui.h src/spoken_ui.h src/screen_ui.h src/room_ui.h src/group_ui.h src/media_ui.h src/media.h src/photo_ui.h src/plugins_ui.h src/access_ui.h src/plugin_box.h src/plugin_link.h src/elo.h build/window.moc src/enlace.h
PART = $(CXX) $(CPPFLAGS) -O2 $(CXXFLAGS) -std=c++17 -fPIC -ffunction-sections -fdata-sections -Ibuild -Ibuild/video/include
build/video/libelovideo.a: packaging/video.sh
	packaging/video.sh
	@touch $@
build/video.o: src/video.cpp src/video.h src/capture.h build/video/libelovideo.a
	$(PART) $(WARN) $(QT_CFLAGS) -c $< -o $@
build/capture_linux.moc: src/capture_linux.cpp
	@mkdir -p build
	$(MOC) $< -o $@
build/capture.o: src/capture_linux.cpp src/talk_apps.h src/capture.h src/audio.h src/video.h build/capture_linux.moc
	$(PART) $(WARN) $(QT_CFLAGS) $(PW_CFLAGS) -c $< -o $@
build/miniaudio.h build/rnnoise.tar.gz: packaging/audio.sh
	packaging/audio.sh
	@touch $@
build/rnnoise/rnnoise.a: build/rnnoise.tar.gz
	rm -rf build/rnnoise && mkdir build/rnnoise && tar -xzf $< -C build/rnnoise --strip-components=1
	cd build/rnnoise && for f in denoise rnn rnn_data pitch kiss_fft celt_lpc; do $(CC) -O2 $(CFLAGS) -fPIC -ffunction-sections -fdata-sections -w -Iinclude -c src/$$f.c -o $$f.o || exit 1; done
	ar rcs $@ build/rnnoise/*.o
build/audio.o: src/audio.cpp src/talk_apps.h src/audio.h src/elo.h build/miniaudio.h build/rnnoise/rnnoise.a assets/sounds/message.opus assets/sounds/calling.opus assets/sounds/ringing.opus assets/sounds/joined.opus assets/sounds/online.opus
	$(PART) -Ibuild/rnnoise/include -DELO_ASSETS='"$(CURDIR)/assets"' -c $< -o $@
.DEFAULT_GOAL := all
all: build/elod build/elo $(if $(QT_LIBS),build/elo-window build/elo-media)
build/window.moc: src/window.cpp
	@mkdir -p build
	$(MOC) $< -o $@
build/elo-window: src/window.cpp $(AUDIO) $(UI)
	$(CXX) $(CPPFLAGS) -O2 $(CXXFLAGS) -std=c++17 -fPIC $(WARN) -Ibuild $(QT_CFLAGS) -o $@ $< $(LDFLAGS) $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) -s
# what opens the pictures and videos of the chat, for the window: see src/media.c
build/media/lib/libavcodec.a: packaging/media.sh
	packaging/media.sh
	@touch $@
build/elo-media: src/media.c src/media.h build/media/lib/libavcodec.a
	$(CC) -D_GNU_SOURCE $(CPPFLAGS) -O2 $(CFLAGS) -std=gnu11 $(WARN) -fPIE -pie -fstack-protector-strong -ffunction-sections -Ibuild/media/include -o $@ $< $(LDFLAGS) \
	  -Lbuild/media/lib -lavformat -lavcodec -lswresample -lswscale -lavutil -ldav1d -lz -lm -lpthread -Wl,--gc-sections -Wl,-z,relro,-z,now -s
build/elo: src/elo.c src/enlace.h src/rt.h src/dbus.h
	@mkdir -p build
	$(CC) $(TRAY_CFLAGS) -o $@ src/elo.c $(TRAY_LDFLAGS)
# what the service has in Rust: see rust/README.md
RUST = env -u MAKEFLAGS -u MFLAGS CARGO_TARGET_DIR=$(CURDIR)/build/rust CARGO_NET_OFFLINE=true $(CARGO)
build/librust.a: rust/Cargo.toml rust/Cargo.lock $(wildcard rust/src/*.rs)
	@mkdir -p build
	cd rust && $(RUST) build -q --release --locked
	cp build/rust/release/libenlace.a $@
build/elod: src/rust.h
build/elod: LDFLAGS += -Wl,-z,shstk # its functions return as they should, but the compiler does not write it
build/elod: $(SVC) src/elo.h src/voice.h src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/chat.h src/update_key.h vendor/monocypher.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SVC_CFLAGS) -o $@ $(SVC) $(LDFLAGS) -pie -Wl,--gc-sections -Wl,-z,relro,-z,now -s
# the service as on Windows, with the traffic in tunnel.c, to test it here against the kernel
USER = src/elod.c src/chat.c src/nl.c src/tunnel.c src/wg.c src/filter.c src/code.c src/helper.c vendor/monocypher.c vendor/monocypher-ed25519.c
USER += build/librust.a
USER_FLAGS ?= -O2
build/elod-user: $(USER) src/elo.h src/voice.h src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/chat.h src/os.h src/wg.h src/filter.h src/tunnel.h src/thread.h
	@mkdir -p build
	$(CC) -D_GNU_SOURCE -DUSER_NET -std=gnu11 $(WARN) $(USER_FLAGS) -o $@ $(USER) -lpthread
build/t_window: tests/t_window.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_voice: tests/t_voice.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
# The separate plugin tree and its tests are only in a repository checkout.
ifneq ($(wildcard plugins/tab.json),)
build/t_plugins: tests/t_plugins.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_link: tests/t_link.cpp $(AUDIO) $(UI) build/plugin_talk
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/plugin_talk: tests/plugin_talk.c plugins/kit/elo_plugin.h
	$(CC) -static -O1 -Wall -Wextra -o $@ $<
else
build/t_plugins build/t_link: ;
endif
build/t_chat: tests/t_chat.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_files: tests/t_files.cpp tests/t_chat.cpp $(AUDIO) $(UI) build/elo-media
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_spoken: tests/t_spoken.cpp $(AUDIO) $(UI) build/elo-media
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_access: tests/t_access.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_screen: tests/t_screen.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(filter-out build/capture.o,$(AUDIO)) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_group: tests/t_group.cpp tests/t_screen.cpp $(AUDIO) $(UI)
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(filter-out build/capture.o,$(AUDIO)) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_pace: tests/t_pace.cpp tests/t_screen.cpp $(AUDIO) $(UI)
	$(CXX) -O2 -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(filter-out build/capture.o,$(AUDIO)) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_media: tests/t_media.cpp $(AUDIO) $(UI) build/elo-media
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/samples.ok: tests/media_samples.sh
	mkdir -p build/samples && tests/media_samples.sh build/samples && touch $@
build/t_capture: tests/t_capture.cpp $(AUDIO)
	$(CXX) -O1 -g -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(AUDIO) $(QT_LIBS) $(SOUND_LIBS)
build/t_talk: tests/t_talk.cpp src/talk_apps.h
	@mkdir -p build
	$(CXX) -std=c++17 $(WARN) -o $@ $<
build/fuzz_chat: tests/fuzz_chat.c src/chat.c src/chat.h src/code.c
	$(CC) -g -O1 -D_GNU_SOURCE $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ tests/fuzz_chat.c src/chat.c src/code.c vendor/monocypher.c
build/fuzz_group: tests/fuzz_group.c $(SVC) src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_join: tests/fuzz_join.c $(SVC) src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_plug: tests/fuzz_plug.c $(SVC) src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_access: tests/fuzz_access.c $(SVC) src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/t_online: tests/t_online.c $(SVC) src/group.h src/plug.h src/access.h src/access_ask.h src/compat.h src/enlace.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/t_wg: tests/t_wg.c src/wg.c src/filter.c src/code.c src/wg.h src/filter.h
	@mkdir -p build
	$(CC) -g -O1 $(WARN) -fsanitize=address,undefined -o $@ tests/t_wg.c src/wg.c src/filter.c src/code.c vendor/monocypher.c
build/fuzz_book: tests/fuzz_book.c src/rust.h build/librust.a
	$(CC) -g -O1 $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< build/librust.a
# the rules of rust/README.md: the lints, the tests, and no code left that can panic
check-rust: build/fuzz_book
	if $(CARGO) clippy --version >/dev/null 2>&1; then cd rust && $(RUST) clippy -q --release -- -D warnings; else echo "no clippy here: the lints were left out"; fi
	ar p build/librust.a $$(ar t build/librust.a | grep '^enlace-') > build/rust/own.o
	! nm build/rust/own.o | grep -i panic
	build/fuzz_book
check: check-rust
check: build/samples.ok build/t_media build/t_files build/t_spoken build/elod build/elod-user build/t_window build/t_access build/t_chat build/t_voice build/t_screen build/t_group build/t_pace build/fuzz_chat build/fuzz_group build/fuzz_join build/fuzz_plug build/fuzz_access build/t_online build/t_wg build/t_talk build/t_plugins build/t_link
	build/t_talk
	if [ -f tests/plugins.sh ]; then tests/plugins.sh; fi
	QT_QPA_PLATFORM=offscreen build/t_pace
	build/fuzz_chat
	build/fuzz_group
	build/fuzz_join
	build/fuzz_plug
	build/fuzz_access
	build/t_online
	build/t_wg
	tests/media.sh
	tests/run.sh $(CURDIR)/build/elod "both easy" "8 s apart" "ipv6 both" "ipv6 one side" "blocked, tcp" "blocked one side" "both hard"
	# Rewriting ports with nftables requires real root. Test the Windows engine here and the kernel in tests/root.sh.
	USER_NET=ab tests/run.sh $(CURDIR)/build/elod "hard nat A" "hard nat B"
	USER_NET=ab LAB=lab2.py tests/run.sh $(CURDIR)/build/elod renewed4 renewed_user behind behind_first relay_last meet no_way off_on direct_join
	LAB=lab2.py tests/run.sh $(CURDIR)/build/elod direct_join confirm_timeout window_confirm
	LAB=lab2.py tests/run.sh $(CURDIR)/build/elod voice voices group muted groups gfiles files spoken plugins plugin_windows access access_time access_ask access_block access_window access_file online photo screen slow fast chat crowd lossy inside6 firewall return again rejoin net two_nets paused reach knock bridge_join bridge_stuck bridge_ends bridge_direct relay_default relay_last meet meet_off no_way off_on wg_blocked behind behind_first behind_no order secret fraud window talk router router_no pcp renewed renewed4 shifted
# only what this change can break, in a minute or two: see tests/quick.sh
quick:
	tests/quick.sh
clean:
	rm -rf build
.PHONY: all check check-rust quick clean

LIBDIR = $(DESTDIR)$(PREFIX)/lib
SHARE = $(DESTDIR)$(PREFIX)/share
install: all
	install -Dm755 build/elo $(DESTDIR)$(PREFIX)/bin/elo
	install -Dm755 build/elod $(DESTDIR)$(PREFIX)/bin/elod
	install -Dm755 data/enlace-cli $(DESTDIR)$(PREFIX)/bin/enlace-cli
	if [ -f build/elo-window ]; then install -Dm755 build/elo-window $(LIBDIR)/elo/elo-window; fi
	if [ -f build/elo-media ]; then install -Dm755 build/elo-media $(LIBDIR)/elo/elo-media; fi
	install -Dm755 data/elo-firewall $(LIBDIR)/elo/elo-firewall
	install -Dm755 data/elo-update $(LIBDIR)/elo/elo-update
	install -Dm644 data/io.github.jumperluko.enlace.policy $(SHARE)/polkit-1/actions/io.github.jumperluko.enlace.policy
	install -Dm644 data/elo.socket $(LIBDIR)/systemd/system/elo.socket
	install -Dm644 data/elo.service $(LIBDIR)/systemd/system/elo.service
	install -Dm644 data/elo-networkmanager.conf $(LIBDIR)/NetworkManager/conf.d/elo.conf
	install -Dm644 data/elo.desktop $(SHARE)/applications/elo.desktop
	for i in enlace-vpn enlace-vpn-off-symbolic enlace-vpn-online-symbolic enlace-vpn-call-symbolic enlace-vpn-sharing-symbolic enlace-vpn-call-sharing-symbolic; do install -Dm644 assets/icons/$$i.svg $(SHARE)/icons/hicolor/scalable/apps/$$i.svg; done
	install -Dm644 LICENSE $(SHARE)/licenses/elo/LICENSE
	install -Dm644 vendor/LICENCE.md $(SHARE)/licenses/elo/MONOCYPHER
	install -Dm644 rust/LICENSE.core $(SHARE)/licenses/elo/LICENSE.rust
	if [ -f build/video/LICENSE.libvpx ]; then install -m644 build/video/LICENSE.libvpx build/video/LICENSE.libyuv $(SHARE)/licenses/elo/; fi
	if [ -f build/rnnoise/COPYING ]; then install -Dm644 build/rnnoise/COPYING $(SHARE)/licenses/elo/LICENSE.rnnoise; fi
	if [ -f build/media/LICENSE.ffmpeg ]; then install -m644 build/media/LICENSE.ffmpeg build/media/LICENSE.dav1d $(SHARE)/licenses/elo/; fi
# without the window and the tray icon: only the service and its menus in the terminal
install-server: build/elod
	install -Dm755 build/elod $(DESTDIR)$(PREFIX)/bin/elod
	install -Dm755 data/enlace-cli $(DESTDIR)$(PREFIX)/bin/enlace-cli
	install -Dm755 data/elo-firewall $(LIBDIR)/elo/elo-firewall
	install -Dm755 data/elo-update $(LIBDIR)/elo/elo-update
	install -Dm644 data/elo.socket $(LIBDIR)/systemd/system/elo.socket
	install -Dm644 data/elo.service $(LIBDIR)/systemd/system/elo.service
	install -Dm644 data/elo-networkmanager.conf $(LIBDIR)/NetworkManager/conf.d/elo.conf
	install -Dm644 LICENSE $(SHARE)/licenses/elo/LICENSE
	install -Dm644 vendor/LICENCE.md $(SHARE)/licenses/elo/MONOCYPHER
	install -Dm644 rust/LICENSE.core $(SHARE)/licenses/elo/LICENSE.rust
.PHONY: install install-server
