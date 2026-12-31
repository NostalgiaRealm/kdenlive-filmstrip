#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Removes what install.sh put into your home directory. The Flatpak's
# FREI0R_PATH override is left alone (the 3D Cube uses it too; its
# uninstall.sh --flatpak-env takes it out). Projects that use the film strip
# will show the effect as missing afterwards.
set -eu
rm -fv "$HOME/.frei0r-1/lib/filmstrip.so"
for d in "$HOME/.var/app/org.kde.kdenlive/data/kdenlive/effects" "${XDG_DATA_HOME:-$HOME/.local/share}/kdenlive/effects"; do
    rm -fv "$d/frei0r_filmstrip.xml" "$d"/filmstrip_gridcell_*.xml
done
