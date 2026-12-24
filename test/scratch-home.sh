# Sourced first by every gate that runs Wine. A prefix links
# C:\users\<user>\Desktop, Documents, Downloads, Music, Pictures, Videos and
# Templates to $HOME's folders, and winemenubuilder writes menu entries and
# desktop files under $HOME: a gate on the real HOME reads, writes and
# deletes the real user's files. So every gate gets a HOME of its own.
# The cache is the gate's too (Disk Cleanup and Storage Sense empty it); a
# gate that keeps downloads across runs names "$SG_REAL_HOME/.cache" itself.
# Python's user packages stay the real home's.
# Gates leave their scratch behind when they are killed, and the gate HOME
# below is never removed (each gate sets its own EXIT trap): 6000 of them,
# 161 GB, in /var/tmp by 2026-11-01. Every gate start takes away what is
# more than a day old -- a gate's HOME and a gate's mktemp directory
# (sg-<name>.XXXXXX) -- so the host never fills up with them.
find "${TMPDIR:-/var/tmp}" -maxdepth 1 -mindepth 1 -type d -mtime +0 \
    \( -name 'sg-gate-home.??????' -o -name 'sg-*.??????' \) ! -name 'sg-lint-tree-*' \
    -exec sh -c 'chmod -R u+w "$1" 2>/dev/null; rm -rf "$1"' _ {} \; 2>/dev/null
if [ -z "${SG_GATE_HOME:-}" ]; then
    SG_REAL_HOME=${HOME:-/nonexistent}
    export SG_REAL_HOME
    export PYTHONUSERBASE="${PYTHONUSERBASE:-$SG_REAL_HOME/.local}"
    SG_GATE_HOME=$(mktemp -d "${TMPDIR:-/var/tmp}/sg-gate-home.XXXXXX") || exit 1
    export SG_GATE_HOME HOME="$SG_GATE_HOME"
    export XDG_CONFIG_HOME="$HOME/.config" XDG_CACHE_HOME="$HOME/.cache" XDG_DATA_HOME="$HOME/.local/share" XDG_DESKTOP_DIR="$HOME/Desktop"
    mkdir -p "$HOME/Desktop" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
    export WINEDLLOVERRIDES="winemenubuilder.exe=d${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}"
    # Nothing a gate runs may reach the person's own session: Wine's Wayland
    # driver connects to $XDG_RUNTIME_DIR/wayland-0 even with WAYLAND_DISPLAY
    # unset (2026-10-06: a printing run reached the host's desktop), and
    # DISPLAY=:0 is the host's X server. A gate starts its own display and
    # gets a runtime directory of its own; SG_REAL_XDG_RUNTIME_DIR keeps the
    # person's for the rare gate that must reach their user services.
    export SG_REAL_XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-}"
    XDG_RUNTIME_DIR="$SG_GATE_HOME/run"
    mkdir -p "$XDG_RUNTIME_DIR" && chmod 700 "$XDG_RUNTIME_DIR"
    export XDG_RUNTIME_DIR
    unset WAYLAND_DISPLAY DISPLAY
