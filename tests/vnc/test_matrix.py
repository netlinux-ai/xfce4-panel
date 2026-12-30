#!/usr/bin/env python3
"""The workspace switcher's settings in combination (see run.sh).

Three groups:
  combo   every combination of the four settings, each probed the same way
  layout  rows, panel position and workspace count, checking every cell
  other   the switcher's older settings and live changes, with the additions on

A case collects all its failures before reporting, so a broken interaction
shows as a pattern across the matrix. Arguments select cases by substring.
"""
import itertools
import json
import os
import sys
import time
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # run with -I
import test_pager as pager                                          # noqa: E402
from test_pager import (ENABLED, SCREEN_H, SCREEN_W, X, button, click, configure,  # noqa: E402
                        current_workspace, d, default_name, key, move, names, new_windows,
                        panel_windows, quiet_windows, session, set_names, shot, switch_to,
                        title, wait_for, xfconf)

RATIO = SCREEN_W / SCREEN_H
UNNAMED = {0: "name", 1: "number", 2: "nothing"}
GESTURE = {0: "off", 1: "middle", 2: "double", 3: "right"}


class Layout:
    """Where the cells of a switcher at the start of the panel are."""

    def __init__(self, rows=2, edge="top", workspaces=8, size=40):
        self.rows, self.edge, self.workspaces, self.size = rows, edge, workspaces, size
        self.per_row = (workspaces + rows - 1) // rows
        if edge == "left":      # vertical panel: "rows" are columns
            self.columns, self.lines = rows, self.per_row
            self.width, self.height = size, size / rows / RATIO * self.per_row
            self.x, self.y = 0, 0
        else:
            self.columns, self.lines = self.per_row, rows
            self.width, self.height = size / rows * RATIO * self.per_row, size
            self.x, self.y = 0, 0 if edge == "top" else SCREEN_H - size

    def cell(self, number):
        if self.edge == "left":
            column, line = divmod(number, self.per_row)
        else:
            line, column = divmod(number, self.per_row)
        return (int(self.x + (column + 0.5) * self.width / self.columns),
                int(self.y + (line + 0.5) * self.height / self.lines))

    def apply(self):
        mode, position = {"top": (0, "p=6;x=0;y=0"), "bottom": (0, "p=8;x=0;y=0"),
                          "left": (1, "p=6;x=0;y=0")}[self.edge]
        xfconf("-p", "/panels/panel-1/mode", "-n", "-t", "uint", "-s", str(mode))
        xfconf("-p", "/panels/panel-1/mode", "-s", str(mode))
        xfconf("-p", "/panels/panel-1/position", "-s", position)
        configure(rows=self.rows)

        def request():
            pager.run("wmctrl", "-n", str(self.workspaces))
            return wait_for(lambda: pager.workspace_count() == self.workspaces, 1)

        assert wait_for(request, 20), "could not set the workspace count"
        time.sleep(2.5)     # the panel moves and the switcher is rebuilt


STANDARD = Layout()


class Checks:
    def __init__(self):
        self.failures = []

    def __call__(self, condition, message):
        if not condition:
            self.failures.append(message)


def all_default(layout):
    return [default_name(i) for i in range(layout.workspaces)]


def clean(options, layout=STANDARD, named=None):
    """A known state: no saved names, the given settings, workspace 0 current."""
    key("Escape")
    switch_to(0)
    if "/plugins/plugin-1/workspace-names" in xfconf("-l").split():
        xfconf("-p", "/plugins/plugin-1/workspace-names", "-r")
    pager.use(options)
    wanted = all_default(layout)
    for number, name in (named or {}).items():
        wanted[number] = name
    time.sleep(2.5 if options["rename-gesture"] else 0.3)     # let any name restore happen first
    set_names(wanted)
    quiet_windows()


def box_titles(before):
    return [t for t in map(title, panel_windows() - before) if t.startswith("Name of workspace")]


def popup_geometry(window_id):
    window = d.create_resource_object("window", window_id)
    geometry = window.get_geometry()
    origin = d.screen().root.translate_coords(window, 0, 0)
    return origin.x, origin.y, geometry.width, geometry.height


