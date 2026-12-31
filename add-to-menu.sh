#!/bin/sh
# Linux: add BloodCell with its icon to the applications menu of this user, or take it out again.
#   sh add-to-menu.sh            add
#   sh add-to-menu.sh --remove   remove
# Only two files are involved. A file of the same name that is not ours is left alone.
set -eu
cd "$(dirname "$0")"
fail() { echo "ERROR: $*" >&2; exit 1; }

[ -n "${HOME:-}" ] || fail "HOME is not set."
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/BloodCell.desktop"
icon="$data/icons/hicolor/scalable/apps/BloodCell.svg"
program="$HOME/.local/bin/BloodCell"
exists() { [ -e "$1" ] || [ -L "$1" ]; }
ours_entry() { [ -f "$entry" ] && [ ! -L "$entry" ] && grep -qx 'X-BloodCell-Entry=true' "$entry"; }
ours_icon() { [ -f "$icon" ] && [ ! -L "$icon" ] && cmp -s assets/BloodCell.svg "$icon"; }

case "${1:-}" in
--remove)
    if ours_entry; then rm "$entry"; echo "Removed: $entry"; elif exists "$entry"; then echo "Not ours, left alone: $entry"; fi
    if ours_icon; then rm "$icon"; echo "Removed: $icon"; elif exists "$icon"; then echo "Not ours, left alone: $icon"; fi
    exit 0 ;;
"") ;;
*) fail "unknown argument: $1" ;;
esac

[ -f assets/BloodCell.svg ] || fail "assets/BloodCell.svg not found. Keep this script in the project folder."
[ -x "$program" ] || fail "$program not found. Build it first: sh build-and-run.sh"
case "$program" in *[\"\`\$\\%]*) fail "this home folder's name cannot be used in a menu entry." ;; esac
if exists "$entry" && ! ours_entry; then fail "$entry already exists and is not ours."; fi
if exists "$icon" && ! ours_icon; then fail "$icon already exists and is not ours."; fi

mkdir -p "$(dirname "$entry")" "$(dirname "$icon")"
cp assets/BloodCell.svg "$icon"
cat > "$entry" <<END
[Desktop Entry]
Type=Application
Name=BloodCell
Comment=See everything. Touch nothing.
Comment[ru]=Просмотр занятого места на дисках
Comment[fr]=Visualisation de l’espace disque
Exec="$program"
Icon=BloodCell
Terminal=false
Categories=System;Utility;
StartupWMClass=BloodCell
X-BloodCell-Entry=true
END
echo "Added: $entry"
echo "Added: $icon"
