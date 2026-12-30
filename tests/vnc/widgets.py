#!/usr/bin/env python3
"""Print, as JSON, where the controls of the switcher's properties dialog are.

Controls are found through AT-SPI by the text of their label. Prints null if
the dialog is not open.

With the argument "buttons", prints instead the labels of the switcher's
buttons (its buttons view), from top to bottom and left to right; with
"button-states", [label, pressed, x, y] for each of them.
"""
import json
import sys

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi  # noqa: E402

TITLE = "Workspace Switcher"


def walk(node):
    yield node
    for index in range(node.get_child_count()):
        child = node.get_child_at_index(index)
        if child is not None:
            yield from walk(child)


def describe(node):
    box = node.get_extents(Atspi.CoordType.SCREEN)
    states = node.get_state_set()
    return {"centre": [box.x + box.width // 2, box.y + box.height // 2],
            "showing": states.contains(Atspi.StateType.SHOWING),
            "sensitive": states.contains(Atspi.StateType.SENSITIVE),
            "checked": states.contains(Atspi.StateType.CHECKED)}


def dialog():
    desktop = Atspi.get_desktop(0)
    for index in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(index)
        for number in range(app.get_child_count() if app else 0):
            window = app.get_child_at_index(number)
            if window and window.get_name() == TITLE \
                    and window.get_state_set().contains(Atspi.StateType.SHOWING):
                return window
    return None


def buttons():
    """The switcher's buttons: the panel's largest group of sibling toggle buttons
    (the clock and the taskbar have smaller ones in these tests)."""
    groups = []
    desktop = Atspi.get_desktop(0)
    for index in range(desktop.get_child_count()):
        app = desktop.get_child_at_index(index)
        if not app or "xfce4-panel" not in (app.get_name() or ""):
            continue
        for node in walk(app):
            group = []
            for number in range(node.get_child_count()):
                child = node.get_child_at_index(number)
                if child and child.get_role() == Atspi.Role.TOGGLE_BUTTON \
                        and child.get_state_set().contains(Atspi.StateType.SHOWING):
                    box = child.get_extents(Atspi.CoordType.SCREEN)
                    group.append((box.y, box.x, [child.get_name(),
                                                 child.get_state_set().contains(Atspi.StateType.CHECKED),
                                                 box.x + box.width // 2, box.y + box.height // 2]))
            groups.append(group)
    return [button for _, _, button in sorted(max(groups, key=len, default=[]))]


if sys.argv[1:] == ["buttons"]:
    print(json.dumps([button[0] for button in buttons()]))
    sys.exit()

if sys.argv[1:] == ["button-states"]:
    print(json.dumps(buttons()))
    sys.exit()

window = dialog()
if window is None:
    print("null")
    sys.exit()

found = {}
for node in walk(window):
    if node.get_role() == Atspi.Role.LABEL:
        for relation in node.get_relation_set():
            if relation.get_relation_type() == Atspi.RelationType.LABEL_FOR:
                found[node.get_name()] = describe(relation.get_target(0))
    elif node.get_role() == Atspi.Role.PUSH_BUTTON and node.get_name():
        found[node.get_name().replace("_", "")] = describe(node)
print(json.dumps(found))