def hover(point, wait=1.5):
    """Hover a point; return (window id or None) of what popped up."""
    before = quiet_windows()
    move(point)
    popup = new_windows(before, wait)
    return popup.pop() if popup else None


# --- every combination of the additions ----------------------------------

def check_left_click(check, options, expected):
    click(STANDARD.cell(5))
    check(wait_for(lambda: current_workspace() == 5, 3), f"left click: on {current_workspace()}, not 5")
    switch_to(0)


def check_hover(check, options, expected):
    for number, text in ((1, {0: "Workspace 2", 1: "2", 2: None}[options["unnamed-popup"]]), (2, "Bible")):
        before = quiet_windows()
        move(STANDARD.cell(number))
        time.sleep(0.2)
        early = panel_windows() - before
        if options["instant-names"]:
            found = [title(w) for w in early]
            check(found == ([] if text is None else [text]),
                  f"hover cell {number}: popup {found}, expected {text!r}")
        else:
            check(not early, f"hover cell {number}: popup without delay although instant names are off")
            check(new_windows(before, 3), f"hover cell {number}: no delayed tooltip")


def gesture(number, name, layout=None):
    """Perform one of the clicks on a cell."""
    point = (layout or STANDARD).cell(number)
    if name == "middle":
        click(point, 2)
    elif name == "right":
        click(point, 3)
    elif name == "double":
        move(point)
        time.sleep(0.5)     # not to be taken together with an earlier click
        for _ in range(2):
            button(1, True)
            button(1, False)
            time.sleep(0.08)
    elif name == "ctrl+right":
        control = d.keysym_to_keycode(pager.XK.XK_Control_L)
        pager.fake(X.KeyPress, control)
        click(point, 3)
        time.sleep(0.2)
        pager.fake(X.KeyRelease, control)
    time.sleep(1.2)         # long enough for a box which loses focus to vanish


def check_gestures(check, options, expected):
    chosen = GESTURE[options["rename-gesture"]]
    for name in ("middle", "double", "right", "ctrl+right"):
        switch_to(0)
        set_names([default_name(0), default_name(1), "Bible"] + [default_name(i) for i in range(3, 8)])
        before = quiet_windows()
        gesture(3, name)
        boxes = box_titles(before)
        others = len(panel_windows() - before) - len(boxes)
        # a double click starts with a click, which switches as usual
        current = 3 if name == "double" else 0
        check(current_workspace() == current, f"{name} click: on {current_workspace()}, not {current}")
        if name == chosen:
            check(boxes == ["Name of workspace 4"], f"{name} click: rename boxes {boxes}")
            if boxes:
                pager.type_name("Media")
                key("Return")
                check(wait_for(lambda: names()[3] == "Media", 3), f"{name} click: typed name not applied")
                check(wait_for(lambda: not box_titles(before), 3), f"{name} click: box stayed after Return")
        else:
            check(not boxes, f"{name} click: rename box, gesture is {chosen}")
        if name == "ctrl+right" or (name == "right" and chosen != "right"):
            check(others > 0, f"{name} click: no panel menu")
        elif name == "right":
            check(others == 0, "right click: panel menu as well as the rename box")
        key("Escape")
        check(wait_for(lambda: not panel_windows() - before, 3), f"{name} click: something stayed open")
    switch_to(0)


