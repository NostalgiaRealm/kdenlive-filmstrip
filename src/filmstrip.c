/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * filmstrip - several clips as a strip of film in 3D that scrolls past, as a
 * frei0r filter (MLT filter frei0r.filmstrip).
 *
 * The strip is drawn flat into one picture (film, sprocket holes, the clips),
 * and that picture is put on a flat card by the 3D Cube renderer
 * (kdenlive-cube3d/src/c3d_render.c), which gives perspective, filtering and
 * antialiasing. The same renderer scales the clips into their frames.
 *
 * The card only holds the stretch of film around the middle of the view. Its
 * frames sit at fixed places in the picture; scrolling moves the card itself
 * along the strip by the fraction of a frame and swaps the pictures when a
 * whole frame has passed, so nothing is ever resampled twice.
 *
 * Parameter values are plain numbers (degrees, percent, clips), not frei0r's
 * 0..1, and the file parameters have borrowed names: see the top of
 * kdenlive-cube3d/src/cube3d.c for both.
 */
#include <frei0r.h>

#include "c3d_media.h"
#include "c3d_render.h"

#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NUM_FILES 6
#define MAX_CELLS 12
#define MAX_COUNT 24
#define MIN_SLOTS 15 /* frames on the card, odd */
#define FADE 2.0      /* frames over which each end of the card fades out */
#define MAX_SLOTS 41

/* proportions of 35 mm film, in strip heights */
#define PICTURE_H 0.686
#define GAP 0.057
#define HOLE_PITCH 0.1357
#define HOLE_W 0.080
#define HOLE_H 0.057
#define HOLE_Y 0.085 /* centre of a hole, from the edge of the film */
#define HOLE_R 0.014

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

enum { SRC_FILES = 0, SRC_GRID_3X2, SRC_GRID_4X3, SRC_LAST = SRC_GRID_4X3 };

enum {
    P_COUNT,
    P_SOURCE,
    P_SPEED,
    P_REPEAT,
    P_FILM_COLOR,
    P_QUALITY,
    P_SCROLL,
    P_ROT_Y,
    P_ROT_X,
    P_ROT_Z,
    P_POS_X,
    P_POS_Y,
    P_POS_Z,
    P_SIZE,
    P_FOV,
    P_OPACITY,
    P_SHADING,
    P_FILE_1, /* the files stay together */
    P_FILE_2,
    P_FILE_3,
    P_FILE_4,
    P_FILE_5,
    P_FILE_6,
    P_NUM
};

typedef struct
{
    const char *name;
    int type;
    double def;
    const char *explanation;
} param_desc;

static const param_desc PARAMS[P_NUM] = {
    [P_COUNT] = {"count", F0R_PARAM_DOUBLE, 6, "Number of clips in the strip (1-24)"},
    [P_SOURCE] = {"source", F0R_PARAM_DOUBLE, SRC_FILES,
                  "Where the clips come from: 0 = the files (the clip itself when none is set), "
                  "1 = the clip read as a 3 x 2 grid, 2 = as a 4 x 3 grid"},
    [P_SPEED] = {"speed", F0R_PARAM_DOUBLE, 0.5,
                 "Clips passing per second, added to scroll; negative runs the other way"},
    [P_REPEAT] = {"repeat", F0R_PARAM_BOOL, 1, "After the last clip the first one follows again"},
    [P_FILM_COLOR] = {"film_color", F0R_PARAM_COLOR, 0, "Colour of the film"},
    [P_QUALITY] = {"quality", F0R_PARAM_DOUBLE, 1, "0 = draft, 1 = good, 2 = best"},
    [P_SCROLL] = {"scroll", F0R_PARAM_DOUBLE, 0,
                  "Which clip is in the middle: 0 = the first, 1 = the second, and so on"},
    [P_ROT_Y] = {"rot_y", F0R_PARAM_DOUBLE, 35, "Turn in degrees; positive brings the left end closer"},
    [P_ROT_X] = {"rot_x", F0R_PARAM_DOUBLE, 0, "Tip in degrees; positive tips the top towards the viewer"},
    [P_ROT_Z] = {"rot_z", F0R_PARAM_DOUBLE, -8, "Roll in degrees; positive is clockwise"},
    [P_POS_X] = {"pos_x", F0R_PARAM_DOUBLE, 0, "Percent of the frame width; positive is right"},
    [P_POS_Y] = {"pos_y", F0R_PARAM_DOUBLE, 0, "Percent of the frame height; positive is down"},
    [P_POS_Z] = {"pos_z", F0R_PARAM_DOUBLE, 0, "Percent of the frame height; positive is away from the viewer"},
    [P_SIZE] = {"size", F0R_PARAM_DOUBLE, 45, "Height of the film in percent of the frame height"},
    [P_FOV] = {"fov", F0R_PARAM_DOUBLE, 50, "Field of view in degrees (1-160); larger gives stronger perspective"},
    [P_OPACITY] = {"opacity", F0R_PARAM_DOUBLE, 100, "Opacity of the strip in percent"},
    [P_SHADING] = {"shading", F0R_PARAM_DOUBLE, 30, "Percent; how much the strip darkens as it turns away"},
    /* names MLT keeps absolute across saving a project */
    [P_FILE_1] = {"resource", F0R_PARAM_STRING, 0, "File 1: a video or image file"},
    [P_FILE_2] = {"producer.resource", F0R_PARAM_STRING, 0, "File 2"},
    [P_FILE_3] = {"filename", F0R_PARAM_STRING, 0, "File 3"},
    [P_FILE_4] = {"av.file", F0R_PARAM_STRING, 0, "File 4"},
    [P_FILE_5] = {"av.filename", F0R_PARAM_STRING, 0, "File 5"},
    [P_FILE_6] = {"filter.resource", F0R_PARAM_STRING, 0, "File 6"},
};

