# sg-own.sh: find or end a gate's OWN Wine processes by name, never anyone else's.
# Sourced by scratch-home.sh (so every gate has it), and by scripts a gate writes
# and runs on their own (". \"$SG_OWN_SH\"").
#
# A name or pattern (pkill -x explorer.exe, pkill -f syswow64) matches every such
# process on the machine: shellrestart-gate and signin-startup-gate killed David's
# live explorer.exe 21 times in two days (2026-12-23), notepad gates would have
# closed his Notepad. A process is the gate's only when it is this user's and its
# environment names exactly this gate's WINEPREFIX.
#
#   sg_own_pids NAME [TEXT]    the PIDs: program NAME (explorer.exe; matched with
#                              the path's last part, either slash, any case, or the
#                              kernel's name), command line holding TEXT if given
#   sg_kill_own [-SIG] NAME [TEXT]   send SIG (default TERM) to them; 0 if any
# WINEPREFIX must be set (an empty one matches nothing).
sg_own_pids() {
    _so_name=$(printf '%s' "${1:-}" | tr 'A-Z' 'a-z'); _so_text=${2:-}
    [ -n "$_so_name" ] && [ -n "${WINEPREFIX:-}" ] || return 0
    for _so_p in /proc/[0-9]*; do
        [ -O "$_so_p" ] || continue
        _so_wp=$({ tr '\0' '\n' < "$_so_p/environ"; } 2>/dev/null | sed -n 's/^WINEPREFIX=//p' | head -n 1)
        [ "$_so_wp" = "$WINEPREFIX" ] || continue
        _so_cmd=$({ tr '\0' ' ' < "$_so_p/cmdline"; } 2>/dev/null)
        _so_a0=$({ tr '\0' '\n' < "$_so_p/cmdline"; } 2>/dev/null | head -n 1 | sed 's,.*[/\\],,' | tr 'A-Z' 'a-z')
        _so_comm=$(tr 'A-Z' 'a-z' < "$_so_p/comm" 2>/dev/null)
        [ "$_so_a0" = "$_so_name" ] || [ "$_so_comm" = "$(printf '%.15s' "$_so_name")" ] || continue
        if [ -n "$_so_text" ]; then
            case "$_so_cmd" in *"$_so_text"*) ;; *) continue ;; esac
        fi
        echo "${_so_p#/proc/}"
    done
    return 0
}
sg_kill_own() {
    _so_sig=-TERM
    case "${1:-}" in -*) _so_sig=$1; shift ;; esac
    _so_pids=$(sg_own_pids "$@")
    [ -n "$_so_pids" ] || return 1
    # shellcheck disable=SC2086
    kill "$_so_sig" $_so_pids 2>/dev/null
    return 0
}
