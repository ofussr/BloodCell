#!/bin/sh
# Build and run BloodCell on Linux. Neither step needs root.
set -eu
cd "$(dirname "$0")"
fail() { echo "ERROR: $*" >&2; echo "BloodCell was not launched." >&2; exit 1; }

[ -f package.blood ] || fail "package.blood not found. Keep this script in the project folder."
command -v blood >/dev/null 2>&1 || fail "blood not found in PATH. Install Blood 0.0.26, see BUILD.md."
[ -n "${HOME:-}" ] || fail "HOME is not set."

# Not into the project folder: a flash drive may forbid running programs.
out="$HOME/.local/bin/BloodCell"
mkdir -p "$HOME/.local/bin"

blood pkg lock || fail "blood pkg lock failed."
blood build bloodcell.main -o "$out" || fail "the build failed, see the messages above."
echo "Built: $out"
exec "$out"
