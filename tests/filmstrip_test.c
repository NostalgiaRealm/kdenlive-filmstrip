/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Self-check of the film strip plugin, driven through its frei0r calls
 * (no MLT, so no file clips).
 *
 *   filmstrip_test <outdir>
 *
 * Writes <name>_<w>x<h>.rgba pictures for looking at (convert them with
 * kdenlive-cube3d/tests/topng.py) and runs numeric checks. Exit status is the
 * number of failed checks.
 */
#include <frei0r.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 960, H = 540 };
static const uint8_t CELL[6][3] = {{230, 30, 30}, {30, 200, 30}, {40, 60, 230},
                                   {230, 220, 30}, {220, 40, 220}, {30, 210, 220}};
static uint32_t in[W * H], out[W * H], ref[W * H];
static f0r_instance_t fs;
static int failures = 0;
static const char *outdir;

#define CHECK(cond, ...) \
    do { \
        if (!(cond)) { \
            failures++; \
            printf("FAIL: "); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

static void set(const char *name, double value)
{
    f0r_plugin_info_t pi;
    f0r_get_plugin_info(&pi);
    for (int i = 0; i < pi.num_params; i++) {
        f0r_param_info_t info;
        f0r_get_param_info(&info, i);
        if (!strcmp(info.name, name)) {
            f0r_set_param_value(fs, &value, i);
            return;
        }
    }
    CHECK(0, "no parameter %s", name);
}

static const uint8_t *px(int x, int y)
{
    return (const uint8_t *) &out[y * W + x];
}

/* which cell colour is at (x, y): 0-5, -1 transparent, -2 something else */
static int cell_at(int x, int y)
{
    const uint8_t *p = px(x, y);
    if (p[3] < 8)
        return -1;
    for (int k = 0; k < 6; k++)
        if (p[3] > 247 && abs(p[0] - CELL[k][0]) < 12 && abs(p[1] - CELL[k][1]) < 12 && abs(p[2] - CELL[k][2]) < 12)
            return k;
    return -2;
}

static void shot(const char *name, double time)
{
    char path[1024];
    f0r_update(fs, time, in, out);
    snprintf(path, sizeof(path), "%s/%s_%dx%d.rgba", outdir, name, W, H);
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(out, 4, W * H, f);
        fclose(f);
    }
}

/* mean absolute difference between out and ref, all channels */
static double diff(void)
{
    double sum = 0;
    const uint8_t *a = (const uint8_t *) out, *b = (const uint8_t *) ref;
    for (int i = 0; i < W * H * 4; i++)
        sum += abs(a[i] - b[i]);
    return sum / (W * H * 4);
}

int main(int argc, char **argv)
{
    outdir = argc > 1 ? argv[1] : ".";
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint8_t *c = CELL[(y * 2 / H) * 3 + x * 3 / W];
            in[y * W + x] = c[0] | c[1] << 8 | c[2] << 16 | 0xff000000u;
        }
    fs = f0r_construct(W, H);

    /* the look out of the box, with the clip itself in every frame */
    shot("default", 0.7);
    CHECK(cell_at(W / 2, H / 2) == -2 || cell_at(W / 2, H / 2) >= 0, "default: nothing in the middle");
    CHECK(cell_at(W / 2, 4) == -1, "default: not transparent above the strip");

    /* flat on, so that places can be worked out */
    set("source", 1);
    set("speed", 0);
    set("rot_y", 0);
    set("rot_z", 0);
    set("shading", 0);
    set("size", 40);
    for (int clip = 0; clip < 8; clip++) {
        set("scroll", clip);
        shot("flat", 0);
        CHECK(cell_at(W / 2, H / 2) == clip % 6, "scroll %d: cell %d in the middle", clip, cell_at(W / 2, H / 2));
    }
    set("scroll", 0);
    shot("flat", 0);
    double film = 0.40 * H, pitch = film * (0.686 * W / H + 0.057); /* about: the plugin rounds to pixels */
    CHECK(cell_at(W / 2 + (int) pitch, H / 2) == 1, "second clip is not one frame to the right");
    CHECK(cell_at(W / 2 - (int) pitch, H / 2) == 5, "last clip is not one frame to the left (endless)");
    CHECK(cell_at(W / 2, H / 2 - (int) (film / 2) - 3) == -1, "not transparent just above the film");
    int y_holes = H / 2 - (int) (film / 2 - 0.085 * film);
    int n = 0, was = 0; /* count the holes along the top row over one frame */
    for (int x = W / 2 - (int) (pitch / 2); x < W / 2 + (int) (pitch / 2); x++) {
        int hole = px(x, y_holes)[3] < 128;
        n += hole && !was;
        was = hole;
    }
    CHECK(n == 9 || n == 10, "%d sprocket holes over one frame, expected 9", n);
    const uint8_t *band = px(W / 2, H / 2 + (int) (film * 0.48));
    CHECK(band[3] == 255 && band[0] < 40, "film edge is not dark and solid");

    set("speed", 0.5);
    shot("flat", 4.0); /* 0.5 clips a second for 4 s */
    CHECK(cell_at(W / 2, H / 2) == 2, "speed: cell %d in the middle after two clips", cell_at(W / 2, H / 2));
    set("speed", 0);

    set("count", 2);
    set("scroll", 3);
    shot("flat", 0);
    CHECK(cell_at(W / 2, H / 2) == 1, "count 2: fourth frame shows cell %d", cell_at(W / 2, H / 2));
    set("repeat", 0);
    shot("flat", 0);
    CHECK(cell_at(W / 2, H / 2) == -1, "film with an end: not empty past the last clip");
    set("scroll", 1);
    shot("ends", 0);
    CHECK(cell_at(W / 2, H / 2) == 1 && cell_at(W / 2 + (int) pitch, H / 2) == -1, "film with an end: wrong end");
    set("repeat", 1);
    set("count", 6);

    /* scrolling must be continuous where the card swaps its pictures */
    set("rot_y", 40);
    set("rot_x", 15);
    set("rot_z", 20);
    set("pos_z", 30);
    set("scroll", 2.4999);
    shot("swap_before", 0);
    memcpy(ref, out, sizeof(ref));
    set("scroll", 2.5001);
    shot("swap_after", 0);
    CHECK(diff() < 0.05, "jump of %.3f where the card swaps pictures", diff());
    set("scroll", 2.6);
    shot("swap_moved", 0);
    CHECK(diff() > 0.5, "the strip does not move");

    /* from behind: still there */
    set("rot_y", 150);
    shot("behind", 0);
    CHECK(cell_at(W / 2, H / 2) != -1, "nothing to see from behind");

    f0r_destruct(fs);
    printf("%d failed\n", failures);
    return failures;
}
