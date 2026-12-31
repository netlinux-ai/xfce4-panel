#!/usr/bin/env python3
"""What the switcher does while in use, beyond its settings (see run.sh).

  buttons    the buttons view: clicking, following the current workspace,
             workspaces and rows changing, a vertical panel, scrolling
  miniature  the rename box losing focus, workspaces disappearing, the panel
             restarting with things open, the workspace settings button
  move       Ctrl+dragging a workspace's windows and name to another

Arguments select cases by substring.
"""
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # run with -I
import test_matrix as matrix                                        # noqa: E402
import test_pager as pager                                          # noqa: E402
from Xlib.protocol import event                                  # noqa: E402
from test_matrix import STANDARD, Layout, all_names, box_titles, clean, scroll  # noqa: E402
from test_pager import (ENABLED, X, click, configure, current_workspace, default_name,  # noqa: E402
                        key, move, new_windows, panel_windows, quiet_windows, session,
                        set_names, shot, switch_to, wait_for, xfconf)


def states():
    """[label, pressed, x, y] of the buttons view's buttons, in reading order."""
    return json.loads(session("/usr/bin/python3", "-I", pager.WIDGETS, "button-states"))


def number_of(label):
    """The workspace (counted from 0) of a button labelled with numbering on."""
    return int(label.split()[0]) - 1


def pressed():
    return [number_of(label) for label, down, _, _ in states() if down]


def set_count(count):
    def request():
        pager.run("wmctrl", "-n", str(count))
        return wait_for(lambda: pager.workspace_count() == count, 1)

    assert wait_for(request, 20), f"could not set {count} workspaces"
    time.sleep(1.5)


def buttons_case(body, rows=2, edge="top"):
    """Run body in the buttons view, numbered so each button can be told apart."""
    def case(check):
        layout = Layout(rows, edge)
        layout.apply()
        clean(ENABLED, layout)
        configure(miniature_view=False, numbering=True)
        try:
            assert wait_for(lambda: len(states()) == 8, 10, 0.5), f"{len(states())} buttons"
            body(check)
        finally:
            configure(miniature_view=True, numbering=False)
            set_count(8)
            STANDARD.apply()

    return case


def click_every_button(check):
    buttons = states()
    order = [number_of(b[0]) for b in buttons]
    check(sorted(order) == list(range(8)), f"buttons are for workspaces {order}")
    for label, _, x, y in buttons[1:] + buttons[:1]:
        number = number_of(label)
        click((x, y))
        check(wait_for(lambda: current_workspace() == number, 3),
              f"button {label!r}: on {current_workspace()}")
        check(wait_for(lambda: pressed() == [number], 3, 0.3), f"button {label!r}: pressed {pressed()}")


def click_the_current_button(check):
    _, down, x, y = states()[0]
    check(down, "the current workspace's button is not pressed")
    click((x, y))
    time.sleep(0.8)
    check(current_workspace() == 0, f"on {current_workspace()}")
    check(pressed() == [0], f"clicking the current button released it: {pressed()}")


def follows_other_switches(check):
    for number in (5, 2, 0):
        switch_to(number)
        check(wait_for(lambda: pressed() == [number], 5, 0.3), f"on {number}, pressed {pressed()}")


def follows_the_workspace_count(check):
    for count in (10, 4, 8):
        set_count(count)
        check(wait_for(lambda: sorted(number_of(b[0]) for b in states()) == list(range(count)), 5, 0.5),
              f"{count} workspaces, buttons {[b[0] for b in states()]}")
    shot("buttons-count")


def follows_the_rows(check):
    try:
        for rows in (1, 4, 2):
            configure(rows=rows)

            def lines():
                return len({y for _, _, _, y in states()})

            check(wait_for(lambda: lines() == rows, 5, 0.5), f"rows={rows}: {lines()} lines of buttons")
            check(len(states()) == 8, f"rows={rows}: {len(states())} buttons")
    finally:
        configure(rows=2)


