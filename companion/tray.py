"""Tray icon for the companion app: a StatusNotifierItem with a small dbusmenu, over D-Bus with Gio.

GTK 4 has no tray of its own. GNOME shows these items with the AppIndicator extension (on by default on Ubuntu);
without a StatusNotifierWatcher on the bus the tray simply stays away and `available` stays False.
"""

from __future__ import annotations

import os
from collections.abc import Callable
from pathlib import Path

from gi.repository import Gio, GLib

WATCHER = "org.kde.StatusNotifierWatcher"
ITEM_PATH = "/StatusNotifierItem"
MENU_PATH = "/MenuBar"
ICONS = Path(__file__).resolve().parent / "icons"

ITEM_XML = """
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconThemePath" type="s" access="read"/>
    <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="SecondaryActivate">
      <arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/>
    </method>
    <method name="ContextMenu"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="ProvideXdgActivationToken"><arg name="token" type="s" direction="in"/></method>
    <method name="Scroll">
      <arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/>
    </method>
    <signal name="NewIcon"/>
    <signal name="NewToolTip"/>
    <signal name="NewStatus"><arg name="status" type="s"/></signal>
  </interface>
</node>
"""

MENU_XML = """
<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="TextDirection" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconThemePath" type="as" access="read"/>
    <method name="GetLayout">
      <arg name="parentId" type="i" direction="in"/>
      <arg name="recursionDepth" type="i" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="revision" type="u" direction="out"/>
      <arg name="layout" type="(ia{sv}av)" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="propertyNames" type="as" direction="in"/>
      <arg name="properties" type="a(ia{sv})" direction="out"/>
    </method>
    <method name="GetProperty">
      <arg name="id" type="i" direction="in"/>
      <arg name="name" type="s" direction="in"/>
      <arg name="value" type="v" direction="out"/>
    </method>
    <method name="Event">
      <arg name="id" type="i" direction="in"/>
      <arg name="eventId" type="s" direction="in"/>
      <arg name="data" type="v" direction="in"/>
      <arg name="timestamp" type="u" direction="in"/>
    </method>
    <method name="EventGroup">
      <arg name="events" type="a(isvu)" direction="in"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <method name="AboutToShow">
      <arg name="id" type="i" direction="in"/>
      <arg name="needUpdate" type="b" direction="out"/>
    </method>
    <method name="AboutToShowGroup">
      <arg name="ids" type="ai" direction="in"/>
      <arg name="updatesNeeded" type="ai" direction="out"/>
      <arg name="idErrors" type="ai" direction="out"/>
    </method>
    <signal name="ItemsPropertiesUpdated">
      <arg name="updatedProps" type="a(ia{sv})"/>
      <arg name="removedProps" type="a(ias)"/>
    </signal>
    <signal name="LayoutUpdated"><arg name="revision" type="u"/><arg name="parent" type="i"/></signal>
    <signal name="ItemActivationRequested"><arg name="id" type="i"/><arg name="timestamp" type="u"/></signal>
  </interface>
</node>
"""

OPEN_ID = 1
QUIT_ID = 3


Layout = tuple[int, dict[str, GLib.Variant], list[GLib.Variant]]


