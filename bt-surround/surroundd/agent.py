#!/usr/bin/env python3
"""
Bluetooth pairing agent for the surround box (runs as root).

Accepts pairing without a PIN ("Just Works"), the way speakers and phones expect.
Strangers can't pair: surroundd only makes the box discoverable and pairable
for 3 minutes after you press "Pair phone".
"""
import logging

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

AGENT_IF = "org.bluez.Agent1"
AGENT_PATH = "/surround/agent"
log = logging.getLogger("surround-agent")


def device_paired(bus, device):
    try:
        props = dbus.Interface(bus.get_object("org.bluez", device), "org.freedesktop.DBus.Properties")
        return bool(props.Get("org.bluez.Device1", "Paired"))
    except dbus.DBusException:
        return False


class Rejected(dbus.DBusException):
    _dbus_error_name = "org.bluez.Error.Rejected"


class Agent(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, AGENT_PATH)
        self.bus = bus

    @dbus.service.method(AGENT_IF, in_signature="", out_signature="")
    def Release(self):
        pass

    @dbus.service.method(AGENT_IF, in_signature="os", out_signature="")
    def AuthorizeService(self, device, uuid):
        # Only devices that already paired (during a pairing window) may connect.
        if not device_paired(self.bus, device):
            log.info("Refused service %s for unpaired %s", uuid, device)
            raise Rejected("Not paired")

    @dbus.service.method(AGENT_IF, in_signature="o", out_signature="s")
    def RequestPinCode(self, device):
        return "0000"

    @dbus.service.method(AGENT_IF, in_signature="o", out_signature="u")
    def RequestPasskey(self, device):
        return dbus.UInt32(0)

    @dbus.service.method(AGENT_IF, in_signature="ouq", out_signature="")
    def DisplayPasskey(self, device, passkey, entered):
        pass

    @dbus.service.method(AGENT_IF, in_signature="os", out_signature="")
    def DisplayPinCode(self, device, pincode):
        pass

    @dbus.service.method(AGENT_IF, in_signature="ou", out_signature="")
    def RequestConfirmation(self, device, passkey):
        log.info("Pairing %s", device)

    @dbus.service.method(AGENT_IF, in_signature="o", out_signature="")
    def RequestAuthorization(self, device):
        log.info("Pairing %s", device)

    @dbus.service.method(AGENT_IF, in_signature="", out_signature="")
    def Cancel(self):
        pass


def register(bus):
    manager = dbus.Interface(bus.get_object("org.bluez", "/org/bluez"), "org.bluez.AgentManager1")
    try:
        manager.RegisterAgent(AGENT_PATH, "NoInputNoOutput")
    except dbus.DBusException as e:
        if "AlreadyExists" not in (e.get_dbus_name() or ""):
            raise
    manager.RequestDefaultAgent(AGENT_PATH)
    log.info("Pairing agent registered")


def main():
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s")
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    Agent(bus)

    def on_bluez(owner):
        # Re-register whenever bluetoothd (re)starts.
        if owner:
            try:
                register(bus)
            except dbus.DBusException as e:
                log.warning("Could not register agent: %s", e)

    bus.watch_name_owner("org.bluez", on_bluez)
    GLib.MainLoop().run()


if __name__ == "__main__":
    main()
