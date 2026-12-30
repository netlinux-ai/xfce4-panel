#!/bin/bash
# Build xfce4-panel from scratch and test it in a dedicated TightVNC desktop.
#
# Runs entirely on the machine it is started on (intended: a shell on `dev`):
#   ~/xfce4-panel/tests/vnc/run.sh
#
# Needs no X server or user: everything happens on a virtual VNC display.
#
# Steps: copy the tracked source files to a fresh work dir, meson setup,
# ninja, ninja install into a private prefix, then for each suite start
# Xtightvnc + window manager + panel with a throwaway HOME and password (via
# vnc-panel.sh) and run tests/vnc/test_<suite>.py against that display.
# Exit status is 0 if every suite passed.
#
# Environment:
#   TEST_DISPLAY  X display number for the test server (default 77)
#   WORK_DIR      work directory (default: new ~/panel-vnc-test.XXXXXX)
#   SUITES        suites to run (default "panel pager matrix behaviour")
#   MATRIX        only matrix/behaviour cases whose name contains one of these words
#   PANEL_WM      xfwm4 (default) or the path of an openbox binary
#   ARTIFACTS     screenshots and logs (default tests/vnc/artifacts)
#   COVERAGE=1    build with gcov and report line/branch coverage of the
#                 workspace switcher to ARTIFACTS/coverage (needs gcov)
#   KEEP=1        leave the VNC desktop and work dir up afterwards, so you
#                 can connect and look (connection details are printed)
#   SKIP_BUILD=1  reuse WORK_DIR's existing build/install (needs WORK_DIR)
#   JOBS          make parallelism (default: nproc)
#   PYTHON_OVERRIDE  python3 to try first for the tests (must import Xlib)
#
# Needs: the build dependencies in debian/control, plus tightvncserver,
# xfwm4, dbus-x11, xauth, python3-xlib, python3-gi, gir1.2-atspi-2.0, at-spi2-core, wmctrl, xterm, imagemagick.

set -eu

SRC_DIR=$(cd "$(dirname "$0")/../.." && pwd)
TEST_DISPLAY=${TEST_DISPLAY:-77}
JOBS=${JOBS:-$(nproc)}
KEEP=${KEEP:-0}
SKIP_BUILD=${SKIP_BUILD:-0}
COVERAGE=${COVERAGE:-0}
SUITES=${SUITES:-panel pager matrix behaviour}
PANEL_WM=${PANEL_WM:-xfwm4}
ARTIFACTS=$(realpath -m "${ARTIFACTS:-$SRC_DIR/tests/vnc/artifacts}")

step() { printf '\n==> %s\n' "$*"; }
die()  { echo "FAIL: $*" >&2; exit 1; }

[ -e "/tmp/.X11-unix/X$TEST_DISPLAY" ] && die "display :$TEST_DISPLAY already in use (set TEST_DISPLAY)"

if [ -n "${WORK_DIR:-}" ]; then
    mkdir -p "$WORK_DIR"
else
    [ "$SKIP_BUILD" = 1 ] && { echo "SKIP_BUILD needs WORK_DIR" >&2; exit 2; }
    WORK_DIR=$(mktemp -d "$HOME/panel-vnc-test.XXXXXX")
fi
WORK_DIR=$(cd "$WORK_DIR" && pwd)
BUILD_SRC=$WORK_DIR/src
PREFIX=$WORK_DIR/prefix
TEST_HOME=$WORK_DIR/home
PASSWD_FILE=$WORK_DIR/vnc-passwd
RFB_PORT=$((5900 + TEST_DISPLAY))

stop_desktop() {
    DISPLAY_NUM=$TEST_DISPLAY TEST_HOME=$TEST_HOME PASSWD_FILE=$PASSWD_FILE \
        PANEL_PREFIX=$PREFIX "$BUILD_SRC/vnc-panel.sh" stop >/dev/null 2>&1 || true
}
cleanup() {
    status=$?
    [ "$KEEP" = 1 ] || stop_desktop
    exit $status
}
trap cleanup EXIT

for tool in Xtightvnc tightvncpasswd wmctrl xterm import "$PANEL_WM"; do
    command -v "$tool" >/dev/null || die "$tool not installed"
done

# The tests need python3-xlib. A PATH python3 (e.g. a conda env) may lack it,
# so use the first candidate that can import Xlib; fail before building if none can.
PYTHON=""
for cand in "${PYTHON_OVERRIDE:-}" python3 /usr/bin/python3; do
    [ -n "$cand" ] && command -v "$cand" >/dev/null || continue
    if "$cand" -c 'import Xlib' 2>/dev/null; then PYTHON=$cand; break; fi
done
[ -n "$PYTHON" ] || die "no python3 with Xlib found (install python3-xlib, or set PYTHON_OVERRIDE)"
echo "tests will use $PYTHON"

