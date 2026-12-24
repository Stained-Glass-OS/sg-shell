#!/bin/sh
# kill-check.sh DIR...: no test kills by name or pattern (ledger i1716).
# `pkill -x explorer.exe`, `pkill -f sg-taskbar64`, `killall notepad.exe` reach every such
# process on the machine: two gates killed David's live explorer.exe 21 times in two days
# (2026-12-23). A test ends what it started: by PID, by `pkill -P PID` (its own children),
# by a pattern holding its own temp dir ("$T/..." or "$W/..."), or by name within its own
# prefix (sg_kill_own / sg_own_pids, test/sg-own.sh). Comments are not checked.
# SPDX-License-Identifier: AGPL-3.0-or-later
RC=0
for d in "$@"; do
    for f in $(grep -rlE '(^|[^A-Za-z0-9_-])(pkill|killall)([^A-Za-z0-9_-]|$)' "$d" 2>/dev/null); do
        case "$f" in */sg-own.sh) continue ;; esac
        # the code of each line (its comment cut off at a " #" or a leading "#")
        sed -e 's/^[[:space:]]*#.*//' -e 's/[[:space:]]#.*//' "$f" | grep -nE '(^|[^A-Za-z0-9_-])(pkill|killall)([^A-Za-z0-9_-]|$)' |
        while IFS= read -r line; do
            case "$line" in
                *"pkill -P "*|*"pkill -9 -P "*|*"pkill -KILL -P "*|*"pkill -TERM -P "*) continue ;;
            esac
            # a pattern in the test's own temp dir
            if printf '%s\n' "$line" | grep -qE 'pkill[^|;&]*-f[^|;&]*"?\$\{?(T|W|TMPD|TMPDIR_GATE)\}?/'; then continue; fi
            echo "$f:$line"
        done
    done
done > "${TMPDIR:-/tmp}/kill-check.$$"
if [ -s "${TMPDIR:-/tmp}/kill-check.$$" ]; then
    cat "${TMPDIR:-/tmp}/kill-check.$$"
    echo "kill-check: a test kills by name or pattern: use sg_kill_own NAME (test/sg-own.sh), a PID, pkill -P PID, or a pattern in the test's own temp dir"
    RC=1
fi
rm -f "${TMPDIR:-/tmp}/kill-check.$$"
exit $RC
