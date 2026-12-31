[![License](https://img.shields.io/badge/License-GPL%20v2-blue.svg)](COPYING)

# xfce4-panel, NetLinux variant

The Xfce panel provides application launchers, panel menus, a workspace
switcher and more. This is the [NetLinux](https://packages.netlinux.co.uk/)
build of it: upstream **4.20.7**, on top of Ubuntu's `4.20.7-1` packaging,
with a workspace switcher you can label and tune, and adjustable autohide
timing.

The goal of the switcher changes is to make many workspaces (say one per task
or project) easy to tell apart.

- [Install](#install)
- [What differs from upstream](#what-differs-from-upstream)
- [Build from source](#build-from-source)
- [Repository layout](#repository-layout)
- [Building in detail and troubleshooting](docs/BUILDING.md)
- [Testing and coverage](docs/TESTING.md)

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
- Version numbers look like `4.20.7-857netlinux1~resolute1-1`, which sorts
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