def follows_names(check):
    set_names([default_name(0), "Phone"] + [default_name(i) for i in range(2, 8)])
    check(wait_for(lambda: states()[1][0] == "2 - Phone", 5, 0.5), f"label {states()[1][0]!r}")
    set_names([default_name(i) for i in range(8)])
    check(wait_for(lambda: states()[1][0] == "2 - Workspace 2", 5, 0.5), f"label {states()[1][0]!r}")


def scrolling_over_buttons(check):
    _, _, x, y = states()[1]
    scroll((x, y), 5)
    check(current_workspace() == 1, f"wheel down: on {current_workspace()}")
    check(wait_for(lambda: pressed() == [1], 3, 0.3), f"wheel down: pressed {pressed()}")
    scroll((x, y), 4)
    check(current_workspace() == 0, f"wheel up: on {current_workspace()}")


def menu_on_a_button(check):
    _, _, x, y = states()[3]
    before = quiet_windows()
    click((x, y), 3)
    check(new_windows(before), "right click: no panel menu")
    check(current_workspace() == 0, f"right click switched to {current_workspace()}")
    check(not box_titles(before), "right click opened a rename box in buttons view")
    key("Escape")


def vertical_buttons(check):
    buttons = states()
    columns = len({x for _, _, x, _ in buttons})
    check(columns == 2, f"left panel with 2 rows: {columns} columns of buttons")
    shot("buttons-left")
    click_every_button(check)


# --- miniature view ------------------------------------------------------

def open_box(number):
    before = quiet_windows()
    click(STANDARD.cell(number), 2)
    assert wait_for(lambda: box_titles(before), 3), "no rename box"
    time.sleep(0.4)
    return before


