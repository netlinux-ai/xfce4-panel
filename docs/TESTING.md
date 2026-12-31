# Testing

[← Back to the README](../README.md) · [Building](BUILDING.md)

The tests drive a real panel in a virtual VNC display: they move the pointer,
click and type, then check what the window manager, the panel's settings and
the accessibility interface report. Nothing appears on screen and no user or
physical display is needed.

- [Running the tests](#running-the-tests)
- [How it works](#how-it-works)
- [What is tested](#what-is-tested)
- [Coverage](#coverage)
- [Not tested](#not-tested)
- [Adding a test](#adding-a-test)
- [Troubleshooting](#troubleshooting)

## Running the tests

On Ubuntu 26.04, with the [build dependencies](BUILDING.md#dependencies)
installed:

```sh
sudo apt install git rsync tightvncserver xfwm4 wmctrl xterm imagemagick \
    dbus-x11 x11-xserver-utils xauth python3-xlib python3-gi \
    gir1.2-atspi-2.0 at-spi2-core
tests/vnc/run.sh
```

The script copies the files tracked by git (including uncommitted changes to
them) to a new work directory, builds and installs into a private prefix there,
and runs four suites. Exit status 0 means all passed. A full run takes about
40 minutes for one window manager, most of it the `matrix` suite.

| Variable | Effect |
|---|---|
| `SUITES` | Suites to run, e.g. `"pager"` (default `panel pager matrix behaviour`) |
| `MATRIX` | Only the `matrix` and `behaviour` cases whose name contains one of these words |
| `PANEL_WM` | `xfwm4` (default) or the path of an `openbox` binary |
| `ARTIFACTS` | Where screenshots and logs go (default `tests/vnc/artifacts`) |
| `COVERAGE=1` | Also report [coverage](#coverage) |
| `TEST_DISPLAY` | X display number (default 77) |
| `WORK_DIR` | Work directory (default a new `~/panel-vnc-test.XXXXXX`) |
| `SKIP_BUILD=1` | Reuse the build already in `WORK_DIR` |
| `KEEP=1` | Run only the first suite and leave its desktop up to look at over VNC |

Examples:

```sh
SUITES=behaviour tests/vnc/run.sh
SUITES=matrix MATRIX="layout scrolling" tests/vnc/run.sh
PANEL_WM=/usr/bin/openbox tests/vnc/run.sh
```

The work directory is deleted when everything passes and kept when something
fails, with `build.log` in it. Screenshots named `fail-*.png` in the artifacts
directory show the screen at the moment of a failure, and `<suite>-session.log`
holds the panel's output.

Releases are tested under both xfwm4 and openbox.

## How it works

| File | Role |
|---|---|
| `tests/vnc/run.sh` | Builds, then runs each suite on a fresh desktop |
| `vnc-panel.sh` | Starts and stops the desktop: Xtightvnc 1280×800, a window manager, the panel, with a throwaway home directory and its own D-Bus session |
| `tests/vnc/xfce4-panel.xml` | Panel layout for `panel`: an autohiding panel |
| `tests/vnc/xfce4-panel-pager.xml` | Layout for the other suites: a 40 px panel at the top with switcher, taskbar and clock; 2 rows of 4 workspaces |
| `tests/vnc/widgets.py` | Finds dialog controls and the switcher's buttons through AT-SPI |
| `tests/vnc/test_*.py` | The suites; plain Python, no test framework |

Input is injected with the XTEST extension (`xdotool` crashes on TightVNC).
Results are read from the X server (current workspace, names, window titles and
positions), from `xfconf-query`, and from AT-SPI. The popup and rename box have
window titles so that tests can read them.

Each suite gets a new home directory, so no settings carry over between suites.

## What is tested

117 tests and cases in all.

### `panel`: the panel itself (5)

| Test | Checks |
|---|---|
| `panel_window_appears` | A usable panel window exists |
| `panel_process_alive_and_clean_log` | The panel is still running; no crash or removed-plugin message |
| `configured_plugins_kept` | Every configured plugin still has its entry |
| `popdown_properties_roundtrip` | The two autohide settings are stored and read back |
| `popdown_slow_multiplier_scales_hide_delay` | Timed: multiplier 4 really hides later than multiplier 1 |

### `pager`: each switcher feature (15)

| Test | Checks |
|---|---|
| `switcher_setup` | Panel up and 8 workspaces set |
| `defaults_are_stock` | With nothing configured: delayed tooltip, no rename on middle click, dragging in the switcher works, left click switches |
| `left_click_switches_to_every_cell` | Each of the 8 cells switches to its workspace; names unchanged |
| `hover_shows_name_at_once` | Instant label within 0.4 s, gone on leaving |
| `middle_click_renames` | Box opens without switching; name applied to that workspace only and saved |
| `escape_cancels_rename` | Escape closes the box and changes nothing |
| `empty_name_restores_default` | Clearing a name gives back "Workspace N" |
| `names_survive_panel_restart` | Saved names are restored after names are reset and the panel restarts |
| `unnamed_popup_choices` | Each choice for unnamed workspaces; named ones always shown |
| `saved_names_wait_for_renaming` | Saved names are not restored while renaming is off, and are once it is on |
| `properties_dialog` | Defaults shown; every control changes its setting and takes effect; settings survive a restart |
| `buttons_view_settings` | Only the relevant control shows for the buttons view, and changing it relabels the buttons |
| `dragging_inside_switcher_does_nothing` | With dragging off, a window cannot be dragged between cells |
| `taskbar_drag_moves_window` | Dragging from the taskbar onto a cell moves the window, with the name label showing |
| `panel_still_running_and_log_clean` | No crash and no critical warning from the switcher |

### `matrix`: settings in combination (73)

**48 combinations**: every rename gesture (off, middle, double, right) ×
instant label (off, on) × dragging (on, off) × unnamed choice (three). Each one
checks:

- left click switches;
- hovering an unnamed and a named cell shows the right label, at once or not;
- middle, double, right and Ctrl+right click: only the chosen gesture opens the
  rename box and renames, Ctrl+right always gives the panel menu, and nothing
  stays open afterwards;
- dragging within the switcher follows its setting, and dragging from the
  taskbar always works.

**9 layouts**: panel at the top and bottom with 1, 2 and 4 rows, on the left
with 1 and 2, and 40 workspaces in 2 rows. Every cell is clicked and hovered,
the label must be on screen, near the pointer and not covering the switcher,
and each gesture renames.

**16 others**:

- button labels for each unnamed choice with and without numbering (6), and
  that changing the choice applies at once;
- wheel scrolling and wrap-around, each on and off (4);
- two quick clicks on different cells are not a double click;
- double-click rename on the current workspace, dragging on and off;
- the rename switch of release 855 is carried over to the gesture setting;
- switching to the buttons view and back;
- turning renaming off with the box open closes it;
- turning the instant label off while it is showing removes it.

### `behaviour`: the switcher in use (24)

| Case | Checks |
|---|---|
| buttons click every button | Each button switches to its workspace and is the only one pressed |
| buttons click the current button | It stays pressed |
| buttons follow other switches | The pressed button follows switches made elsewhere |
| buttons follow the workspace count | Buttons are added and removed (10, 4, 8) |
| buttons follow the rows | 1, 4 and 2 rows |
| buttons follow names | A name change relabels the button |
| buttons scrolling | Wheel over a button switches |
| buttons menu | Right click opens the panel menu, not a rename box |
| buttons left panel | Two columns on a vertical panel, all clickable |
| miniature rename box loses focus | Clicking another window cancels the rename |
| miniature second rename box replaces the first | Only one box at a time |
| miniature names of removed workspaces are kept | Saved names survive reducing and restoring the count |
| miniature restart with box and popup open | The panel restarts cleanly |
| miniature workspace settings button | The button opens something (the settings or an error) |
| move windows and name | Ctrl+drag takes every window and the saved name; stacking order and minimised state kept; current workspace unchanged; with dragging on and off |
| move between rows and back | Cells in different rows, in both directions; unnamed stays unnamed |
| move refused onto a workspace with windows | Nothing moves |
| move refused onto a named workspace | An empty workspace with a name is not overwritten |
| move cancelled by letting go elsewhere | Below or beside the switcher, or on the starting cell |
| move leaves windows on all workspaces | Sticky windows stay |
| move label while dragging | Says where it will go or that the cell is in use, with the instant label on or off |
| move off by default | Ctrl+drag moves nothing until the setting is on |
| move keeps the saved name across a restart | The name is restored on the new workspace |

## Coverage

```sh
COVERAGE=1 tests/vnc/run.sh
```

This builds with `gcov` instrumentation and, after the suites, prints line and
branch coverage of `plugins/pager/`. Annotated sources are written to
`tests/vnc/artifacts/coverage/`: lines marked `#####` never ran.

Measured on 2026-12-30 with all four suites under xfwm4:

| File | Lines | Branches executed |
|---|---|---|
| `pager.c` (plugin, miniature view) | 94.5% of 785 | 92.3% of 546 |
| `pager-buttons.c` (buttons view) | 74.8% of 337 | 73.9% of 207 |

Notes on reading the figures:

- Most of what is left in `pager-buttons.c` handles viewports (one large
  scrolling desktop instead of separate workspaces), which neither xfwm4 nor
  openbox provides.
- Counters are written when the panel exits. Tests that restart the panel may
  lose some, so the figures can be slightly low.
- Only the switcher is measured. The rest of the panel has just the five tests
  of the `panel` suite.

## Not tested

- The pointer shape while moving a workspace (the VNC server cannot report it)
- Multiple monitors
- The Deskbar panel mode
- Right-to-left layouts
- Wayland
- Viewports
- Removing the switcher from the panel while its rename box is open
- Translations, and the wording of most tooltips
- Upstream features that NetLinux has not changed

## Adding a test

- In `test_pager.py`, add a function named `test_…`; tests run in file order.
  Start with `reset()` to get known names and settings.
- In `test_behaviour.py`, write a function taking `check` and add it to
  `cases()`. `check(condition, message)` records a failure and carries on.
  Wrap buttons view cases in `buttons_case()`.
- Wait for results with `wait_for()`, not fixed sleeps, where there is
  something to wait for.
- Make sure the new test can fail: break the behaviour on purpose and run it.

To run one `pager` test against a desktop that is already up:

```sh
KEEP=1 SUITES=pager WORK_DIR=/tmp/panel-work tests/vnc/run.sh
# then, using the HOME printed at the end:
DISPLAY=:77 VNC_PANEL=/tmp/panel-work/src/vnc-panel.sh \
  SESSION_LOG=/tmp/panel-work/home/run/session.log ARTIFACTS=/tmp/panel-work \
  DISPLAY_NUM=77 TEST_HOME=/tmp/panel-work/home PANEL_PREFIX=/tmp/panel-work/prefix \
  python3 tests/vnc/test_pager.py middle_click
```

## Troubleshooting

**`display :77 already in use`.** Another run is active, or one was left with
`KEEP=1`. Stop it with the command it printed, or set `TEST_DISPLAY`.

**`no python3 with Xlib found`.** Install `python3-xlib`. A `python3` earlier
on your `PATH` (a virtual environment, conda) may not see it; the script also
tries `/usr/bin/python3`, or set `PYTHON_OVERRIDE`.

**`build failed`.** Read `build.log` in the work directory, and see
[BUILDING.md](BUILDING.md#troubleshooting).

**A new source file is missing from the test build.** Only files known to git
are copied: `git add` it.

**Odd failures part way through a run.** The test scripts are read from your
working tree as each suite starts, so do not edit them during a run. Load on
the machine can also upset the timed checks; rerun the case on its own.

**The properties dialog or buttons are not found.** Check `at-spi2-core`,
`python3-gi` and `gir1.2-atspi-2.0` are installed.

**Old work directories.** Failed runs keep theirs; delete
`~/panel-vnc-test.*` when done.