class Tray:
    """Bliep in the tray: "Bliep openen" or a double click calls on_open, "Afsluiten" calls on_quit.

    on_open gets the activation token the shell handed over (empty without one), so the window can take focus.
    """

    def __init__(self, title: str, icon: str, on_open: Callable[[str], None], on_quit: Callable[[], None]) -> None:
        self.title = title
        self.icon = icon
        self.on_open = on_open
        self.on_quit = on_quit
        self.token = ""
        self.available = False
        self.on_change: Callable[[bool], None] = lambda _available: None
        self.bus: Gio.DBusConnection | None = None
        self.name = f"org.kde.StatusNotifierItem-{os.getpid()}-1"
        # Label, or None for a separator; the id is the position in the menu.
        self.items = {OPEN_ID: "Bliep openen", 2: None, QUIT_ID: "Afsluiten"}

    def start(self) -> None:
        self.bus = Gio.bus_get_sync(Gio.BusType.SESSION)
        item = Gio.DBusNodeInfo.new_for_xml(ITEM_XML).interfaces[0]
        menu = Gio.DBusNodeInfo.new_for_xml(MENU_XML).interfaces[0]
        self.bus.register_object(ITEM_PATH, item, self._item_call, self._item_property, None)
        self.bus.register_object(MENU_PATH, menu, self._menu_call, self._menu_property, None)
        Gio.bus_own_name_on_connection(self.bus, self.name, Gio.BusNameOwnerFlags.NONE, None, None)
        # The watcher can come later (GNOME Shell still starting at login) or restart: register each time it appears.
        Gio.bus_watch_name_on_connection(self.bus, WATCHER, Gio.BusNameWatcherFlags.NONE, self._watcher_up,
                                         self._watcher_down)

    def _set_available(self, available: bool) -> None:
        if available != self.available:
            self.available = available
            self.on_change(available)

    def _watcher_up(self, bus: Gio.DBusConnection, _name: str, _owner: str) -> None:
        bus.call(WATCHER, "/StatusNotifierWatcher", WATCHER, "RegisterStatusNotifierItem",
                 GLib.Variant("(s)", (self.name,)), None, Gio.DBusCallFlags.NONE, -1, None, self._registered)

    def _registered(self, bus: Gio.DBusConnection, result: Gio.AsyncResult) -> None:
        try:
            bus.call_finish(result)
        except GLib.Error:
            self._set_available(False)
            return
        self._set_available(True)

    def _watcher_down(self, _bus: Gio.DBusConnection, _name: str) -> None:
        self._set_available(False)

    # --- org.kde.StatusNotifierItem ----------------------------------------------------
    def _item_property(self, _bus: Gio.DBusConnection, _sender: str, _path: str, _interface: str,
                       name: str) -> GLib.Variant | None:
        values = {
            "Category": GLib.Variant("s", "ApplicationStatus"),
            "Id": GLib.Variant("s", "bliep"),
            "Title": GLib.Variant("s", self.title),
            "Status": GLib.Variant("s", "Active"),
            "IconName": GLib.Variant("s", self.icon),
            "IconThemePath": GLib.Variant("s", str(ICONS)),
            "ToolTip": GLib.Variant("(sa(iiay)ss)", ("", [], self.title, "")),
            "ItemIsMenu": GLib.Variant("b", False),
            "Menu": GLib.Variant("o", MENU_PATH),
        }
        return values.get(name)

    def _item_call(self, _bus: Gio.DBusConnection, _sender: str, _path: str, _interface: str, method: str,
                   params: GLib.Variant, invocation: Gio.DBusMethodInvocation) -> None:
        if method == "ProvideXdgActivationToken":
            self.token = params.unpack()[0]
        if method in ("Activate", "SecondaryActivate"):
            GLib.idle_add(self._open)
        invocation.return_value(None)

    def _open(self) -> bool:
        token, self.token = self.token, ""
        self.on_open(token)
        return GLib.SOURCE_REMOVE

    def _quit(self) -> bool:
        self.on_quit()
        return GLib.SOURCE_REMOVE

    # --- com.canonical.dbusmenu ----------------------------------------------------------
    def _menu_property(self, _bus: Gio.DBusConnection, _sender: str, _path: str, _interface: str,
                       name: str) -> GLib.Variant | None:
        values = {
            "Version": GLib.Variant("u", 3),
            "TextDirection": GLib.Variant("s", "ltr"),
            "Status": GLib.Variant("s", "normal"),
            "IconThemePath": GLib.Variant("as", [str(ICONS)]),
        }
        return values.get(name)

    def _props(self, item_id: int) -> dict[str, GLib.Variant]:
        if item_id == 0:
            return {"children-display": GLib.Variant("s", "submenu")}
        if item_id not in self.items:
            return {}
        label = self.items[item_id]
        if label is None:
            return {"type": GLib.Variant("s", "separator")}
        return {"label": GLib.Variant("s", label), "enabled": GLib.Variant("b", True),
                "visible": GLib.Variant("b", True)}

    def _layout(self) -> Layout:
        children = [GLib.Variant("(ia{sv}av)", (item_id, self._props(item_id), [])) for item_id in self.items]
        return (0, self._props(0), children)

    def _menu_call(self, _bus: Gio.DBusConnection, _sender: str, _path: str, _interface: str, method: str,
                   params: GLib.Variant, invocation: Gio.DBusMethodInvocation) -> None:
        args = params.unpack()
        replies = {
            "GetLayout": lambda: GLib.Variant("(u(ia{sv}av))", (1, self._layout())),
            "GetGroupProperties": lambda: GLib.Variant("(a(ia{sv}))", ([(i, self._props(i)) for i in args[0]],)),
            "GetProperty": lambda: GLib.Variant("(v)", (self._props(args[0]).get(args[1], GLib.Variant("s", "")),)),
            "Event": lambda: self._clicked(args[0], args[1]),
            "EventGroup": lambda: self._event_group(args[0]),
            "AboutToShow": lambda: GLib.Variant("(b)", (False,)),
            "AboutToShowGroup": lambda: GLib.Variant("(aiai)", ([], [])),
        }
        invocation.return_value(replies[method]())

    def _event_group(self, events: list[tuple[int, str, GLib.Variant, int]]) -> GLib.Variant:
        for item_id, event_id, _data, _time in events:
            self._clicked(item_id, event_id)
        return GLib.Variant("(ai)", ([],))

    def _clicked(self, item_id: int, event_id: str) -> None:
        actions = {OPEN_ID: self._open, QUIT_ID: self._quit}
        if event_id == "clicked" and item_id in actions:
            GLib.idle_add(actions[item_id])
