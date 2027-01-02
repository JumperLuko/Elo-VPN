# SPDX-License-Identifier: GPL-3.0-or-later
# A portal for the tests: it asks nobody, and hands over the first screen of the
# GNOME that runs beside it. See grab.sh.
import os, socket
from gi.repository import Gio, GLib
S, M = 'org.freedesktop.portal.ScreenCast', 'org.gnome.Mutter.ScreenCast'
XML = '''<node><interface name="%s">
<method name="CreateSession"><arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method>
<method name="SelectSources"><arg type="o" direction="in"/><arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method>
<method name="Start"><arg type="o" direction="in"/><arg type="s" direction="in"/><arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method>
<method name="OpenPipeWireRemote"><arg type="o" direction="in"/><arg type="a{sv}" direction="in"/><arg type="h" direction="out"/></method>
<property name="AvailableSourceTypes" type="u" access="read"/><property name="AvailableCursorModes" type="u" access="read"/><property name="version" type="u" access="read"/>
</interface></node>''' % S
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
def mutter(path, iface, m, sig, *a): return bus.call_sync(M, path, iface, m, GLib.Variant(sig, a) if sig else None, None, 0, 15000, None).unpack()
def call(c, sender, path, iface, m, args, inv):
    a = args.unpack()
    if m == 'OpenPipeWireRemote':
        s = socket.socket(socket.AF_UNIX); s.connect(os.environ['XDG_RUNTIME_DIR'] + '/pipewire-0')
        return inv.return_value_with_unix_fd_list(GLib.Variant('(h)', (0,)), Gio.UnixFDList.new_from_array([s.detach()]))
    r = '/org/freedesktop/portal/desktop/request/%s/%s' % (sender[1:].replace('.', '_'), a[-1]['handle_token'])
    inv.return_value(GLib.Variant('(o)', (r,)))
    def answer(d): bus.emit_signal(sender, r, 'org.freedesktop.portal.Request', 'Response', GLib.Variant('(ua{sv})', (0, d)))
    if m != 'Start': return answer({'session_handle': GLib.Variant('s', '/org/freedesktop/portal/desktop/session/x')} if m == 'CreateSession' else {})
    s = mutter('/org/gnome/Mutter/ScreenCast', M, 'CreateSession', '(a{sv})', {})[0]
    t = mutter(s, M + '.Session', 'RecordMonitor', '(sa{sv})', 'Meta-0', {'cursor-mode': GLib.Variant('u', 1)})[0]
    bus.signal_subscribe(M, M + '.Stream', 'PipeWireStreamAdded', t, None, 0, lambda *x: answer({'streams': GLib.Variant('a(ua{sv})', [(x[5].unpack()[0], {'source_type': GLib.Variant('u', 1), 'position': GLib.Variant('(ii)', (0, 0)), 'size': GLib.Variant('(ii)', (1920, 1080))})])}))
    mutter(s, M + '.Session', 'Start', None)
bus.register_object('/org/freedesktop/portal/desktop', Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], call, lambda c, s, p, i, n: GLib.Variant('u', 3 if n == 'AvailableSourceTypes' else 7 if n == 'AvailableCursorModes' else 5), None)
Gio.bus_own_name_on_connection(bus, 'org.freedesktop.portal.Desktop', 0, None, None)
GLib.MainLoop().run()