typedef struct
{
    int w, h;
    double v[P_NUM];
    f0r_param_color_t film_color;
    char *file[NUM_FILES];        /* never NULL */
    c3d_media *media[NUM_FILES];  /* opened when first needed */
    c3d_texture *ftex[NUM_FILES]; /* last picture of each file ... */
    uint64_t fserial[NUM_FILES];  /* ... and which picture that is */
} strip_t;

int f0r_init(void)
{
    return 1;
}

void f0r_deinit(void)
{
}

void f0r_get_plugin_info(f0r_plugin_info_t *info)
{
    info->name = "3D Film Strip";
    info->plugin_type = F0R_PLUGIN_TYPE_FILTER;
    info->explanation = "Shows several clips as a strip of film in 3D that scrolls past";
    info->author = "NostalgiaRealm";
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = P_NUM;
}

void f0r_get_param_info(f0r_param_info_t *info, int index)
{
    if (index < 0 || index >= P_NUM)
        return;
    info->name = PARAMS[index].name;
    info->type = PARAMS[index].type;
    info->explanation = PARAMS[index].explanation;
}

static void drop_file(strip_t *c, int i)
{
    c3d_texture_destroy(c->ftex[i]);
    c->ftex[i] = NULL;
    c->fserial[i] = 0;
    c3d_media_release(c->media[i]);
    c->media[i] = NULL;
}

void f0r_destruct(f0r_instance_t instance)
{
    strip_t *c = instance;
    if (!c)
        return;
    for (int i = 0; i < NUM_FILES; i++) {
        drop_file(c, i);
        free(c->file[i]);
    }
    free(c);
}

f0r_instance_t f0r_construct(unsigned int width, unsigned int height)
{
    strip_t *c = calloc(1, sizeof(*c));
    if (!c)
        return NULL;
    c->w = (int) width;
    c->h = (int) height;
    for (int i = 0; i < P_NUM; i++)
        c->v[i] = PARAMS[i].def;
    c->film_color.r = c->film_color.g = c->film_color.b = 0.07f;
    for (int i = 0; i < NUM_FILES; i++)
        if (!(c->file[i] = strdup(""))) {
            f0r_destruct(c);
            return NULL;
        }
    return c;
}

void f0r_set_param_value(f0r_instance_t instance, f0r_param_t param, int index)
{
    strip_t *c = instance;
    if (!c || !param || index < 0 || index >= P_NUM)
        return;
    if (PARAMS[index].type == F0R_PARAM_COLOR) {
        c->film_color = *(const f0r_param_color_t *) param;
    } else if (PARAMS[index].type == F0R_PARAM_STRING) {
        int i = index - P_FILE_1;
        const char *s = *(const f0r_param_string *) param;
        if (!s)
            s = "";
        if (!strncmp(s, "file://", 7))
            s += 7;
        char *copy = strcmp(s, c->file[i]) ? strdup(s) : NULL;
        if (copy) {
            drop_file(c, i);
            free(c->file[i]);
            c->file[i] = copy;
        }
    } else {
        c->v[index] = *(const double *) param;
    }
}

