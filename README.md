# 3D Film Strip for Kdenlive

An effect for Kdenlive that shows several clips as a strip of film in 3D, with sprocket holes, that
scrolls past. You set how many clips the strip holds and how fast it runs; the strip can be turned,
tipped, rolled, moved and resized with keyframes. The area around the strip, and the holes, are
transparent, so tracks below show through.

It is a [frei0r](https://frei0r.dyne.org/) filter (`filmstrip`, MLT name `frei0r.filmstrip`) plus
Kdenlive XML descriptions. The 3D drawing and the reading of files are done by the sources of
[3D Cube](https://github.com/NostalgiaRealm/kdenlive-cube3d), unchanged. Written against
Kdenlive 26.12 / MLT 7 (Flathub Flatpak).

## Install a release

Download `kdenlive-filmstrip-<version>-linux-x86_64.tar.gz` from the releases page on
[GitHub](https://github.com/NostalgiaRealm/kdenlive-filmstrip/releases) or
[GitLab](https://gitlab.com/Nostalgia_Realm/kdenlive-filmstrip/-/releases), unpack it and run
`./install.sh --flatpak-env` (Kdenlive from Flathub) or `./install.sh` (distribution package)
in the unpacked folder. Nothing needs to be compiled.

## Build and install

Needs a C compiler, make and python3. The 3D Cube sources come along as the git submodule
`cube3d`, so clone with `--recursive` (or run `git submodule update --init` afterwards). The
source archives GitHub and GitLab make do not contain it: with those, use
`make CUBE3D=/path/to/kdenlive-cube3d`.

```sh
git clone --recursive https://github.com/NostalgiaRealm/kdenlive-filmstrip
cd kdenlive-filmstrip
make
./install.sh --flatpak-env    # Kdenlive from Flathub
./install.sh                  # Kdenlive from your distribution's packages
```

Everything goes into your home directory (see the top of `install.sh`); `./uninstall.sh` removes it.
Restart Kdenlive afterwards.

## Using it in Kdenlive

Effects → search "3D Film Strip" → drag it onto a clip. Out of the box every frame of the film shows
that clip, and the strip runs at one clip every two seconds.

**The clips on the strip**
- *Files:* pick a video or image under *File 1 … File 6*. The strip shows them in that order.
- *Timeline clips (up to 12):* make a sequence, put the clips on separate tracks and give each the
  helper effect **3D Film Strip: grid cell (3 x 2)** or **(4 x 3)** with a different cell. Use that
  sequence as a clip, put 3D Film Strip on it and set *Clips come from* to the same grid. This way
  the frames are ordinary timeline clips: trimmed, with their own effects, in sync.

**How many, and how fast**
- *Clips in the strip* (1–24): how many clips the film holds. With fewer files or cells than that,
  they are used again in the same order.
- *Speed*: clips passing the middle per second (0.5 = one clip every two seconds, negative = the
  other way). No keyframes needed.
- *Scroll*: which clip is in the middle (0 = the first). Keyframe it for your own pace, with
  *Speed* at 0. Speed and Scroll add up.
- *Endless strip*: on, the first clip follows the last. Off, the film has a beginning and an end:
  keyframe *Scroll* from below 0 to above the number of clips to let it pass completely.

## Parameters

In Kdenlive these are the labels; the names in brackets are the MLT property names.

| Parameter | Meaning |
|---|---|
| Clips in the strip (`count`) | 1–24 |
| Clips come from (`source`) | 0 files (the clip itself when none is set) · 1 the clip as a 3 × 2 grid · 2 as a 4 × 3 grid |
| Speed (`speed`) | Clips per second, −20 … 20 |
| Endless strip (`repeat`) | 1 / 0 |
| Film colour (`film_color`) | |
| Quality (`quality`) | 0 draft · 1 good · 2 best |
| Scroll (`scroll`) | Clip in the middle; keyframable, as are all rows below |
| Rotate Y / X / Z (`rot_y`, `rot_x`, `rot_z`) | Degrees. Y: positive brings the left end closer. X: positive tips the top towards you. Z: clockwise. From behind the film shows mirrored, as real film does. |
| Position X / Y (`pos_x`, `pos_y`) | Percent of the frame width / height; right and down are positive |
| Distance (`pos_z`) | Percent of the frame height; positive is away from you |
| Size (`size`) | Height of the film in percent of the frame height |
| Perspective (`fov`) | Field of view, 1–160° |
| Opacity, Shading (`opacity`, `shading`) | Shading darkens the strip as it turns away |
| Files | `resource`, `producer.resource`, `filename`, `av.file`, `av.filename`, `filter.resource` |

With `melt`:

```sh
LC_NUMERIC=C melt clip.mp4 -attach-cut frei0r.filmstrip count=3 speed=1 \
    resource=a.mp4 producer.resource=b.mp4 filename=c.mp4
```

## Good to know

- The film has the proportions of 35 mm film; its frames have the shape of the project and
  pictures of another shape are cropped to fill them.
- The strip is drawn for 7 frames either side of the middle (more when it is small) and fades out
  over the last two. Seen at a steep angle it therefore ends in the distance.
- The strip is flat: it cannot bend or wave.
- Files are video only (no sound), run on the clip's own time (so does *Speed*: a clip whose start
  was trimmed away has already scrolled) and loop. A file that cannot be read shows as a red frame.
  Project files are not accepted, and file names must not contain `=` or `;`. The reasons are in
  the 3D Cube README, section "Good to know".
- At 1920 × 1080 one picture takes about 50 ms on the machine it was written on.

## Tests

```sh
make check            # the plugin through its frei0r calls: order of the clips, speed, the two
                      # ends, sprocket holes, smooth scrolling where the pictures are swapped
tests/melt_test.sh    # through the Kdenlive Flatpak's melt: file clips, grids, a missing file,
                      # a film with ends, 1 against 8 render threads, parameter names in the XML
```

Neither installs anything or changes a setting.

GPL-2.0-or-later (see `COPYING`).
