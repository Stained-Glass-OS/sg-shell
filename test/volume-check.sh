#!/bin/sh
. "$(dirname "$0")/scratch-home.sh"
# Gate for the taskbar's volume icon (sg-volume): what it says for each state
# of the sound server -- an output at 40%, muted, none at all, the server not
# answering -- read from its --dump; the Volume Mixer (--dump-mixer, and what
# its sliders and mute buttons ask for: --mixer-set, --mixer-mute). A stand-in sg-settingsctl answers as the
# real one does (SINK lines, then OK).
set -u
HERE=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
WINE_DIR="${SG_WINE_DIR:-/opt/wine-sg}"
EXE="${SG_VOLUME_EXE:-$HERE/build/sg-volume64.exe}"
RC=0
pass() { echo "PASS  $*"; }
fail() { echo "FAIL  $*"; RC=1; }
[ -x "$WINE_DIR/bin/wine" ] && [ -f "$EXE" ] || { echo "SKIP: wine-sg or $EXE missing"; exit 77; }
T=$(mktemp -d /var/tmp/sg-volume-check.XXXXXX)
# shellcheck disable=SC2317
cleanup() { WINEPREFIX="$T/pfx" "$WINE_DIR/bin/wineserver" -k 2>/dev/null; sg_kill_prefix "$T/pfx"; rm -rf "$T"; }
trap cleanup EXIT INT TERM
export WINEPREFIX="$T/pfx" WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml=;winemenubuilder.exe=d'
unset DISPLAY
"$WINE_DIR/bin/wine" wineboot -i >/dev/null 2>&1
cp "$EXE" "$T/sg-volume64.exe"
cat > "$T/settingsctl" <<EOF
#!/bin/sh
# the last two arguments are --out FILE
for a; do out=\$a; done
mode=\$(cat "$T/mode")
{
    printf '%s\n' "\$*" >> "$T/calls"
    case \$mode in
        one)   printf 'SINK alsa_output.pci.analog-stereo\tyes\t40\tno\tSpeakers (Built-in Audio)\nSOURCE alsa_input.pci\tyes\t100\tno\tMicrophone\nOK\n' ;;
        two)   printf 'SINK hdmi\tno\t70\tno\tHDMI Output\nSINK speakers\tyes\t25\tyes\tSpeakers (Built-in Audio)\nOK\n' ;;
        none)  printf 'OK\n' ;;
        down)  printf 'ERROR failed pactl: Connection refused\n' ;;
        mix)   case "\$1 \$2" in
                   "sound apps") printf 'APP 86\t79\tno\t4242\tspotify.exe\nAPP 91\t100\tyes\t5151\tFirefox\nOK\n' ;;
                   *) printf 'SINK alsa_output.pci.analog-stereo\tyes\t40\tno\tSpeakers (Built-in Audio)\nOK\n' ;;
               esac ;;
    esac
} > "\$out.tmp" && mv "\$out.tmp" "\$out"
EOF
chmod 755 "$T/settingsctl"
dump() { echo "$1" > "$T/mode"; SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" --dump 2>&1 | tr -d '\r' | grep -E '^(VOLUME|TIP)'; }

out=$(dump one); echo "$out" | sed 's/^/      /'
[ "$out" = "VOLUME 40 on 1-outputs
TIP Speakers (Built-in Audio): 40%" ] && pass "an output at 40%: the icon says so, as Windows words it" || fail "one: $out"
out=$(dump two); echo "$out" | sed 's/^/      /'
[ "$out" = "VOLUME 25 muted 2-outputs
TIP Speakers (Built-in Audio): muted" ] && pass "two outputs: the default one is shown, and muted" || fail "two: $out"
out=$(dump none); echo "$out" | sed 's/^/      /'
[ "$out" = "VOLUME none no-device
TIP No audio output device is installed" ] && pass "no output: Windows' words for it" || fail "none: $out"
out=$(dump down); echo "$out" | sed 's/^/      /'
[ "$out" = "VOLUME none failed
TIP The sound service is not responding" ] && pass "the sound server down: said, not a silent blank" || fail "down: $out"
grep -q '^sound --out ' "$T/calls" && pass "it asks sg-settingsctl, as Settings' Sound page does" || fail "calls: $(cat "$T/calls")"

# --- the Volume Mixer: the output and each program playing, their sliders and mute buttons ------
# (sg-volume --mixer; a Windows program's slider is its audio session's volume, wine-sg 9416)
echo mix > "$T/mode"
mixer() { SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" "$@" 2>&1 | tr -d '\r' | grep -E '^MIX'; }
out=$(mixer --dump-mixer); echo "$out" | sed 's/^/      /'
[ "$out" = "MIXER 40 on Speakers (Built-in Audio)
MIXAPP 0 79 on spotify
MIXAPP 1 100 muted Firefox" ] && pass "the mixer: the output, then each program playing with its volume and mute" || fail "mixer: $out"
: > "$T/calls"; mixer --mixer-set 0 50 >/dev/null
grep -q '^sound app-volume 86 50 --out ' "$T/calls" && pass "a program's slider sets its stream's volume" || fail "mixer slider: $(cat "$T/calls")"
: > "$T/calls"; mixer --mixer-set 1 30 >/dev/null
grep -q '^sound app-volume 91 30 --out ' "$T/calls" && grep -q '^sound app-mute 91 no --out ' "$T/calls" \
    && pass "moving a muted program's slider unmutes it, as on Windows" || fail "mixer slider on a muted program: $(cat "$T/calls")"
: > "$T/calls"; mixer --mixer-mute 0 yes >/dev/null
grep -q '^sound app-mute 86 yes --out ' "$T/calls" && pass "a program's mute button mutes its stream" || fail "mixer mute: $(cat "$T/calls")"
: > "$T/calls"; mixer --mixer-set -1 60 >/dev/null
grep -q '^sound volume sink alsa_output.pci.analog-stereo 60 --out ' "$T/calls" && pass "the output's slider sets the output's volume" \
    || fail "mixer output slider: $(cat "$T/calls")"

# --- a second click on the icon closes the flyout, not flickers it (David 2026-09-29) ----------
# The click's mouse-down deactivates the flyout (it hides) before the icon's
# button-up arrives; without the reopen guard the icon reopened it.
MINGW="${MINGW64:-x86_64-w64-mingw32-gcc}"
if command -v Xvfb >/dev/null && command -v "$MINGW" >/dev/null; then
    "$MINGW" -O2 -municode -o "$T/fly-poke.exe" "$HERE/test/sg-fly-poke.c" 2>/dev/null
    # the --dump runs above left a wineserver whose desktop has no display; start clean
    "$WINE_DIR/bin/wineserver" -k 2>/dev/null; "$WINE_DIR/bin/wineserver" -w 2>/dev/null
    Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display" >/dev/null 2>&1 & XP=$!
    i=0; while [ ! -s "$T/display" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    echo one > "$T/mode"
    DISPLAY=":$(cat "$T/display")" SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" >"$T/vol.log" 2>&1 & VP=$!
    out=$(WINEPREFIX="$T/pfx" DISPLAY=":$(cat "$T/display")" "$WINE_DIR/bin/wine" "$T/fly-poke.exe" SgVolumeTray SgVolumeFlyout 2>/dev/null | tr -d '\r')
    kill "$VP" "$XP" 2>/dev/null
    [ "$out" = "shown=1 after=0" ] && pass "a second click on the icon closes the flyout (no flicker reopen)" \
        || { fail "flyout second click: $out (want shown=1 after=0)"; sed 's/^/      vol: /' "$T/vol.log" | head -5; }
    # --- the chime: a volume change from the flyout (a key, the wheel, the
    # slider let go) plays it, after the change (David 2026-10-02; mutant
    # NO_CHIME)
    "$MINGW" -O2 -municode -o "$T/vol-key.exe" "$HERE/test/sg-vol-key.c" 2>/dev/null
    Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display2" >/dev/null 2>&1 & XP=$!
    i=0; while [ ! -s "$T/display2" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    : > "$T/calls"
    DISPLAY=":$(cat "$T/display2")" SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" >"$T/vol.log" 2>&1 & VP=$!
    WINEPREFIX="$T/pfx" DISPLAY=":$(cat "$T/display2")" "$WINE_DIR/bin/wine" "$T/vol-key.exe" >/dev/null 2>&1
    kill "$VP" "$XP" 2>/dev/null
    v=$(grep -n '^sound volume sink' "$T/calls" | head -1 | cut -d: -f1)
    c=$(grep -n '^sound chime' "$T/calls" | head -1 | cut -d: -f1)
    [ -n "$v" ] && [ -n "$c" ] && [ "$c" -gt "$v" ] && pass "a volume change from the flyout chimes, after the change" \
        || fail "no chime after the change: $(tr '\n' '|' < "$T/calls")"
    # --- the media keys no program took reach the session's player (sg-settingsctl
    # media, MPRIS) through sg-volume's shell hook; Browser Back is not one of them
    # (mutant MEDIA_PLAY_ONLY: Pause is dropped)
    "$MINGW" -O2 -municode -o "$T/media-key.exe" "$HERE/test/sg-media-key.c" 2>/dev/null
    Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display3" >/dev/null 2>&1 & XP=$!
    i=0; while [ ! -s "$T/display3" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    : > "$T/calls"
    DISPLAY=":$(cat "$T/display3")" SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" >"$T/vol.log" 2>&1 & VP=$!
    WINEPREFIX="$T/pfx" DISPLAY=":$(cat "$T/display3")" "$WINE_DIR/bin/wine" "$T/media-key.exe" >/dev/null 2>&1
    kill "$VP" "$XP" 2>/dev/null
    m=$(grep '^media ' "$T/calls" | sed 's/ --out.*//' | tr '\n' '|')
    [ "$m" = "media play-pause|media next|media pause|" ] \
        && pass "the media keys no program took go to the session's player (Play/Pause, Next, Pause; not Browser Back)" \
        || fail "media keys: '$m' (want media play-pause|media next|media pause|)"
    # --- sndvol.exe (wine-sg's system32 name hands off to sg-sndvol, App Paths): no
    # switch opens the Volume Mixer, -f the running icon's flyout, as Windows' sndvol
    # (mutant SNDVOL_ALWAYS_MIXER: -f opens the mixer)
    SNDVOL="${SG_SNDVOL_EXE:-$HERE/build/sg-sndvol64.exe}"
    if [ -f "$SNDVOL" ] && command -v xdotool >/dev/null; then
        cp "$SNDVOL" "$T/sg-sndvol64.exe"
        out=$(SG_SNDVOL_DUMP=1 "$WINE_DIR/bin/wine" "$T/sg-sndvol64.exe" -m 120 2>&1 | tr -d '\r' | grep '^SNDVOL')
        [ "$out" = "SNDVOL mixer" ] && pass "sndvol -m: the Volume Mixer" || fail "sndvol -m: '$out'"
        Xvfb -displayfd 3 -screen 0 1024x768x24 -nolisten tcp 3>"$T/display4" >/dev/null 2>&1 & XP=$!
        i=0; while [ ! -s "$T/display4" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
        D4=":$(cat "$T/display4")"
        echo mix > "$T/mode"
        DISPLAY=$D4 SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-volume64.exe" >"$T/vol.log" 2>&1 & VP=$!
        sleep 4
        DISPLAY=$D4 SG_SETTINGSCTL="$T/settingsctl" timeout 20 "$WINE_DIR/bin/wine" "$T/sg-sndvol64.exe" -f 3934 >/dev/null 2>&1 & FP=$!
        sleep 3
        fly=$(DISPLAY=$D4 xdotool search --onlyvisible --name '^Volume$' 2>/dev/null | wc -l)
        mixw=$(DISPLAY=$D4 xdotool search --onlyvisible --name '^Volume Mixer' 2>/dev/null | wc -l)
        [ "$fly" -ge 1 ] && [ "$mixw" = 0 ] && pass "sndvol -f opens the icon's volume flyout" \
            || fail "sndvol -f: flyout windows $fly, mixer windows $mixw (want >=1, 0)"
        DISPLAY=$D4 SG_SETTINGSCTL="$T/settingsctl" "$WINE_DIR/bin/wine" "$T/sg-sndvol64.exe" >/dev/null 2>&1 & SP=$!
        i=0; mixw=0; while [ "$mixw" = 0 ] && [ $i -lt 30 ]; do sleep 0.5; i=$((i + 1))
            mixw=$(DISPLAY=$D4 xdotool search --onlyvisible --name '^Volume Mixer' 2>/dev/null | wc -l); done
        [ "$mixw" -ge 1 ] && pass "sndvol (no switch) opens the Volume Mixer" || { fail "sndvol: no Volume Mixer window"; for w in $(DISPLAY=$D4 xdotool search --onlyvisible --name . 2>/dev/null); do echo "      window: $(DISPLAY=$D4 xdotool getwindowname $w)"; done; }
        kill "$SP" "$FP" "$VP" 2>/dev/null
        "$WINE_DIR/bin/wineserver" -k 2>/dev/null
        kill "$XP" 2>/dev/null
    else
        echo "SKIP  sndvol (no $SNDVOL or xdotool)"
    fi
else
    echo "SKIP  flyout second-click, chime and media keys (no Xvfb or mingw)"
fi
[ "$RC" = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$RC"
