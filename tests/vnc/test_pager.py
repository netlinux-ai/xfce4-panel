#!/usr/bin/env python3
"""GUI tests for the workspace switcher (see run.sh).

Input is injected with XTEST; xdotool is not used because it crashes on
TightVNC, which has no XKB.

Environment: DISPLAY (the test desktop), VNC_PANEL (path to vnc-panel.sh),
SESSION_LOG (panel log), ARTIFACTS (where screenshots are written).

The layout comes from xfce4-panel-pager.xml: a 40 px panel at the top of the
screen with the switcher at its left end, two rows of four workspaces.
"""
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


# --- helpers -------------------------------------------------------------

def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=20).stdout.strip()


def session(*args):
    return run(VNC_PANEL, "exec", *args)


def xfconf(*args):
    return session("xfconf-query", "-c", "xfce4-panel", *args)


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


def reset():
    key("Escape")
    switch_to(0)
    set_names([default_name(i) for i in range(WORKSPACES)])
    if "/plugins/plugin-1/workspace-names" in xfconf("-l").split():
        xfconf("-p", "/plugins/plugin-1/workspace-names", "-r")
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
    assert subprocess.run(["pgrep", "-u", str(os.getuid()), "-x", "xfce4-panel"],
                          capture_output=True).returncode == 0, "xfce4-panel is not running"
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
