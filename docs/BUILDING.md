# Building the NetLinux xfce4-panel

[← Back to the README](../README.md) · [Testing](TESTING.md)

- [The build system](#the-build-system)
- [Dependencies](#dependencies)
- [Building Debian packages](#building-debian-packages)
- [Building with Meson](#building-with-meson)
- [Trying a build safely](#trying-a-build-safely)
- [Versions and releasing](#versions-and-releasing)
- [Troubleshooting](#troubleshooting)

## The build system

The panel is built with [Meson](https://mesonbuild.com/) and Ninja.
`meson.build` at the top checks the dependencies and descends into each
component. Dialog layouts in `common/resources/*.glade` are compiled into C as
a GResource and linked into the panel **and into each built-in plugin**.

Debian packaging is in `debian/`. `debian/rules` uses `dh` with the Meson build
system and turns on the API documentation and GObject introspection.

Tested on Ubuntu 26.04 (`resolute`), amd64, with Meson 1.10 and Ninja 1.13.

### Meson options

| Option | Default | Meaning |
|---|---|---|
| `x11` | auto | X11 support. Needed for the miniature view and for renaming. |
| `wayland` | auto | Wayland support. |
| `gtk-layer-shell` | auto | Panel placement under Wayland. |
| `dbusmenu` | auto | Menus of status notifier (tray) items. |
| `introspection` | true | GObject introspection data. |
| `vala` | auto | Vala bindings (the packages build with it disabled). |
| `gtk-doc` | false | API documentation (the packages build with it enabled). |

`meson configure build` lists the values of an existing build directory.

## Dependencies

The authoritative list is `Build-Depends` in `debian/control`. From the top of
the source tree:

```sh
sudo apt install build-essential devscripts
sudo apt build-dep ./
dpkg-checkbuilddeps          # prints nothing when everything is present
```

The main libraries are GTK 3, GLib, libwnck 3, libxfce4ui, libxfce4util,
libxfce4windowing (4.20.1 or later), xfconf, exo, garcon, gtk-layer-shell and
dbusmenu-gtk3.

## Building Debian packages

Build in a fresh clone, so that build products stay out of your working tree:

```sh
git clone https://github.com/netlinux-ai/xfce4-panel.git build/src
cd build/src
DPKG_DEB_COMPRESSOR_TYPE=xz dpkg-buildpackage -b -uc -us -j"$(nproc)"
ls ../*.deb
```

This produces four packages in the parent directory:

| Package | Contents | Needed to run |
|---|---|---|
| `xfce4-panel` | The panel and built-in plugins | yes |
| `libxfce4panel-2.0-4` | The plugin library | yes |
| `libxfce4panel-2.0-dev` | Headers, for building plugins | no |
| `gir1.2-libxfce4panel-2.0` | Introspection data | only for the `-dev` package |

`dpkg-buildpackage` builds what is in the working directory, committed or not,
so commit (or clone, as above) to be sure what went into a package.

The package build applies `debian/patches/`
(`01_support-non-multiarch-modules.patch`, so that plugins installed in either
library directory are found) and removes it again afterwards. A plain Meson
build does not apply it.

## Building with Meson

```sh
meson setup build --prefix="$HOME/panel-test" --libdir=lib
ninja -C build
ninja -C build install
```

A private prefix like this leaves the installed packages alone. After changing
code, run the last two commands again.

For debugging, add `--buildtype=debug`; for coverage, `-Db_coverage=true`
(the test runner does this for you, see [TESTING.md](TESTING.md#coverage)).

Do not use `--prefix=/usr` with `ninja install`: it overwrites files that
belong to the packages. To put a build on your real desktop, make packages.

## Trying a build safely

Only one panel can own a D-Bus session, and a test panel should not write to
your real settings. Both scripts below give the panel its own home directory
and session bus.

**Virtual display** (nothing appears on your screen; view it over VNC):

```sh
sudo apt install tightvncserver xfwm4 dbus-x11 x11-xserver-utils
tightvncpasswd                       # once, sets ~/.vnc/passwd
./vnc-panel.sh start                 # expects a build in ~/panel-test
./vnc-panel.sh exec xfconf-query -c xfce4-panel -l -v
./vnc-panel.sh stop
```

It listens on localhost port 5907. `PANEL_PREFIX`, `DISPLAY_NUM`, `GEOMETRY`
and `PANEL_WM` override the defaults; see the top of the script.

**Nested window on your desktop** (needs `xserver-xephyr`):

```sh
P="$HOME/panel-test"
XDG_DATA_DIRS="$P/share:/usr/share" XDG_CONFIG_DIRS="$P/etc/xdg:/etc/xdg" \
  LD_LIBRARY_PATH="$P/lib" PANEL_BIN="$P/bin/xfce4-panel" ./xephyr-panel.sh
```

## Versions and releasing

A NetLinux version looks like `4.20.7-857netlinux1~resolute1-1`:

- `4.20.7`: the upstream release it is based on;
- `857`: the NetLinux build number, increased for every release;
- `netlinux1~resolute1-1`: the variant and target suite.

The build number is what keeps the package above Ubuntu's `4.20.7-1`.

To release:

1. Run the [tests](TESTING.md) under the window managers you support.
2. Add an entry at the top of `debian/changelog` with the next build number and
   commit it.
3. Build the packages from a fresh clone, as above.
4. Add all four to the repository that serves `resolute`, for example with
   `reprepro -b <repository> includedeb resolute <package>.deb`. Back the
   repository up first: `reprepro` drops the previous version.
5. Push the source to GitHub. No automation runs there.
6. Check what clients are offered: `sudo apt update && apt-cache policy xfce4-panel`.

## Troubleshooting

**Meson reports `Dependency "…" not found`.**
Run `sudo apt build-dep ./`. `libxfce4windowing` must be at least 4.20.1.

**`apt build-dep` or `dpkg-checkbuilddeps` still complains.**
Run them from the top of the source tree, where `debian/control` is.

**The working tree is full of new files after building packages.**
`dpkg-buildpackage` in your checkout leaves object directories and staging
trees behind. `git clean -ndx` shows them, `git clean -fdx` deletes them,
together with any other untracked file, so read the list first. Building in a
clone avoids it.

**A package build was interrupted and `panel/panel-module.c` shows changes.**
The Debian patch is still applied. `git checkout panel/panel-module.c` undoes it.

**I installed a new build but nothing changed.**
The old panel is still running: `xfce4-panel -r`. If it still looks old, check
`apt-cache policy xfce4-panel` shows the version you expect as installed.

**A dialog shows the old layout after copying in one new plugin.**
The layouts are embedded in the panel and in every built-in plugin, and the
first copy loaded wins. Install the whole build, not a single `.so`.

**The test panel does not start, or my real panel reacts instead.**
It is sharing your D-Bus session. Use `vnc-panel.sh` or `xephyr-panel.sh`, or
wrap the command in `dbus-run-session --`.

**A private-prefix panel has no plugins or default layout.**
It is looking in the system directories. Set `XDG_DATA_DIRS`,
`XDG_CONFIG_DIRS` and `LD_LIBRARY_PATH` as in the Xephyr example.

**`vnc-panel.sh` says there is no VNC password file.**
Run `tightvncpasswd` once, or set `PASSWD_FILE`.

**The switcher features disappeared after `apt upgrade`.**
Ubuntu shipped a newer upstream release, which sorts above this build. Check
with `apt-cache policy xfce4-panel`. Rebase onto it, or hold the packages with
`sudo apt-mark hold xfce4-panel libxfce4panel-2.0-4`.

**Going back to Ubuntu's panel.**

```sh
sudo apt install xfce4-panel=4.20.7-1 libxfce4panel-2.0-4=4.20.7-1
xfce4-panel -r
```

`apt-cache policy xfce4-panel` lists the versions currently on offer.

Problems with the tests have their own list in
[TESTING.md](TESTING.md#troubleshooting).