fi
# A Windows program that listens tells the firewall (wine-sg 1500), and the firewall asks the
# person on their desktop. A gate's probes must never do that (David 2026-11-21: prompts popped
# up from an agent's gate sweep). Gates that test the notice set their own SG_FIREWALL_NOTIFY.
export SG_FIREWALL_NOTIFY="$SG_GATE_HOME/no-firewall-notify"
# Shut down / Restart from a Windows program (ExitWindowsEx, InitiateSystemShutdown, shutdown.exe) runs
# SG_POWERCTL, else sg-session's /usr/bin/sg-settingsctl, which asks logind -- as the person running the
# gate, that powers off the real PC (David's desktop went down twice, 2026-11-21/22, from shutdown-gate
# in an agent's sweep). A path that does not exist: nothing is run. Gates that test it set their own.
export SG_POWERCTL="$SG_GATE_HOME/no-power-helper"
# The machine's system bus (/run/dbus/system_bus_socket): Wine's Unix side asks it to start
# services (winebth asked for org.bluez and waited 25 s; 2026-12-23, winestack1) and talks to
# logind, NetworkManager and UDisks there. A gate reaches only a bus it starts itself: gates
# that test D-Bus set DBUS_SYSTEM_BUS_ADDRESS to their own bus after sourcing this.
case "${DBUS_SYSTEM_BUS_ADDRESS:-}" in
""|*/run/dbus/*) export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$SG_GATE_HOME/no-system-bus" ;;
esac
# Host sound devices: with no pulse/pipewire in the gate's private runtime dir, Wine's
# ALSA driver opened the host's sound cards directly, so audio gates played on the
# person's speakers or held their device (2026-12-22, winestack1). A config of our own:
# "default" is ALSA's null plugin and no card, hw/plughw or pulse definition exists,
# so nothing names a real card. A gate that needs its own ALSA setup sets
# ALSA_CONFIG_PATH itself after sourcing this. (alsa-lib still opens
# /dev/snd/controlC* when listing cards; netns-run.sh hides /dev/snd as well.)
cat > "$SG_GATE_HOME/alsa-null.conf" <<'SGALSA'
pcm.!null { type null }
pcm.!default { type null }
pcm.!sysdefault { type null }
SGALSA
export ALSA_CONFIG_PATH="$SG_GATE_HOME/alsa-null.conf"
case "${PULSE_SERVER:-}" in */run/user/*) unset PULSE_SERVER ;; esac
# The person's session bus (systemd's unix:path=/run/user/UID/bus) came along in
# DBUS_SESSION_BUS_ADDRESS, and Wine's Unix side uses it: Credential Manager's
# keyring (Secret Service), the media controls (MPRIS), the screen saver
# inhibitor. A census run of PrusaSlicer reached the person's keyring
# (2026-11-24; wine-sg's scratch-home.sh has the same guard). A gate reaches no
# bus but one it starts itself (dbus-run-session, its own dbus-daemon: those
# addresses stay).
case "${DBUS_SESSION_BUS_ADDRESS:-}" in
*/run/user/*|*"${SG_REAL_XDG_RUNTIME_DIR:-/nonexistent}"/*)
    export DBUS_SESSION_BUS_ADDRESS="unix:path=$SG_GATE_HOME/no-session-bus" ;;
esac
# sg_prefix_safe PREFIX: fail when any folder of PREFIX's user profiles
# resolves outside the prefix and the gate's HOME (an old prefix made on the
# real HOME). Gates that reuse a prefix call it before starting Wine.
sg_prefix_safe() {
    _bad=$(find "$1/drive_c/users" -maxdepth 6 -type l 2>/dev/null | while read -r _l; do
        _t=$(readlink -f "$_l")
        case "$_t" in "$SG_GATE_HOME"*|"$1"*) ;; *) echo "$_l -> $_t" ;; esac
    done)
    [ -z "$_bad" ] && return 0
    echo "refusing to run: $1 links outside the gate's home:" >&2
    echo "$_bad" >&2
    return 1
}
# Wine's link to the compositor's control socket (wtsapi32's session state,
# magnification.dll's Magnifier) goes to SG_LOCK_CONTROL, else the session's
# own socket under /run/stained-glass-seat -- the person's live compositor: a
# gate's Magnifier would magnify their screen. A gate reaches only a compositor
# of its own (it sets SG_LOCK_CONTROL after this, to its socket).
case "${SG_LOCK_CONTROL:-}" in
"$SG_GATE_HOME"/*|/var/tmp/*|/tmp/*) ;;
*) export SG_LOCK_CONTROL="$SG_GATE_HOME/no-compositor-control.sock" ;;
esac
# sg_own_pids / sg_kill_own NAME: this gate's own Wine processes by name -- never
# pkill/pgrep by name or pattern, which reach the person's desktop (sg-own.sh)
SG_OWN_SH=$(CDPATH='' cd -- "$(dirname -- "$0")" 2>/dev/null && pwd)/sg-own.sh
if [ -f "$SG_OWN_SH" ]; then export SG_OWN_SH; . "$SG_OWN_SH"; fi
# sg_kill_prefix PREFIX: kill every process of this user still running in
# PREFIX (by WINEPREFIX, by PID). "wineserver -k" kills nothing once the
# server is gone, and a gate that crashes it on purpose, or a server killed by
# a timeout, leaves its winedevice.exe and services orphaned. Three such
# winedevice.exe stopped reading the system bus and filled it with systemd's
# signals until the bus stopped reading systemd (2026-11-27; 72 orphans, 35
# hours old). Gates call it in their cleanup after "-k", before deleting PREFIX.
sg_kill_prefix() {
    [ -n "${1:-}" ] || return 0
    for _sg_p in /proc/[0-9]*; do
        [ -O "$_sg_p" ] || continue
        _sg_wp=$({ tr '\0' '\n' < "$_sg_p/environ"; } 2>/dev/null | sed -n 's/^WINEPREFIX=//p')
        [ "$_sg_wp" = "$1" ] && kill -9 "${_sg_p#/proc/}" 2>/dev/null
    done
    return 0
}
