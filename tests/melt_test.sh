#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# End-to-end check: renders through the MLT that ships with the Kdenlive
# Flatpak, with the freshly built plugin, and looks at the pictures.
# Nothing is installed and no setting is changed. Everything is written to
# build/test-media and build/test-out/melt (which must be under your home
# directory for the Flatpak to see them, on a path without spaces or through
# the link this script makes: ~/.filmstrip-test, removed on exit).
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
link="$HOME/.filmstrip-test"
ln -sfn "$here/build" "$link"
trap 'rm -f "$link"' EXIT
media="$link/test-media"
out="$link/test-out/melt"
[ -f "$link/filmstrip.so" ] || { echo "build the plugin first: make" >&2; exit 2; }
cd "$HOME"

# cmd=melt|ffmpeg run_with <arguments...>
run_with() {
    flatpak run --env=LC_NUMERIC=C "--env=FREI0R_PATH=/app/lib/frei0r-1:$link" --command=$cmd org.kde.kdenlive "$@"
}

mkdir -p "$media"
n=1
for src in "testsrc2=s=1280x720:r=25" "smptehdbars=s=1280x720:r=25" "mandelbrot=s=1280x720:r=25" "rgbtestsrc=s=640x480:r=25"; do
    [ -f "$media/$n.mp4" ] || cmd=ffmpeg run_with -hide_banner -loglevel error -y -f lavfi -i "$src" -t 4 \
        -c:v libx264 -preset ultrafast -crf 16 -pix_fmt yuv420p "$media/$n.mp4"
    n=$((n + 1))
done

rm -rf "$out"
files="resource=$media/1.mp4 producer.resource=$media/2.mp4 filename=$media/3.mp4 av.file=$media/4.mp4"
# render <name> <threads> <filter arguments...>
render() {
    name=$1
    rt=$2
    shift 2
    mkdir -p "$out/$name"
    cmd=melt run_with -profile atsc_1080p_25 color:0x203060ff out=49 -track "$media/1.mp4" out=49 \
        -attach-cut frei0r.filmstrip "$@" -transition qtblend a_track=0 b_track=1 \
        -consumer avformat:"$out/$name/%03d.png" vcodec=png real_time=-"$rt" >"$out/$name.log" 2>&1 ||
        echo "FAIL: melt exited with an error for '$name' (see $out/$name.log)"
}
# shellcheck disable=SC2086
{
    render files1 1 count=4 speed=2 $files
    render files8 8 count=4 speed=2 $files
    render self 1
    render grid 1 source=2 count=12 speed=0 scroll="0=0;49=6" rot_y="0=-50;49=50" rot_z=0
    render missing 1 resource=$media/none.mp4
    render ends 1 repeat=0 count=4 speed=0 scroll="0=-3;49=6" rot_y=0 rot_z=0 size=30 $files
}
cmd=melt run_with -query filter=frei0r.filmstrip >"$out/params.txt" 2>/dev/null
python3 "$here/tests/check_melt.py" "$out" "$link/kdenlive/effects/frei0r_filmstrip.xml"