def rename_box_loses_focus(check):
    STANDARD.apply()
    clean(ENABLED)
    with pager.TestWindow():
        before = open_box(2)
        pager.type_name("Discarded")
        click((pager.SCREEN_W // 2, pager.SCREEN_H // 2))     # into the other window
        check(wait_for(lambda: not box_titles(before), 3), "rename box stayed after focus moved away")
        check(all_names()[2] == default_name(2), f"abandoned text applied: {all_names()[2]!r}")
        key("Escape")


def second_rename_box_replaces_the_first(check):
    STANDARD.apply()
    clean(ENABLED)
    before = open_box(1)
    click(STANDARD.cell(4), 2)
    time.sleep(1.0)
    check(box_titles(before) == ["Name of workspace 5"], f"rename boxes {box_titles(before)}")
    key("Escape")


def names_of_removed_workspaces_are_kept(check):
    STANDARD.apply()
    clean(ENABLED)

    def rename(number, text):
        open_box(number)
        pager.type_name(text)
        key("Return")
        check(wait_for(lambda: all_names()[number] == text, 3), f"{text!r} not applied")

    def saved():
        return xfconf("-p", "/plugins/plugin-1/workspace-names").split("\n")

    try:
        rename(6, "Machines")
        set_count(4)
        rename(1, "Phone")
        check("Machines" in saved(), f"name of a removed workspace forgotten: {saved()}")
        set_count(8)
        set_names([default_name(i) for i in range(8)])     # as after a new X session
        session("xfce4-panel", "-r")
        check(wait_for(lambda: all_names()[6] == "Machines" and all_names()[1] == "Phone", 20),
              f"names after restart: {all_names()}")
        time.sleep(2)
    finally:
        set_count(8)


def restart_with_box_and_popup_open(check):
    STANDARD.apply()
    for opened in ("box", "popup"):
        clean(ENABLED)
        before = quiet_windows()
        if opened == "box":
            click(STANDARD.cell(1), 2)
        else:
            move(STANDARD.cell(1))
        assert new_windows(before), f"no {opened}"
        session("xfce4-panel", "-r")
        time.sleep(6)
        session("true")     # fails unless the panel is back
        quiet_windows()
        click(STANDARD.cell(3))
        check(wait_for(lambda: current_workspace() == 3, 5), f"after restart with {opened} open: no switching")
        check(not box_titles(set()), f"after restart with {opened} open: rename box left over")
        switch_to(0)


def workspace_settings_button(check):
    STANDARD.apply()
    clean(pager.STOCK)

    def listed():
        return {line.split()[0] for line in pager.run("wmctrl", "-l").splitlines()}

    pager.open_properties()
    try:
        before = listed()
        pager.press("Workspace Settings...")
        opened = wait_for(lambda: listed() - before, 10, 0.5)
        check(opened, "the button opened neither the settings nor an error message")
        shot("workspace-settings")
        for window in opened or ():
            pager.run("wmctrl", "-i", "-c", window)
        time.sleep(1)
    finally:
        if pager.widgets():
            pager.press("Close")


# --- moving a workspace --------------------------------------------------

class Windows:
    """Some xterms on a workspace, the first of them the lowest."""

    def __init__(self, workspace, *titles):
        self.workspace_number, self.titles = workspace, titles

    def __enter__(self):
        self.processes, self.ids = [], {}
        switch_to(self.workspace_number)
        for index, name in enumerate(self.titles):
            self.processes.append(subprocess.Popen(
                ["xterm", "-title", name, "-geometry", f"40x8+{100 + 60 * index}+{150 + 60 * index}",
                 "-e", "sleep", "600"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
            found = wait_for(lambda: [line.split()[0] for line in pager.run("wmctrl", "-l").splitlines()
                                      if line.endswith(" " + name)])
            assert found, f"no window {name}"
            self.ids[name] = int(found[0], 16)
            time.sleep(0.5)
        return self

    def on(self, name):
        return pager.cardinal(pager.d.create_resource_object("window", self.ids[name]), "_NET_WM_DESKTOP")

    def where(self):
        return [self.on(name) for name in self.titles]

    def stacking(self):
        """Titles from the bottom up."""
        prop = pager.root.get_full_property(pager.d.intern_atom("_NET_CLIENT_LIST_STACKING"), X.AnyPropertyType)
        names_by_id = {window: name for name, window in self.ids.items()}
        return [names_by_id[w] for w in prop.value if w in names_by_id]

    def state(self, name):
        prop = pager.d.create_resource_object("window", self.ids[name]).get_full_property(
            pager.d.intern_atom("_NET_WM_STATE"), X.AnyPropertyType)
        return [pager.d.get_atom_name(atom) for atom in prop.value] if prop else []

    def show_everywhere(self, name):
        """Ask for all workspaces (wmctrl cannot do this with every window manager)."""
        window = pager.d.create_resource_object("window", self.ids[name])
        message = event.ClientMessage(window=window, client_type=pager.d.intern_atom("_NET_WM_DESKTOP"),
                                      data=(32, [0xFFFFFFFF, 2, 0, 0, 0]))
        pager.root.send_event(message, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        pager.d.sync()

    def minimise(self, name):
        window = pager.d.create_resource_object("window", self.ids[name])
        message = event.ClientMessage(window=window, client_type=pager.d.intern_atom("WM_CHANGE_STATE"),
                                      data=(32, [3, 0, 0, 0, 0]))
        pager.root.send_event(message, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        pager.d.sync()
        assert wait_for(lambda: "_NET_WM_STATE_HIDDEN" in self.state(name), 5), "not minimised"

    def __exit__(self, *exc):
        for process in self.processes:
            process.kill()
            process.wait()
        time.sleep(0.5)


def ctrl_drag(start, end, during=None):
    control = pager.d.keysym_to_keycode(pager.XK.XK_Control_L)
    pager.fake(X.KeyPress, control)
    try:
        return pager.drag(start, end, during)
    finally:
        pager.fake(X.KeyRelease, control)
        time.sleep(0.5)


def named(*pairs):
    wanted = [default_name(i) for i in range(8)]
    for number, name in pairs:
        wanted[number] = name
    return wanted


def current_names():
    return all_names()[:8]


def move_setup(options=ENABLED):
    STANDARD.apply()
    clean(options)


def move_everything(check):
    for dragging in (False, True):
        move_setup(dict(ENABLED, **{"window-dragging": dragging}))
        with Windows(0, "low", "middle", "top") as windows:
            set_names(named((0, "Media")))
            windows.minimise("middle")
            switch_to(2)
            before = windows.stacking()
            ctrl_drag(STANDARD.cell(0), STANDARD.cell(5))
            tag = f"dragging={int(dragging)}:"
            check(wait_for(lambda: windows.where() == [5, 5, 5], 5), f"{tag} windows on {windows.where()}")
            check(wait_for(lambda: current_names() == named((5, "Media")), 5), f"{tag} names {current_names()}")
            check(current_workspace() == 2, f"{tag} current workspace became {current_workspace()}")
            check(windows.stacking() == before, f"{tag} stacking {windows.stacking()}, was {before}")
            check("_NET_WM_STATE_HIDDEN" in windows.state("middle"), f"{tag} minimised window restored")
            # after a two-line heading; trailing empty entries are not printed
            saved = xfconf("-p", "/plugins/plugin-1/workspace-names").split("\n")[2:]
            check(saved[5:6] == ["Media"] and saved[0] == "", f"{tag} saved names {saved}")
            switch_to(5)
            shot(f"move-dragging-{int(dragging)}")


def move_between_rows_and_back(check):
    move_setup()
    with Windows(6, "one") as windows:
        switch_to(0)
        for source, target in ((6, 1), (1, 0), (0, 7)):
            ctrl_drag(STANDARD.cell(source), STANDARD.cell(target))
            check(wait_for(lambda: windows.where() == [target], 5), f"{source} to {target}: on {windows.where()}")
        check(current_names() == named(), f"unnamed workspaces got names: {current_names()}")


def move_refused_when_occupied(check):
    move_setup()
    with Windows(0, "mover") as mover, Windows(3, "resident") as resident:
        set_names(named((0, "Media")))
        switch_to(0)
        ctrl_drag(STANDARD.cell(0), STANDARD.cell(3))
        check(mover.where() == [0] and resident.where() == [3], f"moved: {mover.where()} {resident.where()}")
        check(current_names() == named((0, "Media")), f"names {current_names()}")


def move_refused_when_named(check):
    move_setup()
    with Windows(0, "mover") as mover:
        wanted = named((0, "Media"), (3, "Phone"))
        set_names(wanted)
        ctrl_drag(STANDARD.cell(0), STANDARD.cell(3))
        check(mover.where() == [0], f"moved onto a named workspace: {mover.where()}")
        check(current_names() == wanted, f"names {current_names()}")


def move_cancelled(check):
    move_setup()
    with Windows(1, "mover") as mover:
        set_names(named((1, "Media")))
        switch_to(0)
        below = (STANDARD.cell(2)[0], STANDARD.size + 60)
        beside = (int(STANDARD.width) + 200, STANDARD.cell(2)[1])
        for where, end in (("below", below), ("beside", beside), ("on itself", STANDARD.cell(1))):
            ctrl_drag(STANDARD.cell(1), end)
            check(mover.where() == [1], f"let go {where}: window on {mover.where()}")
            check(current_names() == named((1, "Media")), f"let go {where}: names {current_names()}")
            check(current_workspace() == 0, f"let go {where}: switched to {current_workspace()}")


def windows_on_all_workspaces_stay(check):
    move_setup()
    with Windows(0, "mover", "sticky") as windows:
        windows.show_everywhere("sticky")
        assert wait_for(lambda: windows.on("sticky") == 0xFFFFFFFF, 5), "not on all workspaces"
        ctrl_drag(STANDARD.cell(0), STANDARD.cell(4))
        check(wait_for(lambda: windows.on("mover") == 4, 5), f"mover on {windows.on('mover')}")
        check(windows.on("sticky") == 0xFFFFFFFF, f"sticky window moved to {windows.on('sticky')}")


def move_label(check):
    for instant in (True, False):
        move_setup(dict(ENABLED, **{"instant-names": instant}))
        with Windows(0, "mover"), Windows(3, "resident"):
            set_names(named((0, "Media")))
            switch_to(0)
            for target, text in ((5, 'Move "Media" to workspace 6'), (3, '"Workspace 4" is in use'),
                                 (0, 'Moving "Media"')):
                before = quiet_windows()
                seen = []

                def during():
                    seen.extend(pager.title(w) for w in panel_windows() - before)
                    shot(f"move-label-{int(instant)}-{target}")
                    # cancel: out of the switcher before letting go
                    move((STANDARD.cell(target)[0], STANDARD.size + 80))

                ctrl_drag(STANDARD.cell(0), STANDARD.cell(target), during)
                check(text in seen, f"instant={int(instant)} over {target}: label {seen}, expected {text!r}")
                check(not panel_windows() - before or instant, f"instant={int(instant)}: label stayed")


def move_off_by_default(check):
    move_setup(pager.STOCK)
    with Windows(0, "mover") as mover:
        set_names(named((0, "Media")))
        ctrl_drag(STANDARD.cell(0), STANDARD.cell(5))
        check(mover.where() == [0], f"moved although off: {mover.where()}")
        check(current_names() == named((0, "Media")), f"names {current_names()}")


def moved_name_survives_restart(check):
    move_setup()
    set_names(named())
    open_box(0)
    pager.type_name("Money")
    key("Return")
    check(wait_for(lambda: current_names() == named((0, "Money")), 3), f"names {current_names()}")
    ctrl_drag(STANDARD.cell(0), STANDARD.cell(6))
    check(wait_for(lambda: current_names() == named((6, "Money")), 5), f"after moving {current_names()}")
    set_names(named())      # as after a new X session
    session("xfce4-panel", "-r")
    check(wait_for(lambda: current_names() == named((6, "Money")), 20), f"after restart {current_names()}")
    time.sleep(2)


def cases():
    yield "buttons click every button", buttons_case(click_every_button)
    yield "buttons click the current button", buttons_case(click_the_current_button)
    yield "buttons follow other switches", buttons_case(follows_other_switches)
    yield "buttons follow the workspace count", buttons_case(follows_the_workspace_count)
    yield "buttons follow the rows", buttons_case(follows_the_rows)
    yield "buttons follow names", buttons_case(follows_names)
    yield "buttons scrolling", buttons_case(scrolling_over_buttons)
    yield "buttons menu", buttons_case(menu_on_a_button)
    yield "buttons left panel", buttons_case(vertical_buttons, edge="left")
    yield "miniature rename box loses focus", rename_box_loses_focus
    yield "miniature second rename box replaces the first", second_rename_box_replaces_the_first
    yield "miniature names of removed workspaces are kept", names_of_removed_workspaces_are_kept
    yield "miniature restart with box and popup open", restart_with_box_and_popup_open
    yield "miniature workspace settings button", workspace_settings_button
    yield "move windows and name", move_everything
    yield "move between rows and back", move_between_rows_and_back
    yield "move refused onto a workspace with windows", move_refused_when_occupied
    yield "move refused onto a named workspace", move_refused_when_named
    yield "move cancelled by letting go elsewhere", move_cancelled
    yield "move leaves windows on all workspaces", windows_on_all_workspaces_stay
    yield "move label while dragging", move_label
    yield "move off by default", move_off_by_default
    yield "move keeps the saved name across a restart", moved_name_survives_restart


if __name__ == "__main__":
    sys.exit(matrix.main(cases()))
