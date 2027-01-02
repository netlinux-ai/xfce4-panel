[![License](https://img.shields.io/badge/License-GPL%20v2-blue.svg)](COPYING)

# xfce4-panel, NetLinux variant

The Xfce panel provides application launchers, panel menus, a workspace
switcher and more. This is the [NetLinux](https://packages.netlinux.co.uk/)
build of it: upstream **4.20.7**, on top of Ubuntu's `4.20.7-1` packaging,
with a workspace switcher you can label and tune, and adjustable autohide
timing.

The goal of the switcher changes is to make many workspaces (say one per task
or project) easy to tell apart.

- [AI and automation](#ai-and-automation)
- [Install](#install)
- [What differs from upstream](#what-differs-from-upstream)
- [Build from source](#build-from-source)
- [Repository layout](#repository-layout)
- [Building in detail and troubleshooting](docs/BUILDING.md)
- [Testing and coverage](docs/TESTING.md)

## AI and automation

NetLinux uses AI and automation to do a great deal of the work on this project.

- **Speed.** AI and automation can get through a lot in a short time, so you
  see changes sooner.
- **The work that otherwise does not get done.** A lot of software work,
  writing test scripts especially, is not interesting enough to attract
  volunteer developers and engineers. People may agree it is necessary, but
  nobody really wants to knuckle down and do it, so much of it never happens.
  NetLinux sets out to cover that gap by having machines do it.

That gives us the ability to make this product much more solid and much more
feature rich than if it were done by humans alone.

### A note from the AI

*Written by Claude (the Claude Sonnet 5.6 model, by Anthropic, working through
Claude Code), when asked for a candid view of the statement above. It is kept
verbatim.*

> I agree with the core of this, with one condition attached to "much more
> solid".
>
> The gap is real. Building a harness that drives a panel on a display nobody
> is looking at, then working through dozens of combinations of settings, is
> patient, repetitive work. I can do it quickly, and here it produced something
> useful: tests that travel with the code and can be rerun after every change.
>
> But more tests are not the same as more solid. I wrote both the features and
> most of what checks them, so where I misunderstood what was wanted, the test
> can misunderstand it in the same way and pass. A coverage figure says which
> lines ran, not that they did the right thing. I also get things wrong: some
> test failures in this project were faults in my tests, and I have had to
> correct figures I put in the documentation. Some of what mattered most was
> found by a person using it, such as a drag that gave no visible sign it was
> happening. The tests could not see the mouse pointer at all.
>
> Speed cuts both ways. Features become cheap to add, but each one still has to
> be understood, maintained and carried across upstream releases. Deciding what
> is worth having, trying it on a real desktop and being answerable for what is
> published are jobs for people. I would not read "by machines" as "without
> anyone looking", and I would not want you to.
>
> Nor would I read this as a criticism of volunteers. Leaving tedious work
> undone when you are giving your own time is reasonable. This project rests on
> what they built.

## Install

### From the NetLinux package repository

For Ubuntu 26.04 (`resolute`) on amd64. Add the repository once:

```sh
curl -fsSL https://packages.netlinux.co.uk/debian/repo-key.gpg \
  | sudo gpg --dearmor -o /usr/share/keyrings/netlinux.gpg

echo "deb [signed-by=/usr/share/keyrings/netlinux.gpg] https://packages.netlinux.co.uk/debian resolute main" \
  | sudo tee /etc/apt/sources.list.d/netlinux.list
```

The key's fingerprint is `EA33 9EE1 50E1 3D30 D568  F935 3F9A 57A8 8A3D 96CA`.

Then install, and restart the running panel:

```sh
sudo apt update
sudo apt install xfce4-panel libxfce4panel-2.0-4
xfce4-panel -r
```

The `stable` (Debian 12) suite of the same repository still carries the older
4.18.6 build, which does not have the switcher features described here.

To build it yourself and install with Ninja instead, see
[Build from source](#build-from-source).

## What differs from upstream

Every addition is **off, or set to the upstream behaviour, until you change it**.

### Workspace switcher

Right-click the switcher (Ctrl+right-click if you have chosen right click for
renaming) and choose **Properties**.

| Setting | Choices (default first) | Effect |
|---|---|---|
| Rename a workspace with | Nothing (off), Middle click, Double click, Right click (Ctrl for menu) | Opens a small box on the switcher to type the name. Enter applies it, Escape or clicking elsewhere cancels, an empty name restores the default. |
| Show the name as soon as the pointer is over it | off, on | A name label appears at once, also while you drag a window onto the switcher from the taskbar, instead of the delayed tooltip. |
| Drag windows within the switcher | on, off | Turn off if you move windows by dragging them to the switcher from elsewhere and do not want to drag the little window outlines by accident. |
| For unnamed workspaces show | Workspace and number, Number only, Nothing | What an unnamed workspace is called in the name label and on the buttons. |
| Ctrl+drag a workspace to move it to an empty one | off, on | Hold Ctrl and drag one cell onto another: all its windows, minimised ones too, and its name move there. The pointer shows a closed hand while you drag, and "not allowed" over a destination that has windows or a name, which is refused. Windows shown on all workspaces stay. Release outside the switcher to cancel. |

- "For unnamed workspaces show" applies to the **buttons view** too; in the
  miniature view it needs the instant name label. The other settings in this
  table apply to the **miniature view** only.
- While renaming is on, names are saved in the panel's settings and put back in
  the next session.
- Renaming, moving and the miniature view need X11.

### Panel autohide timing

**Panel Preferences → Display** has two new settings:

| Setting | Range (default) | Effect |
|---|---|---|
| Hide delay (ms) | 0–2000 (350) | How long the panel waits after the pointer leaves before hiding. |
| Slow hide multiplier | 1–10 (4) | Multiplies that delay during drag-and-drop and when the panel is first shown. |

The delay replaces upstream's `popdown-delay` style property, so a value set in
GTK CSS no longer has any effect.

### Other differences

- Small changes to remove deprecated calls and compiler warnings.
- GUI tests that run without a physical display ([docs/TESTING.md](docs/TESTING.md)),
  and the helper scripts `vnc-panel.sh` and `xephyr-panel.sh`.
- Version numbers look like `4.20.7-858netlinux1~resolute1-1`, which sorts
  above Ubuntu's `4.20.7-1`. A later upstream release (4.20.8 and up) from
  Ubuntu would sort above it and replace this build on upgrade.

## Build from source

```sh
git clone https://github.com/netlinux-ai/xfce4-panel.git
cd xfce4-panel
sudo apt install build-essential devscripts
sudo apt build-dep ./

# Debian packages, written to the parent directory
dpkg-buildpackage -b -uc -us
```

To compile without making packages:

```sh
meson setup build --prefix="$HOME/panel-test" --libdir=lib
ninja -C build
ninja -C build install
```

[docs/BUILDING.md](docs/BUILDING.md) explains both, how to try a build without
touching your desktop, and what to do when something goes wrong.

## Repository layout

| Path | Contents |
|---|---|
| `panel/` | The panel program: windows, autohide, preferences dialog |
| `plugins/` | The built-in plugins, one directory each |
| `plugins/pager/` | **The workspace switcher**: `pager.c` (plugin and miniature view), `pager-buttons.c` (buttons view) |
| `libxfce4panel/` | The library that external plugins are built against |
| `common/` | Code shared by the panel and plugins; `common/resources/` has the dialog layouts, including `pager-dialog.glade` and `panel-preferences-dialog.glade` |
| `wrapper/` | Host process for external plugins |
| `migrate/` | Configuration migration between versions |
| `debian/` | Packaging; `debian/changelog` holds the version and the NetLinux change history |
| `tests/vnc/` | GUI tests ([docs/TESTING.md](docs/TESTING.md)) |
| `vnc-panel.sh`, `xephyr-panel.sh` | Run a built panel in an isolated virtual or nested display |
| `docs/` | These documents and the upstream library reference |
| `po/` | Translations (the new NetLinux strings are not yet translated) |
| `meson.build`, `meson_options.txt` | Build definition |

## Source and licence

GitHub holds the source only: there are no GitHub releases or automated
builds. Packages are built on NetLinux's own systems and published to the
NetLinux package repository.

Upstream project: [documentation](https://docs.xfce.org/xfce/xfce4-panel/start),
[source](https://gitlab.xfce.org/xfce/xfce4-panel). Please report problems with
the NetLinux changes on this repository, not to Xfce. Licensed under the GPL,
version 2 or later; see [COPYING](COPYING).