def check_drags(check, options, expected):
    with pager.TestWindow() as window:
        pager.drag(STANDARD.cell(0), STANDARD.cell(6))
        moved = window.workspace()
        if options["window-dragging"]:
            check(moved == 6, f"drag in switcher: window on {moved}, not 6")
        else:
            check(moved == 0, f"drag in switcher: window moved to {moved} although dragging is off")
        pager.run("wmctrl", "-i", "-r", window.id, "-t", "0")
        switch_to(0)
        time.sleep(0.5)

        if options["rename-gesture"] == 2:
            gesture(0, "double")
            key("Escape")
            for number in (1, 6, 3):
                move(STANDARD.cell(number))
                time.sleep(0.2)
            click(pager.AWAY)
            time.sleep(0.5)
            check(window.workspace() == 0, f"after a double click the window followed to {window.workspace()}")
            switch_to(0)

        before = quiet_windows()
        task = (int(STANDARD.width) + 60, STANDARD.size // 2)
        seen = pager.drag(task, STANDARD.cell(2),
                          during=lambda: [title(w) for w in panel_windows() - before])
        check(wait_for(lambda: window.workspace() == 2, 3),
              f"drag from taskbar: window on {window.workspace()}, not 2")
        if options["instant-names"]:
            check("Bible" in seen, f"drag from taskbar: popup {seen}, expected 'Bible'")
        else:
            check("Bible" not in seen, "drag from taskbar: instant popup although it is off")


def combo_case(options, expected):
    def case(check):
        clean(options, named={2: "Bible"})
        for probe in (check_left_click, check_hover, check_gestures, check_drags):
            probe(check, options, expected)

    return case


def combo_cases():
    expected = {}
    for rename, instant, dragging, unnamed in itertools.product(
            GESTURE, (False, True), (True, False), UNNAMED):
        options = {"rename-gesture": rename, "instant-names": instant,
                   "window-dragging": dragging, "unnamed-popup": unnamed}
        label = "combo rename=%s instant=%d drag=%d unnamed=%s" % (GESTURE[rename], instant, dragging,
                                                                   UNNAMED[unnamed])
        yield label, combo_case(options, expected)


# --- layouts -------------------------------------------------------------

def layout_case(layout):
    def case(check):
        layout.apply()
        options = dict(ENABLED, **{"unnamed-popup": 1})
        clean(options, layout)
        for number in list(range(1, layout.workspaces)) + [0]:
            click(layout.cell(number))
            check(wait_for(lambda: current_workspace() == number, 3),
                  f"click cell {number}: on {current_workspace()}")

        worst = None
        for number in range(layout.workspaces):
            point = layout.cell(number)
            popup = hover(point)
            text = title(popup) if popup else None
            check(text == str(number + 1), f"hover cell {number}: popup {text!r}")
            if popup:
                x, y, w, h = popup_geometry(popup)
                on_screen = x >= 0 and y >= 0 and x + w <= SCREEN_W and y + h <= SCREEN_H
                overlaps = (x < layout.x + layout.width and layout.x < x + w
                            and y < layout.y + layout.height and layout.y < y + h)
                gap = max(x - point[0], point[0] - (x + w), 0) + max(y - point[1], point[1] - (y + h), 0)
                if not on_screen or overlaps or gap > layout.size + 20:
                    worst = f"popup for cell {number} at {x},{y} {w}x{h}, pointer {point}: " \
                            f"{'off screen' if not on_screen else 'covers the switcher' if overlaps else 'far away'}"
        check(worst is None, worst)

        number = layout.workspaces - 2
        for choice in (1, 2, 3):
            configure(rename_gesture=choice)
            switch_to(0)
            before = quiet_windows()
            gesture(number, GESTURE[choice], layout)
            boxes = box_titles(before)
            check(boxes == [f"Name of workspace {number + 1}"], f"{GESTURE[choice]} click cell {number}: {boxes}")
            if boxes:
                wanted = f"Money{choice}"
                pager.type_name(wanted)
                key("Return")
                check(wait_for(lambda: wanted in all_names(), 3), f"{GESTURE[choice]} click: rename not applied")
            key("Escape")
        shot("layout-%s-%drows-%d" % (layout.edge, layout.rows, layout.workspaces))

    return case


def all_names():
    prop = d.screen().root.get_full_property(pager.NAMES, pager.UTF8)
    value = prop.value if isinstance(prop.value, bytes) else prop.value.encode()
    return [n.decode() for n in value.split(b"\0")]


def layout_cases():
    for edge, rows in itertools.product(("top", "bottom", "left"), (1, 2, 4)):
        if edge == "left" and rows == 4:
            continue    # 10 px wide cells, 6 px high: too small to aim at
        yield f"layout {edge} panel, {rows} rows", layout_case(Layout(rows, edge))
    yield "layout top panel, 40 workspaces in 2 rows", layout_case(Layout(2, "top", 40))


# --- older settings and live changes -------------------------------------

def scroll(point, direction):
    move(point)
    time.sleep(0.2)
    button(direction, True)
    button(direction, False)
    time.sleep(0.8)


def scrolling_case(scrolling, wrap):
    def case(check):
        STANDARD.apply()
        clean(ENABLED)
        configure(workspace_scrolling=scrolling, wrap_workspaces=wrap)
        try:
            scroll(STANDARD.cell(1), 5)
            check(current_workspace() == (1 if scrolling else 0), f"wheel down: on {current_workspace()}")
            switch_to(0)
            scroll(STANDARD.cell(1), 4)
            wanted = STANDARD.workspaces - 1 if scrolling and wrap else 0
            check(current_workspace() == wanted, f"wheel up from first: on {current_workspace()}, not {wanted}")
        finally:
            configure(workspace_scrolling=True, wrap_workspaces=False)

    return case


def buttons_view_case(check):
    STANDARD.apply()
    clean(ENABLED)
    try:
        for numbering in (False, True):
            configure(miniature_view=False, numbering=numbering)
            time.sleep(2)
            before = quiet_windows()
            click((20, 10), 2)
            time.sleep(1.0)
            check(not box_titles(before), "buttons view: middle click opened a rename box")
            check("Workspace 1" not in [title(w) for w in panel_windows() - before],
                  "buttons view: instant popup")
            shot(f"buttons-numbering-{int(numbering)}")
    finally:
        configure(miniature_view=True, numbering=False)
        time.sleep(2)
    switch_to(0)
    popup = hover(STANDARD.cell(1))
    check(popup and title(popup) == "Workspace 2", "back in miniature view: no instant popup")
    before = quiet_windows()
    click(STANDARD.cell(1), 2)
    time.sleep(1.0)
    check(box_titles(before), "back in miniature view: middle click does not rename")
    key("Escape")


def button_labels():
    return json.loads(session("/usr/bin/python3", "-I", pager.WIDGETS, "buttons"))


def button_label_case(unnamed, numbering):
    def case(check):
        STANDARD.apply()
        clean(dict(pager.STOCK, **{"unnamed-popup": unnamed}))
        configure(miniature_view=False, numbering=numbering)
        try:
            # one named, one with openbox's stand-in, one blank, the rest default
            set_names(["Workspace 1", "Workspace 2", "Bible", "desktop 4", ""]
                      + [default_name(i) for i in range(5, 8)])

            def expected(number, name):
                stand_in = name in ("", default_name(number - 1), f"desktop {number}")
                if stand_in and unnamed == 1:
                    return str(number)
                if stand_in and unnamed == 2:
                    return str(number) if numbering else ""
                name = name or default_name(number - 1)
                return f"{number} - {name}" if numbering else name

            def wanted():
                return [expected(i + 1, name) for i, name in enumerate(all_names()[:8])]

            time.sleep(2)
            check(wait_for(lambda: button_labels() == wanted(), 5, 0.5), f"labels {button_labels()}, not {wanted()}")
            shot(f"buttons-unnamed-{unnamed}-numbering-{int(numbering)}")
            # the choice applies at once, without switching views
            configure(unnamed_popup=(unnamed + 1) % 3)
            unnamed_after = (unnamed + 1) % 3
            time.sleep(1.5)
            label = button_labels()[1]
            bare = "2 - Workspace 2" if numbering else "Workspace 2"
            after = {0: bare, 1: "2", 2: "2" if numbering else ""}[unnamed_after]
            check(label == after, f"after changing the choice: {label!r}, not {after!r}")
        finally:
            configure(miniature_view=True, numbering=False)
            time.sleep(2)

    return case


def rename_off_with_box_open(check):
    STANDARD.apply()
    clean(ENABLED)
    before = quiet_windows()
    click(STANDARD.cell(1), 2)
    time.sleep(1.0)
    check(box_titles(before), "no rename box")
    configure(rename_gesture=0)
    check(wait_for(lambda: not box_titles(before), 3), "box stayed open after renaming was turned off")


def instant_off_with_popup_showing(check):
    STANDARD.apply()
    clean(ENABLED)
    before = quiet_windows()
    move(STANDARD.cell(1))
    check(new_windows(before), "no instant popup")
    configure(instant_names=False)
    check(wait_for(lambda: "Workspace 2" not in [title(w) for w in panel_windows() - before], 3),
          "popup stayed after instant names were turned off")


def quick_clicks_on_two_cells(check):
    """Close enough together and in time for GTK to call it a double click."""
    STANDARD.apply()
    clean(dict(ENABLED, **{"rename-gesture": 2}))
    edge = int(STANDARD.width / STANDARD.columns)      # between cells 0 and 1
    before = quiet_windows()
    for x in (edge - 2, edge + 2):
        move((x, 8))
        button(1, True)
        button(1, False)
        time.sleep(0.05)
    time.sleep(1.2)
    check(not box_titles(before), "clicks on two different cells opened a rename box")
    check(current_workspace() == 1, f"second click ignored: on {current_workspace()}")


def double_click_on_the_current_workspace(check):
    STANDARD.apply()
    for dragging in (True, False):
        clean(dict(ENABLED, **{"rename-gesture": 2, "window-dragging": dragging}))
        before = quiet_windows()
        gesture(0, "double")
        check(box_titles(before) == ["Name of workspace 1"], f"drag={int(dragging)}: {box_titles(before)}")
        key("Escape")


def first_release_switch_is_carried_over(check):
    STANDARD.apply()
    clean(pager.STOCK)
    if "/plugins/plugin-1/rename-gesture" in xfconf("-l").split():
        xfconf("-p", "/plugins/plugin-1/rename-gesture", "-r")
    configure(rename_enabled=True)
    session("xfce4-panel", "-r")
    time.sleep(6)
    check(pager.option("rename-gesture") == 1, f"rename-gesture is {pager.option('rename-gesture')}")
    check(pager.option("rename-enabled") is None, "old setting left behind")
    before = quiet_windows()
    click(STANDARD.cell(2), 2)
    time.sleep(1.0)
    check(box_titles(before), "middle click does not rename after carrying over")
    key("Escape")


def other_cases():
    for unnamed, numbering in itertools.product(UNNAMED, (False, True)):
        yield (f"other buttons view labels unnamed={UNNAMED[unnamed]} numbering={int(numbering)}",
               button_label_case(unnamed, numbering))
    for scrolling, wrap in itertools.product((True, False), repeat=2):
        yield f"other scrolling={int(scrolling)} wrap={int(wrap)}", scrolling_case(scrolling, wrap)
    yield "other quick clicks on two cells", quick_clicks_on_two_cells
    yield "other double click on the current workspace", double_click_on_the_current_workspace
    yield "other first release's switch is carried over", first_release_switch_is_carried_over
    yield "other buttons view and back", buttons_view_case
    yield "other renaming turned off with the box open", rename_off_with_box_open
    yield "other instant names turned off with the popup showing", instant_off_with_popup_showing


# -------------------------------------------------------------------------

def main(cases=None):
    pager.test_switcher_setup()
    if cases is None:
        cases = itertools.chain(combo_cases(), other_cases(), layout_cases())
    cases = list(cases)
    if sys.argv[1:]:
        cases = [(label, case) for label, case in cases if any(o in label for o in sys.argv[1:])]
    failed = 0
    for label, case in cases:
        check = Checks()
        try:
            case(check)
        except Exception as e:
            check.failures.append(f"{type(e).__name__}: {e}")
            traceback.print_exc()
        if check.failures:
            failed += 1
            print(f"FAIL  {label}")
            for failure in check.failures[:8]:
                print(f"        {failure}")
            try:
                shot("fail-" + label.replace(" ", "-").replace(",", ""))
            except Exception:
                pass
            key("Escape")
        else:
            print(f"PASS  {label}")
        sys.stdout.flush()

    try:
        pager.test_panel_still_running_and_log_clean()
    except AssertionError as e:
        failed += 1
        print(f"FAIL  panel health: {e}")
    print(f"\n{len(cases) - failed}/{len(cases)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
