#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Installs the film strip plugin and its Kdenlive descriptions for the current
# user. Nothing is written outside your home directory and no root is needed.
#
#   ./install.sh                  copy the files
#   ./install.sh --flatpak-env    also let the Kdenlive Flatpak look for frei0r
#                                 plugins in your home directory
#
# What goes where
#   ~/.frei0r-1/lib/filmstrip.so          the per-user frei0r plugin directory
#   <Kdenlive data dir>/effects/*.xml     Flatpak: ~/.var/app/org.kde.kdenlive/data/kdenlive
#                                         native:  ~/.local/share/kdenlive
#
# The Kdenlive Flatpak starts with FREI0R_PATH=/app/lib/frei0r-1, which hides
# the per-user directory; --flatpak-env adds it with a per-user Flatpak
# override. If the 3D Cube is installed that has been done already. To undo it
# use the 3D Cube's "uninstall.sh --flatpak-env" (never
# "flatpak override --unset-env=FREI0R_PATH": that hides every frei0r effect).
set -eu

APP=org.kde.kdenlive
build="$(cd "$(dirname "$0")" && pwd)/build"
plugin_dir="$HOME/.frei0r-1/lib"
[ -f "$build/filmstrip.so" ] || { echo "build/filmstrip.so is missing - run 'make' first" >&2; exit 1; }

mkdir -p "$plugin_dir"
# under a temporary name first: a running Kdenlive may have the old file mapped
cp "$build/filmstrip.so" "$plugin_dir/.filmstrip.so.new"
mv -f "$plugin_dir/.filmstrip.so.new" "$plugin_dir/filmstrip.so"
echo "Plugin -> $plugin_dir"

flatpak=0
command -v flatpak >/dev/null 2>&1 && flatpak info "$APP" >/dev/null 2>&1 && flatpak=1
install_xml() {
    mkdir -p "$1/effects"
    cp "$build"/kdenlive/effects/*.xml "$1/effects/"
    echo "Kdenlive descriptions -> $1/effects"
}
native="${XDG_DATA_HOME:-$HOME/.local/share}/kdenlive"
[ "$flatpak" = 1 ] && install_xml "$HOME/.var/app/$APP/data/kdenlive"
if command -v kdenlive >/dev/null 2>&1 || [ -d "$native" ] || [ "$flatpak" = 0 ]; then
    install_xml "$native"
fi

status=0
if [ "$flatpak" = 1 ]; then
    default=$(flatpak info --show-metadata "$APP" | sed -n 's/^FREI0R_PATH=//p')
    current=$(flatpak override --user --show "$APP" | sed -n 's/^FREI0R_PATH=//p')
    base=${current:-${default:-/app/lib/frei0r-1}}
    case ":$base:" in
    *":$plugin_dir:"*) ;;
    *)
        if [ "${1:-}" = --flatpak-env ]; then
            flatpak override --user "--env=FREI0R_PATH=$base:$plugin_dir" "$APP"
        else
            echo "The Kdenlive Flatpak does not look in $plugin_dir yet: run this again with --flatpak-env"
            exit 1
        fi
        ;;
    esac
    # a plugin built against a newer C library than the Flatpak's is skipped by MLT without a word
    if (cd "$HOME" && flatpak run --command=melt "$APP" -query filters 2>/dev/null) | grep -q 'frei0r\.filmstrip'; then
        echo "Flatpak: Kdenlive's MLT lists frei0r.filmstrip"
    else
        echo "WARNING: Kdenlive's MLT does not list the plugin although it is installed (built against a newer C library than the Flatpak's?)" >&2
        status=1
    fi
fi
echo "Done. Restart Kdenlive; look for \"3D Film Strip\" in the Effects list."
exit $status