void f0r_get_param_value(f0r_instance_t instance, f0r_param_t param, int index)
{
    strip_t *c = instance;
    if (!c || !param || index < 0 || index >= P_NUM)
        return;
    if (PARAMS[index].type == F0R_PARAM_COLOR)
        *(f0r_param_color_t *) param = c->film_color;
    else if (PARAMS[index].type == F0R_PARAM_STRING)
        *(f0r_param_string *) param = c->file[index - P_FILE_1];
    else
        *(double *) param = c->v[index];
}

/* ------------------------------------------------------------------ */

static double num(double v, double lo, double hi)
{
    return !(v > lo) ? lo : (v > hi ? hi : v); /* NaN becomes lo */
}

static uint8_t to_byte(float v)
{
    return v <= 0.0f ? 0 : (v >= 1.0f ? 255 : (uint8_t) (v * 255.0f + 0.5f));
}

/* Renders may run on several threads at once (MLT keeps one instance per
 * thread); share the cores between them instead of each taking all. */
static int active_renders = 0;

static int thread_budget(int active)
{
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    int n = cpus < 1 ? 1 : (cpus > 64 ? 64 : (int) cpus);
    n /= active > 0 ? active : 1;
    return n < 1 ? 1 : n;
}

/* one clip being scaled into its frame of the film */
typedef struct
{
    c3d_scene scene;
    uint8_t *dst;
    int stride, w, h, threads;
    pthread_t tid;
    int started;
} pic_job;

static void *pic_main(void *arg)
{
    pic_job *j = arg;
    c3d_render(&j->scene, j->dst, j->stride, j->w, j->h, j->threads);
    return NULL;
}

/* punches a rounded hole centred on (cx, cy) into the film, antialiased */
static void punch(uint8_t *img, int iw, int ih, double cx, double cy, double hw, double hh, double r)
{
    for (int y = (int) (cy - hh - 1); y <= (int) (cy + hh + 1); y++)
        for (int x = (int) (cx - hw - 1); x <= (int) (cx + hw + 1); x++) {
            if (x < 0 || y < 0 || x >= iw || y >= ih)
                continue;
            double qx = fabs(x + 0.5 - cx) - (hw - r), qy = fabs(y + 0.5 - cy) - (hh - r);
            double ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0;
            double dist = sqrt(ax * ax + ay * ay) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - r;
            double keep = num(dist + 0.5, 0.0, 1.0); /* 0 inside the hole */
            uint8_t *a = img + ((size_t) y * iw + x) * 4 + 3;
            *a = (uint8_t) (*a * keep + 0.5);
        }
}

