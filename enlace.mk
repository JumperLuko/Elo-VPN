# SPDX-License-Identifier: GPL-3.0-or-later
#
# What Enlace adds to the Makefile, which is the one of Elo and only includes
# this and calls INSTALL_OWN. New programs, tests and files go here.

# ---- the service: what it has in Rust, see rust/README.md
CARGO ?= cargo
RUST = env -u MAKEFLAGS -u MFLAGS CARGO_TARGET_DIR=$(CURDIR)/build/rust CARGO_NET_OFFLINE=true $(CARGO)
SVC += build/librust.a
build/librust.a: rust/Cargo.toml rust/Cargo.lock $(wildcard rust/src/*.rs)
	@mkdir -p build
	cd rust && $(RUST) build -q --release --locked
	cp build/rust/release/libenlace.a $@
build/elod: LDFLAGS += -Wl,-z,shstk # its functions return as they should, but the compiler does not write it
build/elod-user: USER += build/librust.a
OWN_SVC = src/own.h src/own_svc.h src/enlace.h src/rust.h src/guest.h src/access.h src/access_ask.h src/compat.h src/council.h src/manager.h src/ticket.h src/organic.h src/domain.h src/onion.h src/forward.h src/history.h src/passage.h src/ultra.h
build/elod build/elod-user build/fuzz_group build/fuzz_join build/fuzz_plug build/fuzz_access build/fuzz_ticket build/fuzz_onion build/sim_council build/sim_organic build/t_online: $(OWN_SVC) build/librust.a
build/elo: src/own_tray.h src/enlace.h

# ---- the window
UI += src/enlace.h src/look.h src/look_ui.h src/signs.h src/spoken_ui.h src/access_ui.h src/admins_ui.h src/invite_ui.h src/organic_ui.h src/domain_ui.h src/forward_ui.h src/history_ui.h src/passage_ui.h src/onion_ui.h src/ultra_ui.h src/voice_note.h src/card_ui.h src/screen_codec.h
AUDIO := build/voice_note.o build/screen_codec.o $(AUDIO) build/shades.o
build/voice_note.o: src/voice_note.cpp src/voice_note.h src/audio.h
	@mkdir -p build
	$(PART) $(WARN) -c $< -o $@
build/shades.o: src/shades.cpp src/shades.h src/video.h
	@mkdir -p build
	$(PART) $(WARN) -c $< -o $@
build/video.o: src/shades.h
build/screen_codec.o: src/screen_codec.cpp src/screen_codec.h src/card.h src/shades.h src/video.h build/video/libelovideo.a
	$(PART) $(WARN) -c $< -o $@
# the graphics card, for the screens: see src/card.c. Without the development
# files of libdrm it is left out, and the processor does it all
CARD = $(CC) -D_GNU_SOURCE $(CPPFLAGS) -O2 $(CFLAGS) -std=gnu11 $(WARN) -fPIE -pie -fstack-protector-strong -ffunction-sections
all: $(if $(QT_LIBS),$(shell pkg-config --exists libdrm && echo build/enlace-card))
build/enlace-media: src/live.h src/card.h
build/card/lib/libavcodec.a: packaging/card.sh packaging/card-rate.patch
	packaging/card.sh
	@touch $@
build/enlace-card: src/card.c src/card.h src/live.h build/card/lib/libavcodec.a
	$(CARD) -Ibuild/card/include -o $@ $< $(LDFLAGS) -Lbuild/card/lib -Wl,-rpath-link,build/card/lib -lavcodec -lavutil -lva-drm -lva -lm -lpthread -Wl,--gc-sections -Wl,-z,relro,-z,now -s
# the pictures of the desktop, read off the card: see src/grab.c. It links nothing of OpenGL
all: $(if $(QT_LIBS),$(shell pkg-config --exists egl && echo build/enlace-grab))
build/enlace-grab: src/grab.c src/grab.h
	$(CARD) -o $@ $< $(LDFLAGS) -ldl -Wl,--gc-sections -Wl,-z,relro,-z,now -s
build/pretend/enlace-grab: src/grab.c src/grab.h
	@mkdir -p build/pretend
	$(CARD) -DGRAB_PRETEND -o $@ $<
build/capture.o: src/capture_grab.h src/grab.h src/enlace.h
# the same with the processor in the place of the card, for the tests: with the FFmpeg of the system
build/pretend/enlace-card: src/card.c src/card.h src/live.h build/enlace-media
	@mkdir -p build/pretend
	ln -sfn ../enlace-media build/pretend/enlace-media
	$(CARD) -DCARD_PRETEND -Wno-deprecated-declarations -o $@ $< $(shell pkg-config --cflags --libs libavcodec libavutil)
build/pretend/t_card: tests/t_card.cpp src/screen_codec.cpp src/screen_codec.h src/card.h build/shades.o build/video.o build/pretend/enlace-card
	$(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC $(WARN) -Ibuild -Ibuild/video/include -o $@ $< src/screen_codec.cpp build/shades.o build/video.o build/video/libelovideo.a $(QT_LIBS) -lpthread
# for a PC with a card: what it does, and what it takes off the processor
build/card_try: tests/card_try.cpp src/screen_codec.cpp src/screen_codec.h src/card.h build/shades.o build/video.o build/enlace-card build/enlace-media
	$(CXX) -O2 -std=c++17 -fPIC $(WARN) -Ibuild -Ibuild/video/include -o $@ $< src/screen_codec.cpp build/shades.o build/video.o build/video/libelovideo.a $(QT_LIBS) -lpthread -Wl,--gc-sections -s

# ---- the tests. "make check" runs these too
QT_TEST = $(CXX) -O1 -g -fsanitize=address,undefined -std=c++17 -fPIC -Ibuild $(QT_CFLAGS) -o $@ $< $(QT_LIBS) $(AUDIO) $(SOUND_LIBS) $(shell pkg-config --cflags --libs Qt6Test)
build/t_spoken: tests/t_spoken.cpp $(AUDIO) $(UI) build/enlace-media
	$(QT_TEST)
build/t_access: tests/t_access.cpp $(AUDIO) $(UI)
	$(QT_TEST)
build/t_invite: tests/t_invite.cpp $(AUDIO) $(UI)
	$(QT_TEST)
build/t_organic: tests/t_organic.cpp $(AUDIO) $(UI)
	$(QT_TEST)
build/t_ultra: tests/t_ultra.cpp $(AUDIO) $(UI)
	$(QT_TEST)
build/t_look: tests/t_look.cpp $(AUDIO) $(UI)
	$(QT_TEST)
build/fuzz_access: tests/fuzz_access.c $(SVC) src/group.h src/plug.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_ticket: tests/fuzz_ticket.c $(SVC) src/group.h src/plug.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_onion: tests/fuzz_onion.c $(SVC) src/group.h src/plug.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/sim_council: tests/sim_council.c $(SVC) src/group.h src/plug.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/sim_organic: tests/sim_organic.c $(SVC) src/group.h src/plug.h src/voice.h src/elo.h
	@mkdir -p build
	$(CC) -g -O1 -D_GNU_SOURCE -std=gnu11 -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< $(filter-out src/elod.c,$(SVC))
build/fuzz_book: tests/fuzz_book.c src/rust.h build/librust.a
	$(CC) -g -O1 $(WARN) -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ $< build/librust.a
# the rules of rust/README.md: the lints, the tests, and no code left that can panic
check-rust: build/fuzz_book
	if $(CARGO) clippy --version >/dev/null 2>&1; then cd rust && $(RUST) clippy -q --release -- -D warnings; else echo "no clippy here: the lints were left out"; fi
	ar p build/librust.a $$(ar t build/librust.a | grep '^enlace-') > build/rust/own.o
	! nm build/rust/own.o | grep -i panic
	build/fuzz_book
check: check-own
check-own: check-rust build/elod build/elod-user build/fuzz_access build/fuzz_ticket build/fuzz_onion build/sim_council build/sim_organic build/t_access build/t_invite build/t_organic build/t_ultra build/t_look build/t_spoken build/pretend/t_card | build/t_window build/t_chat build/t_voice build/t_screen build/t_group
	build/fuzz_access
	build/fuzz_ticket
	build/fuzz_onion
	build/sim_council
	build/sim_organic
	build/pretend/t_card
	build/t_look
	tests/forward.py build/elod
	LIMIT=400 LAB=lab2.py tests/run.sh $(CURDIR)/build/elod spoken who access access_time access_ask access_block block_remote access_window forward forward_cli history passage ultra ultra_falls ultra_three ultra_window ultra_cli access_file admins admins_more managers tickets invite_window organic organic_window domain tor_invite tor_more tor_back tor_bad card card_groups card_remote
# only what this change can break, in a minute or two: see tests/quick.sh
quick:
	tests/quick.sh
.PHONY: check-own check-rust quick install-server

# ---- the files that Elo does not have.
define INSTALL_OWN
if [ -f build/enlace-card ]; then install -Dm755 build/enlace-card $(LIBDIR)/enlace/enlace-card; fi
	if [ -f build/enlace-grab ]; then install -Dm755 build/enlace-grab $(LIBDIR)/enlace/enlace-grab; fi
	install -Dm755 data/enlace-cli $(DESTDIR)$(PREFIX)/bin/enlace-cli
	install -Dm644 rust/LICENSE.core $(SHARE)/licenses/enlace/LICENSE.rust
endef
# without the window and the tray icon: only the service and its menus in the terminal
install-server: build/elod
	install -Dm755 build/elod $(DESTDIR)$(PREFIX)/bin/enlaced
	install -Dm755 data/enlace-cli $(DESTDIR)$(PREFIX)/bin/enlace-cli
	install -Dm755 data/enlace-firewall $(LIBDIR)/enlace/enlace-firewall
	install -Dm755 data/enlace-update $(LIBDIR)/enlace/enlace-update
	install -Dm644 data/enlace.socket $(LIBDIR)/systemd/system/enlace.socket
	install -Dm644 data/enlace.service $(LIBDIR)/systemd/system/enlace.service
	install -Dm644 data/enlace-networkmanager.conf $(LIBDIR)/NetworkManager/conf.d/enlace.conf
	install -Dm644 LICENSE $(SHARE)/licenses/enlace/LICENSE
	install -Dm644 vendor/LICENCE.md $(SHARE)/licenses/enlace/MONOCYPHER
	install -Dm644 rust/LICENSE.core $(SHARE)/licenses/enlace/LICENSE.rust
