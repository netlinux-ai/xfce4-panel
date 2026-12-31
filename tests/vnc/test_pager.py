#!/usr/bin/env python3
"""GUI tests for the workspace switcher (see run.sh).

Input is injected with XTEST; xdotool is not used because it crashes on
TightVNC, which has no XKB.

Environment: DISPLAY (the test desktop), VNC_PANEL (path to vnc-panel.sh),
SESSION_LOG (panel log), ARTIFACTS (where screenshots are written).

The layout comes from xfce4-panel-pager.xml: a 40 px panel at the top of the
screen with the switcher at its left end, two rows of four workspaces.
"""
import json
import os
import subprocess
import sys
import time
import traceback

from Xlib import X, XK, display
from Xlib.ext import xtest

VNC_PANEL = os.environ["VNC_PANEL"]
SESSION_LOG = os.environ["SESSION_LOG"]
ARTIFACTS = os.environ["ARTIFACTS"]

PANEL_SIZE, ROWS, COLUMNS = 40, 2, 4
WORKSPACES = ROWS * COLUMNS

d = display.Display()
root = d.screen().root
SCREEN_W, SCREEN_H = d.screen().width_in_pixels, d.screen().height_in_pixels
CELL_H = PANEL_SIZE / ROWS
CELL_W = CELL_H * SCREEN_W / SCREEN_H
NAMES = d.intern_atom("_NET_DESKTOP_NAMES")
UTF8 = d.intern_atom("UTF8_STRING")
NET_WM_NAME = d.intern_atom("_NET_WM_NAME")
WIDGETS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "widgets.py")

# the switcher's additions: what it does out of the box, and with all of them used
STOCK = {"rename-gesture": 0, "instant-names": False, "window-dragging": True, "unnamed-popup": 0,
         "move-workspaces": False}
ENABLED = {"rename-gesture": 1, "instant-names": True, "window-dragging": False, "unnamed-popup": 0,
           "move-workspaces": True}
RENAME = "Rename a workspace with"
INSTANT = "Show the name as soon as the pointer is over it"
DRAGGING = "Drag windows within the switcher"
MOVING = "Ctrl+drag a workspace to move it to an empty one"
UNNAMED = "For unnamed workspaces show"


# --- helpers -------------------------------------------------------------

def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=20).stdout.strip()


def session(*args):
    return run(VNC_PANEL, "exec", *args)


def xfconf(*args):
    return session("xfconf-query", "-c", "xfce4-panel", *args)


def option(name):
    """The saved value of a switcher setting, or None if never set."""
    prop = f"/plugins/plugin-1/{name}"
    if prop not in xfconf("-l").split():
        return None
    value = xfconf("-p", prop)
    return {"true": True, "false": False}.get(value, value if not value.isdigit() else int(value))


def configure(**changes):
    """Set switcher settings; keywords use _ for -."""
    for keyword, value in changes.items():
        name = keyword.replace("_", "-")
        kind, text = ("bool", str(value).lower()) if isinstance(value, bool) else ("uint", str(value))
        xfconf("-p", f"/plugins/plugin-1/{name}", "-n", "-t", kind, "-s", text)
        xfconf("-p", f"/plugins/plugin-1/{name}", "-s", text)
    time.sleep(0.5)


def use(options):
    configure(**{name.replace("-", "_"): value for name, value in options.items()})


def title(window_id):
    window = d.create_resource_object("window", window_id)
    try:
        prop = window.get_full_property(NET_WM_NAME, UTF8)
        return prop.value.decode() if prop else ""
    except Exception:
        return ""


def shot(name):
    run("import", "-window", "root", os.path.join(ARTIFACTS, name + ".png"))


def cell(number):
    """Centre of the cell of workspace `number` (counted from 0)."""
    row, column = divmod(number, COLUMNS)
    return (int((column + 0.5) * CELL_W), int((row + 0.5) * CELL_H))


