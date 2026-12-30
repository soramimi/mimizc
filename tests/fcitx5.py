"""Exercise the Fcitx5 D-Bus frontend on a private bus."""
import subprocess
from gi.repository import Gio, GLib

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
service = 'org.fcitx.Fcitx5'


def call(path, interface, method, args=None):
    return bus.call_sync(service, path, interface, method, args, None,
                         Gio.DBusCallFlags.NONE, 5000, None).unpack()


path, _ = call('/org/freedesktop/portal/inputmethod', 'org.fcitx.Fcitx.InputMethod1',
               'CreateInputContext', GLib.Variant('(a(ss))', ([('program', 'mimizc-test')],)))
iface = 'org.fcitx.Fcitx.InputContext1'
committed = []
bus.signal_subscribe(service, iface, 'CommitString', path, None, Gio.DBusSignalFlags.NONE,
                     lambda *args: committed.append(args[5].unpack()[0]))
call(path, iface, 'FocusIn')
subprocess.run(['fcitx5-remote', '-s', 'mimizc'], check=True)
assert subprocess.check_output(['fcitx5-remote', '-n']).strip() == b'mimizc'
for key in [*map(ord, 'nihongo'), 32, 0xff0d]:
    for release in [False, True]:
        call(path, iface, 'ProcessKeyEvent',
             GLib.Variant('(uuubu)', (key, 0, 0, release, 0)))
        while GLib.MainContext.default().iteration(False):
            pass
call(path, iface, 'FocusOut')
call(path, iface, 'DestroyIC')
print(committed)
assert committed == ['日本語']
