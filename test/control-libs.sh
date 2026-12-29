#!/bin/sh
# The libraries Settings and Control Panel (src/control/*.c) are linked with, as the Makefile has them: a gate that
# builds a mutant of them uses these. Copies of the list went stale, the mutants did not build, and displaykeep-check
# and rotation-check tested nothing.
#   LIBS=$(sh test/control-libs.sh)
exec env -u MAKEFLAGS -u MAKELEVEL make -s --no-print-directory -C "$(dirname "$0")/.." control-libs