AWAY = (SCREEN_W // 2, SCREEN_H - 100)


def fake(event, detail=0, **position):
    xtest.fake_input(d, event, detail, **position)
    d.sync()


def move(point):
    """Arrive as a real pointer does: entering a widget and then moving in it."""
    for offset in (2, 0):
        fake(X.MotionNotify, x=int(point[0]) - offset, y=int(point[1]))
        time.sleep(0.02)


def button(number, down):
    fake(X.ButtonPress if down else X.ButtonRelease, number)


def click(point, number=1):
    move(point)
    time.sleep(0.2)
    button(number, True)
    time.sleep(0.05)
    button(number, False)


def key(name, ctrl=False):
    """Press a key given by keysym name or as a single character."""
    keysym = XK.string_to_keysym(name) or ord(name)
    code = d.keysym_to_keycode(keysym)
    assert code, f"no key for {name!r}"
    modifiers = []
    if ctrl:
        modifiers.append(d.keysym_to_keycode(XK.XK_Control_L))
    if d.keycode_to_keysym(code, 0) != keysym:
        modifiers.append(d.keysym_to_keycode(XK.XK_Shift_L))
    for modifier in modifiers:
        fake(X.KeyPress, modifier)
    fake(X.KeyPress, code)
    fake(X.KeyRelease, code)
    for modifier in reversed(modifiers):
        fake(X.KeyRelease, modifier)
    time.sleep(0.03)


def drag(start, end, during=None):
    move(start)
    time.sleep(0.3)
    button(1, True)
    try:
        for step in range(1, 21):
            move((start[0] + (end[0] - start[0]) * step // 20,
                  start[1] + (end[1] - start[1]) * step // 20))
            time.sleep(0.03)
        time.sleep(0.5)
        return during() if during else None
    finally:
        button(1, False)
        time.sleep(0.8)


def wait_for(cond, timeout=8, step=0.05):
    end = time.monotonic() + timeout
    while True:
        value = cond()
        if value or time.monotonic() > end:
            return value
        time.sleep(step)


def cardinal(window, name):
    prop = window.get_full_property(d.intern_atom(name), X.AnyPropertyType)
    return int(prop.value[0]) if prop is not None else None


def current_workspace():
    return cardinal(root, "_NET_CURRENT_DESKTOP")


def workspace_count():
    return cardinal(root, "_NET_NUMBER_OF_DESKTOPS")


def names():
    prop = root.get_full_property(NAMES, UTF8)
    if prop is None:
        return []
    value = prop.value if isinstance(prop.value, bytes) else prop.value.encode()
    return [n.decode() for n in value.split(b"\0")][:WORKSPACES]


def set_names(new):
    root.change_property(NAMES, UTF8, 8, b"".join(n.encode() + b"\0" for n in new))
    d.sync()


def default_name(number):
    return f"Workspace {number + 1}"


def panel_windows():
    """Ids of all viewable windows belonging to the panel, whatever their depth."""
    found = set()

    def walk(window):
        try:
            cls = window.get_wm_class()
            if cls and "xfce4-panel" in cls[0].lower() \
                    and window.get_attributes().map_state == X.IsViewable \
                    and window.get_geometry().width > 10:
                found.add(window.id)
            for child in window.query_tree().children:
                walk(child)
        except Exception:
            pass    # windows may vanish while we look

    walk(root)
    return found


def quiet_windows():
    """Park the pointer away from the panel and return the windows left showing."""
    move(AWAY)
    time.sleep(0.8)
    return panel_windows()


def new_windows(before, timeout=3):
    return wait_for(lambda: panel_windows() - before, timeout) or set()


def open_rename(number):
    before = quiet_windows()
    move(cell(number))
    time.sleep(1.0)     # let any hover popup appear first
    hovering = panel_windows()
    click(cell(number), 2)
    opened = wait_for(lambda: panel_windows() - hovering - before, 3)
    assert opened, f"no rename box after middle click on cell {number}"
    wanted = f"Name of workspace {number + 1}"
    assert wait_for(lambda: wanted in [title(w) for w in opened], 2), \
        f"rename box titled {[title(w) for w in opened]}"
    time.sleep(0.4)
    return before


def type_name(text):
    key("a", ctrl=True)
    for character in text:
        key("space" if character == " " else character)
    if not text:
        key("BackSpace")


def switch_to(number):
    run("wmctrl", "-s", str(number))
    assert wait_for(lambda: current_workspace() == number), f"could not switch to {number}"


def reset(options=ENABLED):
    key("Escape")
    switch_to(0)
    set_names([default_name(i) for i in range(WORKSPACES)])
    if "/plugins/plugin-1/workspace-names" in xfconf("-l").split():
        xfconf("-p", "/plugins/plugin-1/workspace-names", "-r")
    use(options)
    quiet_windows()


class TestWindow:
    """An xterm covering most of the first workspace."""

    def __enter__(self):
        switch_to(0)
        self.process = subprocess.Popen(["xterm", "-title", "pager-test", "-e", "sleep", "600"],
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.id = wait_for(lambda: [line.split()[0] for line in run("wmctrl", "-l").splitlines()
                                    if line.endswith(" pager-test")])[0]
        time.sleep(0.5)
        run("wmctrl", "-i", "-r", self.id, "-e", f"0,0,80,{SCREEN_W},{SCREEN_H - 120}")
        time.sleep(1.0)
        return self

    def workspace(self):
        return cardinal(d.create_resource_object("window", int(self.id, 16)), "_NET_WM_DESKTOP")

    def __exit__(self, *exc):
        self.process.kill()
        self.process.wait()


# --- tests ---------------------------------------------------------------

def test_switcher_setup():
    assert wait_for(lambda: panel_windows(), 30), "no panel window"

    def request():      # repeated: the window manager may not be listening yet
        run("wmctrl", "-n", str(WORKSPACES))
        return wait_for(lambda: workspace_count() == WORKSPACES, 1)

    assert wait_for(request, 20), f"{workspace_count()} workspaces, wanted {WORKSPACES}"
    time.sleep(3)       # the switcher restores saved names shortly after starting
    shot("00-start")


def popup_text(number, wait=1.5):
    """Hover a cell and return the instant popup's text, or None."""
    before = quiet_windows()
    move(cell(number))
    popup = new_windows(before, wait)
    return title(popup.pop()) if popup else None


def test_defaults_are_stock():
    assert all(option(name) is None for name in STOCK), "settings present before anything was changed"
    switch_to(0)
    before = quiet_windows()
    move(cell(2))
    time.sleep(0.25)
    assert not panel_windows() - before, "popup appeared at once, stock has a delayed tooltip"
    assert new_windows(before, 3), "stock tooltip never appeared"
    shot("01-stock-tooltip")

    before = quiet_windows()
    click(cell(3), 2)
    time.sleep(1.5)
    opened = [title(w) for w in panel_windows() - before]
    assert not any(t.startswith("Name of workspace") for t in opened), "middle click opened a rename box"

    with TestWindow() as window:
        drag(cell(0), cell(2))
        assert wait_for(lambda: window.workspace() == 2, 3), "dragging inside the switcher did not work"
    switch_to(0)
    click(cell(5))
    assert wait_for(lambda: current_workspace() == 5, 3), "left click did not switch"


def test_left_click_switches_to_every_cell():
    reset()
    for number in list(range(1, WORKSPACES)) + [0]:
        click(cell(number))
        assert wait_for(lambda: current_workspace() == number, 3), \
            f"clicking cell {number} left workspace {current_workspace()} current"
    assert names() == [default_name(i) for i in range(WORKSPACES)], "clicking changed names"


def test_hover_shows_name_at_once():
    reset()
    before = quiet_windows()
    started = time.monotonic()
    move(cell(2))
    popup = new_windows(before)
    elapsed = time.monotonic() - started
    time.sleep(0.3)
    shot("10-hover")
    assert popup, "no popup on hover"
    assert elapsed < 0.4, f"popup took {elapsed:.2f} s"
    move(AWAY)
    assert wait_for(lambda: not panel_windows() - before, 3), "popup stayed after leaving"


def test_middle_click_renames():
    reset()
    open_rename(3)
    shot("20-rename-box")
    assert current_workspace() == 0, "middle click switched workspace"
    type_name("Media")
    key("Return")
    assert wait_for(lambda: names()[3] == "Media", 3), f"name not set: {names()}"
    assert names()[2] == default_name(2) and names()[4] == default_name(4), "neighbours changed"
    assert "Media" in xfconf("-p", "/plugins/plugin-1/workspace-names").split("\n"), "name not saved"
    move(cell(3))
    time.sleep(0.5)
    shot("21-renamed-hover")


def test_escape_cancels_rename():
    reset()
    before = open_rename(1)
    type_name("Discarded")
    key("Escape")
    assert wait_for(lambda: not panel_windows() - before, 3), "rename box stayed open"
    assert names()[1] == default_name(1), f"cancel still renamed: {names()[1]}"


def test_empty_name_restores_default():
    reset()
    for text in ("Phone", ""):
        open_rename(1)
        type_name(text)
        key("Return")
        time.sleep(0.8)
    assert names()[1] == default_name(1), f"expected default, got {names()[1]!r}"


def test_names_survive_panel_restart():
    reset()
    open_rename(5)
    type_name("Money")
    key("Return")
    assert wait_for(lambda: names()[5] == "Money", 3)
    set_names([default_name(i) for i in range(WORKSPACES)])     # as after a new X session
    session("xfce4-panel", "-r")
    assert wait_for(lambda: names()[5] == "Money", 20), f"name not restored: {names()}"
    time.sleep(2)


def test_unnamed_popup_choices():
    for choice, expected in ((0, "Workspace 3"), (1, "3"), (2, None)):
        reset(dict(ENABLED, **{"unnamed-popup": choice}))
        text = popup_text(2)
        shot(f"11-unnamed-{choice}")
        assert text == expected, f"choice {choice}: popup {text!r}, expected {expected!r}"
        set_names([default_name(0), default_name(1), "Bible"] + [default_name(i) for i in range(3, WORKSPACES)])
        time.sleep(0.5)
        assert popup_text(2) == "Bible", f"choice {choice}: a named workspace lost its popup"


def test_saved_names_wait_for_renaming():
    reset()
    open_rename(4)
    type_name("Prius")
    key("Return")
    assert wait_for(lambda: names()[4] == "Prius", 3)
    configure(rename_gesture=0)
    set_names([default_name(i) for i in range(WORKSPACES)])
    session("xfce4-panel", "-r")
    time.sleep(8)
    assert names()[4] == default_name(4), f"saved name restored although renaming is off: {names()[4]}"
    configure(rename_gesture=1)
    assert wait_for(lambda: names()[4] == "Prius", 10), "saved name not restored on turning renaming on"


def widgets():
    return json.loads(session("/usr/bin/python3", "-I", WIDGETS))


def open_properties():
    click(cell(0), 3)
    time.sleep(1.0)
    key("p")        # mnemonic of "Properties" in the plugin's menu
    found = wait_for(widgets, 10, 0.5)
    assert found, "properties dialog did not open"
    time.sleep(0.5)
    return widgets()


def press(label):
    control = widgets()[label]
    assert control["showing"] and control["sensitive"], f"{label!r} cannot be used: {control}"
    click(control["centre"])
    time.sleep(0.8)


def choose(label, *keys):
    """Move the selection of a drop-down list; it opens on the current entry."""
    press(label)
    for name in keys:
        key(name)
    key("Return")
    time.sleep(0.8)


def test_properties_dialog():
    reset(STOCK)
    try:
        shown = open_properties()
        shot("50-dialog-defaults")
        assert shown[RENAME]["sensitive"] and not shown[INSTANT]["checked"], shown
        assert shown[DRAGGING]["checked"], shown
        assert not shown[UNNAMED]["sensitive"], "choice usable without the instant popup"

        for choice in (1, 2, 3):
            choose(RENAME, "Down")
            assert wait_for(lambda: option("rename-gesture") == choice, 3), option("rename-gesture")
        choose(RENAME, "Up", "Up")
        assert wait_for(lambda: option("rename-gesture") == 1, 3), option("rename-gesture")
        press(INSTANT)
        press(DRAGGING)
        assert [option(n) for n in ("instant-names", "window-dragging")] == [True, False]
        assert widgets()[UNNAMED]["sensitive"], "choice still unusable"

        choose(UNNAMED, "Down")
        assert wait_for(lambda: option("unnamed-popup") == 1, 3), option("unnamed-popup")
        assert not shown[MOVING]["checked"], shown
        press(MOVING)
        assert wait_for(lambda: option("move-workspaces") is True, 3), option("move-workspaces")
        press(MOVING)
        assert wait_for(lambda: option("move-workspaces") is False, 3), option("move-workspaces")
        shot("51-dialog-changed")

        press("Close")
        assert wait_for(lambda: widgets() is None, 5), "dialog did not close"
        assert popup_text(2) == "3", "settings did not take effect"
        open_rename(1)
        key("Escape")

        session("xfce4-panel", "-r")
        time.sleep(5)
        shown = open_properties()
        assert shown[INSTANT]["checked"] and not shown[DRAGGING]["checked"] and option("rename-gesture") == 1, \
            f"settings lost on restart: {shown}"
        choose(RENAME, "Up")
        press(INSTANT)
        press(DRAGGING)
        assert [option(n) for n in ("rename-gesture", "instant-names", "window-dragging")] == [0, False, True]
    finally:
        if widgets():
            press("Close")


def test_buttons_view_settings():
    reset(STOCK)
    configure(miniature_view=False)
    try:
        time.sleep(2)
        click((20, 10), 3)
        time.sleep(1.0)
        key("p")
        assert wait_for(widgets, 10, 0.5), "properties dialog did not open"
        shown = widgets()
        shot("52-dialog-buttons-view")
        for label in (RENAME, INSTANT, DRAGGING, MOVING):
            assert label not in shown or not shown[label]["showing"], f"{label!r} shown in buttons view"
        # the choice for unnamed workspaces applies to button labels as well
        assert shown[UNNAMED]["showing"] and shown[UNNAMED]["sensitive"], shown[UNNAMED]
        choose(UNNAMED, "Down")
        assert wait_for(lambda: option("unnamed-popup") == 1, 3), option("unnamed-popup")
        time.sleep(1)
        shot("53-buttons-number-only")
        labels = json.loads(session("/usr/bin/python3", "-I", WIDGETS, "buttons"))
        assert labels == [str(i + 1) for i in range(WORKSPACES)], labels
        press("Close")
    finally:
        configure(miniature_view=True)
        time.sleep(2)


def test_dragging_inside_switcher_does_nothing():
    reset()
    with TestWindow() as window:
        shot("30-before-drag")
        drag(cell(0), cell(2))
        shot("31-after-drag")
        assert window.workspace() == 0, f"window moved to workspace {window.workspace()}"


def test_taskbar_drag_moves_window():
    reset()
    with TestWindow() as window:
        before = quiet_windows()
        task = (int(COLUMNS * CELL_W) + 60, PANEL_SIZE // 2)

        def during():
            shot("40-taskbar-drag")
            return panel_windows() - before

        popup = drag(task, cell(2), during=during)
        assert wait_for(lambda: window.workspace() == 2, 3), \
            f"window is on workspace {window.workspace()}, expected 2"
        assert popup, "no name popup while dragging from the taskbar"


def test_panel_still_running_and_log_clean():
    session("true")     # fails unless this session still has a panel
    log = open(SESSION_LOG, errors="replace").read()
    for bad in ("has been removed from the configuration", "Segmentation fault", "core dumped",
                "pager-CRITICAL"):
        assert bad not in log, f"session log contains {bad!r}"


def main():
    tests = sorted((f for n, f in globals().items() if n.startswith("test_")),
                   key=lambda f: f.__code__.co_firstlineno)
    only = sys.argv[1:]
    if only:
        tests = [f for f in tests if f is tests[0] or any(o in f.__name__ for o in only)]
    failed = 0
    for test in tests:
        try:
            test()
            print(f"PASS  {test.__name__}")
        except Exception as e:
            failed += 1
            print(f"FAIL  {test.__name__}: {e}")
            if not isinstance(e, AssertionError):
                traceback.print_exc()
            try:
                shot("fail-" + test.__name__)
            except Exception:
                pass
        sys.stdout.flush()
    print(f"\n{len(tests) - failed}/{len(tests)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