if [ "$SKIP_BUILD" != 1 ]; then
    step "Copying tracked source to $BUILD_SRC"
    rm -rf "$BUILD_SRC" "$PREFIX"
    mkdir -p "$BUILD_SRC"
    git -C "$SRC_DIR" ls-files -z | rsync -a0 --files-from=- "$SRC_DIR/" "$BUILD_SRC/"

    step "Building (log: $WORK_DIR/build.log)"
    (
        cd "$BUILD_SRC"
        meson setup build --prefix="$PREFIX" --libdir=lib --sysconfdir="$PREFIX/etc" \
            $([ "$COVERAGE" = 1 ] && echo -Db_coverage=true)
        ninja -C build -j"$JOBS"
        ninja -C build install
    ) > "$WORK_DIR/build.log" 2>&1 || { tail -n 40 "$WORK_DIR/build.log" >&2; die "build failed (see $WORK_DIR/build.log)"; }
    echo "build ok"
else
    [ -x "$PREFIX/bin/xfce4-panel" ] || die "SKIP_BUILD set but $PREFIX/bin/xfce4-panel missing"
    # still refresh the helper scripts from the working tree
    cp "$SRC_DIR/vnc-panel.sh" "$BUILD_SRC/vnc-panel.sh"
fi

# Each suite gets its own fresh desktop, with a fixed layout of built-in
# plugins only, so results do not depend on the host's /etc/xdg default.
VNC_PW=$(tr -dc 'a-z0-9' < /dev/urandom | head -c8)
printf '%s\n' "$VNC_PW" | tightvncpasswd -f > "$PASSWD_FILE"
chmod 600 "$PASSWD_FILE"
export DISPLAY_NUM=$TEST_DISPLAY TEST_HOME PASSWD_FILE PANEL_PREFIX=$PREFIX PANEL_WM
mkdir -p "$ARTIFACTS"
# counters accumulate across suites; start this run from zero
[ "$COVERAGE" = 1 ] && find "$BUILD_SRC/build" -name '*.gcda' -delete

rc=0
for suite in $SUITES; do
    case "$suite" in
        panel) config=xfce4-panel.xml ;;
        pager|matrix|behaviour) config=xfce4-panel-pager.xml ;;
        *) die "unknown suite '$suite' (panel, pager, matrix, behaviour)" ;;
    esac
    [ "$KEEP" = 1 ] || stop_desktop
    rm -rf "$TEST_HOME"
    mkdir -p "$TEST_HOME/.config/xfce4/xfconf/xfce-perchannel-xml"
    cp "$SRC_DIR/tests/vnc/$config" \
        "$TEST_HOME/.config/xfce4/xfconf/xfce-perchannel-xml/xfce4-panel.xml"

    step "Running suite '$suite' on TightVNC desktop :$TEST_DISPLAY ($PANEL_WM)"
    "$BUILD_SRC/vnc-panel.sh" start >/dev/null
    set +e
    DISPLAY=":$TEST_DISPLAY" VNC_PANEL="$BUILD_SRC/vnc-panel.sh" ARTIFACTS="$ARTIFACTS" \
        SESSION_LOG="$TEST_HOME/run/session.log" \
        "$PYTHON" -I "$SRC_DIR/tests/vnc/test_$suite.py" \
        $(case "$suite" in matrix|behaviour) echo "${MATRIX:-}" ;; esac)
    suite_rc=$?
    set -e
    cp "$TEST_HOME/run/session.log" "$ARTIFACTS/$suite-session.log"
    [ "$suite_rc" = 0 ] || rc=$suite_rc
    [ "$KEEP" = 1 ] && break    # leave the first failing or only desktop up
    stop_desktop
    sleep 1
done

if [ "$COVERAGE" = 1 ]; then
    step "Workspace switcher coverage (annotated sources in $ARTIFACTS/coverage)"
    rm -rf "$ARTIFACTS/coverage"
    mkdir -p "$ARTIFACTS/coverage"
    gcda=$(find "$BUILD_SRC/build/plugins/pager" -name '*.gcda')
    [ -n "$gcda" ] || die "COVERAGE=1 but no counters were written (was the build made with COVERAGE=1?)"
    (
        cd "$BUILD_SRC/build"
        # shellcheck disable=SC2086
        gcov -b -r -s "$BUILD_SRC" $gcda > "$ARTIFACTS/coverage/summary.txt"
        mv ./*.gcov "$ARTIFACTS/coverage/"
    )
    grep -A3 "^File .*plugins/pager/" "$ARTIFACTS/coverage/summary.txt"
fi

echo "screenshots and logs: $ARTIFACTS"
if [ "$KEEP" = 1 ]; then
    echo "KEEP=1: desktop :$TEST_DISPLAY left running (VNC password: $VNC_PW); stop with:"
    echo "  DISPLAY_NUM=$TEST_DISPLAY TEST_HOME=$TEST_HOME PASSWD_FILE=$PASSWD_FILE PANEL_PREFIX=$PREFIX $BUILD_SRC/vnc-panel.sh stop"
elif [ "$rc" = 0 ]; then
    rm -rf "$WORK_DIR"
else
    echo "work dir kept for inspection: $WORK_DIR"
fi
exit $rc