static void render(strip_t *c, double time, const uint8_t *in, uint8_t *out)
{
    const int W = c->w, H = c->h;
    if (!in || !out || W <= 0 || H <= 0)
        return;
    if (!isfinite(time))
        time = 0.0;
    memset(out, 0, (size_t) W * H * 4);

    const double aspect = (double) W / (double) H;
    const double hs = num(c->v[P_SIZE], 1.0, 1000.0) / 100.0; /* film height in frame heights */
    const int count = (int) num(c->v[P_COUNT] + 0.5, 1.0, MAX_COUNT);
    const int source = (int) num(c->v[P_SOURCE] + 0.5, 0.0, SRC_LAST);
    const int quality = (int) num(c->v[P_QUALITY] + 0.5, 0.0, C3D_QUALITY_BEST);
    const int repeat = c->v[P_REPEAT] > 0.5;
    const int cols = source == SRC_GRID_4X3 ? 4 : 3, rows = source == SRC_GRID_4X3 ? 3 : 2;
    const uint8_t film[4] = {to_byte(c->film_color.r), to_byte(c->film_color.g), to_byte(c->film_color.b), 255};

    /* the strip picture: TH pixels high, every frame ("slot") pitch pixels wide */
    const int TH = (int) num(hs * H, 48.0, 800.0);
    const int ph = (int) (PICTURE_H * TH), pw = (int) (ph * aspect + 0.5);
    const int gap = (int) (GAP * TH + 0.5), pitch = pw + gap;
    const double pitch_u = (double) pitch / TH; /* in film heights */
    int slots = (int) (aspect / (hs * pitch_u) + 2.0 * FADE) + 4;
    slots = (int) num(slots | 1, MIN_SLOTS, MAX_SLOTS);
    const int TW = slots * pitch;

    double p = c->v[P_SCROLL] + c->v[P_SPEED] * time;
    if (!isfinite(p))
        p = 0.0;
    if (repeat)
        p = fmod(p, count); /* keeps the numbers small on long clips */
    const double mid = floor(p + 0.5), frac = p - mid; /* slot in the middle of the card */
    const int first = (int) mid - slots / 2;

    const int threads = thread_budget(__atomic_add_fetch(&active_renders, 1, __ATOMIC_RELAXED));
    uint8_t *img = malloc((size_t) TW * TH * 4);
    uint8_t *tile = malloc((size_t) pitch * TH * 4);
    if (!img || !tile) {
        free(img);
        free(tile);
        __atomic_sub_fetch(&active_renders, 1, __ATOMIC_RELAXED);
        return;
    }
    for (int i = 0; i < pitch * TH; i++)
        memcpy(tile + (size_t) i * 4, film, 4);
    int holes = (int) (pitch_u / HOLE_PITCH + 0.5);
    for (int k = 0; k < holes; k++) {
        double cx = (k + 0.5) * pitch / holes;
        punch(tile, pitch, TH, cx, HOLE_Y * TH, HOLE_W * TH / 2, HOLE_H * TH / 2, HOLE_R * TH);
        punch(tile, pitch, TH, cx, (1.0 - HOLE_Y) * TH, HOLE_W * TH / 2, HOLE_H * TH / 2, HOLE_R * TH);
    }

    /* which of the six files are set */
    int files[NUM_FILES], nfiles = 0;
    for (int i = 0; i < NUM_FILES; i++)
        if (c->file[i][0])
            files[nfiles++] = i;

    /* Every picture is scaled into the first frame that shows it, by the
     * renderer and all of them at once, then copied to the other frames. */
    pic_job job[MAX_CELLS];
    int njobs = 0;
    int home[MAX_CELLS];                  /* frame a picture is scaled into, by file or cell number */
    int shows[MAX_SLOTS];                 /* file or cell number per frame, -1 = no film there */
    c3d_texture *tin[MAX_CELLS] = {NULL}; /* made for this frame: the clip or its grid cells */
    for (int i = 0; i < MAX_CELLS; i++)
        home[i] = -1;
    const int px0 = gap / 2, py0 = (TH - ph) / 2;
#define PICTURE(slot) (img + ((size_t) py0 * TW + (size_t) (slot) * pitch + px0) * 4)

    for (int s = 0; s < slots; s++) {
        int clip = first + s;
        uint8_t *dst = img + (size_t) s * pitch * 4;
        if (repeat)
            clip = ((clip % count) + count) % count;
        shows[s] = -1;
        if (clip < 0 || clip >= count) { /* past the end of the film */
            for (int y = 0; y < TH; y++)
                memset(dst + (size_t) y * TW * 4, 0, (size_t) pitch * 4);
            continue;
        }
        for (int y = 0; y < TH; y++)
            memcpy(dst + (size_t) y * TW * 4, tile + (size_t) y * pitch * 4, (size_t) pitch * 4);
        int k = source != SRC_FILES ? clip % (cols * rows) : (nfiles ? files[clip % nfiles] : 0);
        shows[s] = k;
        if (home[k] >= 0)
            continue;
        home[k] = s;

        pic_job *j = &job[njobs++];
        c3d_scene_defaults(&j->scene);
        j->scene.size = 1.0; /* the front of a flat, frame-shaped box fills the picture exactly */
        j->scene.depth = 0.0;
        j->scene.shade = 0.0;
        j->scene.shape = C3D_SHAPE_FRAME_H;
        j->scene.quality = quality;
        j->scene.bg_mode = C3D_BG_COLOR;
        memcpy(j->scene.bg_color, film, 4);
        j->dst = PICTURE(s);
        j->stride = TW * 4;
        j->w = pw;
        j->h = ph;
        c3d_face *face = &j->scene.face[C3D_FACE_FRONT];
        if (source == SRC_FILES && nfiles) {
            if (!c->media[k])
                c->media[k] = c3d_media_acquire(c->file[k]);
            c3d_texture *t = NULL;
            int r = c3d_media_texture(c->media[k], time, W, H, &c->fserial[k], &t);
            if (r != 0) { /* a new picture, or none */
                c3d_texture_destroy(c->ftex[k]);
                c->ftex[k] = r > 0 ? t : NULL;
                if (r < 0)
                    c->fserial[k] = 0;
            }
            face->tex = c->ftex[k];
        } else if (source == SRC_FILES) {
            face->tex = tin[k] = c3d_texture_create(in, W * 4, W, H, 0, 0, W, H, 0);
        } else {
            /* a cell holds a whole frame squeezed into it; stay a pixel clear
             * of the neighbours, which were blended along the borders */
            int x0 = (k % cols) * W / cols + 1, x1 = (k % cols + 1) * W / cols - 1;
            int y0 = (k / cols) * H / rows + 1, y1 = (k / cols + 1) * H / rows - 1;
            face->tex = tin[k] = c3d_texture_create(in, W * 4, W, H, x0, y0, x1 - x0, y1 - y0, aspect);
        }
        if (!face->tex) { /* a file that cannot be shown: a red frame */
            face->solid = 1;
            memcpy(face->color, (const uint8_t[4]){150, 25, 25, 255}, 4);
        }
    }
    for (int i = 0; i < njobs; i++) {
        job[i].threads = threads / njobs > 0 ? threads / njobs : 1;
        job[i].started = i > 0 && pthread_create(&job[i].tid, NULL, pic_main, &job[i]) == 0;
        if (!job[i].started)
            pic_main(&job[i]);
    }
    for (int i = 0; i < njobs; i++)
        if (job[i].started)
            pthread_join(job[i].tid, NULL);
    for (int s = 0; s < slots; s++)
        if (shows[s] >= 0 && home[shows[s]] != s)
            for (int y = 0; y < ph; y++)
                memcpy(PICTURE(s) + (size_t) y * TW * 4, PICTURE(home[shows[s]]) + (size_t) y * TW * 4,
                       (size_t) pw * 4);

    /* fade the ends of the card out, so that the film has no visible end
     * however far it reaches into the distance */
    for (int x = 0; x < TW; x++) {
        double u = fabs((x + 0.5) / pitch - 0.5 * slots - frac); /* frames from the middle of the view */
        double keep = num((0.5 * slots - 0.5 - u) / FADE, 0.0, 1.0);
        if (keep < 1.0)
            for (int y = 0; y < TH; y++) {
                uint8_t *a = img + ((size_t) y * TW + x) * 4 + 3;
                *a = (uint8_t) (*a * keep + 0.5);
            }
    }

    c3d_texture *strip = c3d_texture_create(img, TW * 4, TW, TH, 0, 0, TW, TH, (double) TW / TH);
    free(img);
    free(tile);
    if (strip) {
        c3d_scene s;
        c3d_scene_defaults(&s);
        s.rot_x = c->v[P_ROT_X];
        s.rot_y = c->v[P_ROT_Y];
        s.rot_z = c->v[P_ROT_Z];
        s.size = slots * pitch_u * hs / aspect; /* a "fit" picture is as wide as the face */
        s.depth = 0.0;
        s.fov = c->v[P_FOV];
        s.shade = c->v[P_SHADING] / 100.0;
        s.opacity = c->v[P_OPACITY] / 100.0;
        s.shape = C3D_SHAPE_FRAME_H;
        s.fit = C3D_FIT_FIT;
        s.quality = quality;
        s.face[C3D_FACE_FRONT].tex = strip; /* from behind it shows through, mirrored like real film */

        /* move the card along its own length by the fraction of a frame:
         * first column of the renderer's rotation (roll * tip * turn) */
        double ax = s.rot_x * M_PI / 180.0, ay = s.rot_y * M_PI / 180.0, az = -s.rot_z * M_PI / 180.0;
        double shift = -frac * pitch_u * hs;
        double dx = cos(az) * cos(ay) - sin(az) * sin(ax) * sin(ay);
        double dy = sin(az) * cos(ay) + cos(az) * sin(ax) * sin(ay);
        double dz = -cos(ax) * sin(ay);
        s.pos_x = c->v[P_POS_X] / 100.0 + shift * dx / aspect;
        s.pos_y = c->v[P_POS_Y] / 100.0 - shift * dy;
        s.pos_z = c->v[P_POS_Z] / 100.0 - shift * dz;

        c3d_render(&s, out, W * 4, W, H, threads);
        c3d_texture_destroy(strip);
    }
    for (int i = 0; i < MAX_CELLS; i++)
        c3d_texture_destroy(tin[i]);
    __atomic_sub_fetch(&active_renders, 1, __ATOMIC_RELAXED);
}

void f0r_update(f0r_instance_t instance, double time, const uint32_t *inframe, uint32_t *outframe)
{
    if (instance)
        render(instance, time, (const uint8_t *) inframe, (uint8_t *) outframe);
}
