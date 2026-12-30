/* Copyright (C) 2026 Kxinha. This credit must be kept, see the end of LICENSE. */
/* SPDX-License-Identifier: GPL-3.0-or-later */

#pragma once
#include <cstdint>
#include <cstring>
#include <dlfcn.h>
#include <functional>

// The little of Wayland that Elo needs and Qt does not give: the pointer held in
// its place for games, the shortcuts of the desktop, and a mouse and a keyboard
// moved by a program where there is no portal for it. libwayland-client is
// looked for when Elo runs, and its library is the one that Qt uses. The names
// below are those of that library.
extern "C" {
struct wl_proxy;
struct wl_event_queue;
struct wl_interface;
struct wl_message { const char *name, *signature; const wl_interface **types; };
struct wl_interface { const char *name; int version, method_count; const wl_message *methods; int event_count; const wl_message *events; };
union wl_argument { int32_t i; uint32_t u; int32_t f; const char *s; void *o; uint32_t n; void *a; int32_t h; };
typedef int (*wl_dispatcher_func_t)(const void *, void *, uint32_t, const wl_message *, wl_argument *);
}
namespace way {
struct Lib {
    wl_proxy *(*connect)(const char *) = nullptr;
    void (*disconnect)(wl_proxy *) = nullptr;
    int (*roundtrip)(wl_proxy *, wl_event_queue *) = nullptr;
    int (*flush)(wl_proxy *) = nullptr;
    int (*get_fd)(wl_proxy *) = nullptr;
    int (*pending)(wl_proxy *, wl_event_queue *) = nullptr;
    int (*dispatch)(wl_proxy *, wl_event_queue *) = nullptr;
    int (*error)(wl_proxy *) = nullptr;
    wl_event_queue *(*queue)(wl_proxy *) = nullptr;
    void (*no_queue)(wl_event_queue *) = nullptr;
    wl_proxy *(*wrap)(void *) = nullptr;
    void (*unwrap)(void *) = nullptr;
    void (*set_queue)(wl_proxy *, wl_event_queue *) = nullptr;
    wl_proxy *(*make)(wl_proxy *, uint32_t, wl_argument *, const wl_interface *, uint32_t) = nullptr;
    void (*send)(wl_proxy *, uint32_t, wl_argument *) = nullptr;
    int (*listen)(wl_proxy *, wl_dispatcher_func_t, const void *, void *) = nullptr;
    void (*destroy)(wl_proxy *) = nullptr;
    const wl_interface *registry = nullptr, *seat = nullptr, *pointer = nullptr, *keyboard = nullptr, *surface = nullptr, *region = nullptr, *output = nullptr, *shm = nullptr, *pool = nullptr, *buffer = nullptr;
    bool ok = false;
    static Lib &get()
    {
        static Lib l;
        static bool once = l.load();
        (void)once;
        return l;
    }
private:
    template <class F> bool find(void *h, const char *n, F &f) { void *p = dlsym(h, n); memcpy(&f, &p, sizeof f); return p; }
    bool load()
    {
        void *h = dlopen("libwayland-client.so.0", RTLD_NOW);
        return ok = h && find(h, "wl_display_connect", connect) && find(h, "wl_display_disconnect", disconnect) && find(h, "wl_display_roundtrip_queue", roundtrip) && find(h, "wl_display_flush", flush) &&
            find(h, "wl_display_get_fd", get_fd) && find(h, "wl_display_dispatch_queue_pending", pending) && find(h, "wl_display_dispatch_queue", dispatch) && find(h, "wl_display_get_error", error) && find(h, "wl_display_create_queue", queue) && find(h, "wl_event_queue_destroy", no_queue) &&
            find(h, "wl_proxy_create_wrapper", wrap) && find(h, "wl_proxy_wrapper_destroy", unwrap) && find(h, "wl_proxy_set_queue", set_queue) &&
            find(h, "wl_proxy_marshal_array_constructor_versioned", make) && find(h, "wl_proxy_marshal_array", send) && find(h, "wl_proxy_add_dispatcher", listen) && find(h, "wl_proxy_destroy", destroy) &&
            find(h, "wl_registry_interface", registry) && find(h, "wl_seat_interface", seat) && find(h, "wl_pointer_interface", pointer) && find(h, "wl_keyboard_interface", keyboard) &&
            find(h, "wl_surface_interface", surface) && find(h, "wl_region_interface", region) && find(h, "wl_output_interface", output) && find(h, "wl_shm_interface", shm) && find(h, "wl_shm_pool_interface", pool) && find(h, "wl_buffer_interface", buffer);
    }
};
inline wl_argument U(uint32_t u) { wl_argument a; a.u = u; return a; }
inline wl_argument I(int32_t i) { wl_argument a; a.i = i; return a; }
inline wl_argument F(double f) { wl_argument a; a.f = int32_t(f * 256); return a; }
inline wl_argument O(void *o) { wl_argument a; a.o = o; return a; }
inline wl_argument S(const char *s) { wl_argument a; a.s = s; return a; }
inline wl_argument H(int fd) { wl_argument a; a.h = fd; return a; }
template <class... A> void send(wl_proxy *p, uint32_t what, A... a) { wl_argument l[sizeof...(a) + 1] = {a...}; Lib::get().send(p, what, l); }
template <class... A> wl_proxy *make(wl_proxy *p, uint32_t what, const wl_interface *kind, uint32_t version, A... a) { wl_argument l[sizeof...(a) + 1] = {a...}; return Lib::get().make(p, what, l, kind, version); }
// the last request of an object is its end
inline void end(wl_proxy *&p, uint32_t destroy) { if (p) send(p, destroy), Lib::get().destroy(p), p = nullptr; }

using Heard = std::function<void(uint32_t what, const wl_argument *a)>;
inline int heard(const void *who, void *, uint32_t what, const wl_message *, wl_argument *a) { (*static_cast<const Heard *>(who))(what, a); return 0; }

// The protocols, as wayland-scanner writes them.
struct Kinds {
    wl_interface locks{}, locked{}, relatives{}, relative{}, inhibits{}, inhibitor{}, mice{}, mouse{}, boards{}, board{}, shots{}, shot{}, places{}, place{};
    static Kinds &get() { static Kinds k; return k; }
private:
    const wl_interface *t_lock[5], *t_region[1], *t_rel[2], *t_inhibit[3], *t_mouse[3], *t_mouse_at[3], *t_board[2], *t_shot[3], *t_part[7], *t_copy[1], *t_place[2], *none[6] = {};
    wl_message m_locks[3], m_locked[3], e_locked[2], m_relatives[2], m_relative[1], e_relative[1], m_inhibits[2], m_inhibitor[1], e_inhibitor[2], m_mice[3], m_mouse[9], m_boards[1], m_board[4], m_shots[3], m_shot[3], e_shot[7], m_places[2], m_place[1], e_place[5];
    Kinds()
    {
        const Lib &l = Lib::get();
        t_lock[0] = &locked, t_lock[1] = l.surface, t_lock[2] = l.pointer, t_lock[3] = l.region, t_lock[4] = nullptr, t_region[0] = l.region;
        t_rel[0] = &relative, t_rel[1] = l.pointer, t_inhibit[0] = &inhibitor, t_inhibit[1] = l.surface, t_inhibit[2] = l.seat;
        t_mouse[0] = l.seat, t_mouse[1] = &mouse, t_mouse_at[0] = l.seat, t_mouse_at[1] = l.output, t_mouse_at[2] = &mouse, t_board[0] = l.seat, t_board[1] = &board;
        m_locks[0] = {"destroy", "", none}, m_locks[1] = {"lock_pointer", "noo?ou", t_lock}, m_locks[2] = {"confine_pointer", "noo?ou", t_lock};
        m_locked[0] = {"destroy", "", none}, m_locked[1] = {"set_cursor_position_hint", "ff", none}, m_locked[2] = {"set_region", "?o", t_region};
        e_locked[0] = {"locked", "", none}, e_locked[1] = {"unlocked", "", none};
        m_relatives[0] = {"destroy", "", none}, m_relatives[1] = {"get_relative_pointer", "no", t_rel}, m_relative[0] = {"destroy", "", none}, e_relative[0] = {"relative_motion", "uuffff", none};
        m_inhibits[0] = {"destroy", "", none}, m_inhibits[1] = {"inhibit_shortcuts", "noo", t_inhibit}, m_inhibitor[0] = {"destroy", "", none}, e_inhibitor[0] = {"active", "", none}, e_inhibitor[1] = {"inactive", "", none};
        m_mice[0] = {"create_virtual_pointer", "?on", t_mouse}, m_mice[1] = {"destroy", "", none}, m_mice[2] = {"create_virtual_pointer_with_output", "2?o?on", t_mouse_at};
        m_mouse[0] = {"motion", "uff", none}, m_mouse[1] = {"motion_absolute", "uuuuu", none}, m_mouse[2] = {"button", "uuu", none}, m_mouse[3] = {"axis", "uuf", none}, m_mouse[4] = {"frame", "", none},
        m_mouse[5] = {"axis_source", "u", none}, m_mouse[6] = {"axis_stop", "uu", none}, m_mouse[7] = {"axis_discrete", "uufi", none}, m_mouse[8] = {"destroy", "", none};
        m_boards[0] = {"create_virtual_keyboard", "on", t_board};
        m_board[0] = {"keymap", "uhu", none}, m_board[1] = {"key", "uuu", none}, m_board[2] = {"modifiers", "uuuu", none}, m_board[3] = {"destroy", "", none};
        t_shot[0] = &shot, t_shot[1] = nullptr, t_shot[2] = l.output, t_copy[0] = l.buffer;
        for (int i = 0; i < 7; i++) t_part[i] = i < 3 ? t_shot[i] : nullptr;
        m_shots[0] = {"capture_output", "nio", t_shot}, m_shots[1] = {"capture_output_region", "nioiiii", t_part}, m_shots[2] = {"destroy", "", none};
        m_shot[0] = {"copy", "o", t_copy}, m_shot[1] = {"destroy", "", none}, m_shot[2] = {"copy_with_damage", "2o", t_copy};
        e_shot[0] = {"buffer", "uuuu", none}, e_shot[1] = {"flags", "u", none}, e_shot[2] = {"ready", "uuu", none}, e_shot[3] = {"failed", "", none}, e_shot[4] = {"damage", "2uuuu", none}, e_shot[5] = {"linux_dmabuf", "3uuu", none}, e_shot[6] = {"buffer_done", "3", none};
        t_place[0] = &place, t_place[1] = l.output, m_places[0] = {"destroy", "", none}, m_places[1] = {"get_xdg_output", "no", t_place}, m_place[0] = {"destroy", "", none};
        e_place[0] = {"logical_position", "ii", none}, e_place[1] = {"logical_size", "ii", none}, e_place[2] = {"done", "", none}, e_place[3] = {"name", "2s", none}, e_place[4] = {"description", "2s", none};
        places = {"zxdg_output_manager_v1", 3, 2, m_places, 0, nullptr}, place = {"zxdg_output_v1", 3, 1, m_place, 5, e_place};
        shots = {"zwlr_screencopy_manager_v1", 3, 3, m_shots, 0, nullptr}, shot = {"zwlr_screencopy_frame_v1", 3, 3, m_shot, 7, e_shot};
        locks = {"zwp_pointer_constraints_v1", 1, 3, m_locks, 0, nullptr}, locked = {"zwp_locked_pointer_v1", 1, 3, m_locked, 2, e_locked};
        relatives = {"zwp_relative_pointer_manager_v1", 1, 2, m_relatives, 0, nullptr}, relative = {"zwp_relative_pointer_v1", 1, 1, m_relative, 1, e_relative};
        inhibits = {"zwp_keyboard_shortcuts_inhibit_manager_v1", 1, 2, m_inhibits, 0, nullptr}, inhibitor = {"zwp_keyboard_shortcuts_inhibitor_v1", 1, 1, m_inhibitor, 2, e_inhibitor};
        mice = {"zwlr_virtual_pointer_manager_v1", 2, 3, m_mice, 0, nullptr}, mouse = {"zwlr_virtual_pointer_v1", 2, 9, m_mouse, 0, nullptr};
        boards = {"zwp_virtual_keyboard_manager_v1", 1, 1, m_boards, 0, nullptr}, board = {"zwp_virtual_keyboard_v1", 1, 4, m_board, 0, nullptr};
    }
};
}
