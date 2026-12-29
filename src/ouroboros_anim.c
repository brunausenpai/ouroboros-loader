/* Ouroboros 2.0 (DEV38) — Clean, tremor-free 60fps Intro & Loading Animation.
 * Preserves the exact original Ouroboros emblem (4 denoised native layers),
 * Swiss Hardware "OUROBOROS" wordmark, and modern slim crimson loading bar
 * on Deep OLED Black (#050608).
 */
#include "include/opl.h"
#include "include/renderman.h"
#include "include/modern_ui.h"
#include "include/ouroboros_anim.h"
#include "include/ouroboros_layers.h"
#include "include/ouroboros_wordmark.h"
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include <zlib.h>

#define TWO_PI_F 6.28318530717958647692f

extern unsigned char ouroboros_layers[];

static GSTEXTURE texSerpent;  /* 256x256 CT32 */
static GSTEXTURE texHex;      /* 128x128 CT32 */
static GSTEXTURE texWingL;    /* 128x128 CT32, pivoted at (64,64) */
static GSTEXTURE texWingR;    /* 128x128 CT32, pivoted at (64,64) */
static GSTEXTURE texWordmark; /* 400x60  CT32 Swiss Hardware OUROBOROS */

static int layersReady = 0;
static int introStarted = 0;
static clock_t introStart;

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float easeOutCubic(float t)
{
    t = clampf(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

static int allocLayerTex(GSTEXTURE *t, int w, int h)
{
    memset(t, 0, sizeof(*t));
    t->Mem = memalign(128, (size_t)w * (size_t)h * 4);
    if (!t->Mem) return 0;
    memset(t->Mem, 0, (size_t)w * (size_t)h * 4);
    t->Width = w;
    t->Height = h;
    t->PSM = GS_PSM_CT32;
    t->Filter = GS_FILTER_LINEAR;
    t->Delayed = 1;
    return 1;
}

static void freeLayerTex(GSTEXTURE *t)
{
    if (t->Mem) {
        rmUnloadTexture(t);
        free(t->Mem);
    }
    memset(t, 0, sizeof(*t));
}

static int decodeAlphaLayer(int layerIdx, GSTEXTURE *t, int size)
{
    const unsigned char *p = ouroboros_layers + ouroborosLayerOffsets[layerIdx];
    const unsigned char *end = ouroboros_layers + ouroborosLayerOffsets[layerIdx + 1];
    u32 *out = (u32 *)t->Mem;
    int total = size * size;
    int pos = 0;
    while (p + 2 <= end && pos < total) {
        int count = p[0];
        unsigned char a = p[1];
        p += 2;
        if (!count || count > total - pos) return 0;
        u32 px = a ? (0x00FFFFFFu | ((u32)a << 24)) : 0u;
        for (int i = 0; i < count; i++) out[pos++] = px;
    }
    return pos == total;
}

static int decodeWordmark(void)
{
    if (!allocLayerTex(&texWordmark, OURO_WM_W, OURO_WM_H)) return 0;
    uLongf expected = (uLongf)OURO_WM_W * (uLongf)OURO_WM_H * 4;
    uLongf actual = expected;
    if (uncompress((Bytef *)texWordmark.Mem, &actual, ouroborosWordmarkZ, sizeof(ouroborosWordmarkZ)) != Z_OK ||
        actual != expected) {
        freeLayerTex(&texWordmark);
        return 0;
    }
    return 1;
}

static int ensureLayers(void)
{
    if (layersReady) return 1;
    if (!allocLayerTex(&texSerpent, 256, 256) || !allocLayerTex(&texHex, 128, 128) ||
        !allocLayerTex(&texWingL, 128, 128) || !allocLayerTex(&texWingR, 128, 128)) {
        ouroborosAnimationEnd();
        return 0;
    }
    if (!decodeAlphaLayer(0, &texSerpent, 256) ||
        !decodeAlphaLayer(1, &texHex, 128) ||
        !decodeAlphaLayer(2, &texWingL, 128) ||
        !decodeAlphaLayer(3, &texWingR, 128) ||
        !decodeWordmark()) {
        ouroborosAnimationEnd();
        return 0;
    }
    layersReady = 1;
    return 1;
}

static unsigned int elapsedMs(void)
{
    if (!introStarted) {
        introStart = clock();
        introStarted = 1;
    }
    unsigned int ticks = (unsigned int)clock() - (unsigned int)introStart;
    return (unsigned int)((unsigned long long)ticks * 1000ULL / CLOCKS_PER_SEC);
}

static u64 modTint(int r, int g, int b, int alpha)
{
    if (alpha < 0) alpha = 0;
    if (alpha > 128) alpha = 128;
    return GS_SETREG_RGBA(r / 2, g / 2, b / 2, alpha);
}

static void drawOuroborosClean(int cx, int cy, int size, float serpentAngle, float wingFlap, u64 tint)
{
    int sw = rmWideScale(size);
    int sh = size;
    int hw = rmWideScale(size / 2);
    int hh = size / 2;

    rmDrawRotatedPixmap(&texSerpent, cx - sw / 2, cy - sh / 2, sw, sh, serpentAngle, tint);
    rmDrawRotatedPixmap(&texHex, cx - hw / 2, cy - hh / 2, hw, hh, 0.0f, tint);

    int dxL = ((OURO_WING_L_PX - 128) * sw) / 256;
    int dxR = ((OURO_WING_R_PX - 128) * sw) / 256;
    int dyW = ((OURO_WING_L_PY - 128) * sh) / 256;

    rmDrawRotatedPixmap(&texWingL, cx + dxL - hw / 2, cy + dyW - hh / 2, hw, hh, wingFlap, tint);
    rmDrawRotatedPixmap(&texWingR, cx + dxR - hw / 2, cy + dyW - hh / 2, hw, hh, -wingFlap, tint);
}

static void getOuroborosAccentRgb(int *r, int *g, int *b)
{
    u64 acc = modernUIAccentColor(0);
    *r = (int)(acc & 255);
    *g = (int)((acc >> 8) & 255);
    *b = (int)((acc >> 16) & 255);
}

void ouroborosDrawBadge(int x, int y, int size, int alpha)
{
    if (!ensureLayers()) return;
    if (size <= 0) size = 24;
    int ar, ag, ab;
    getOuroborosAccentRgb(&ar, &ag, &ab);
    float sec = (float)elapsedMs() * 0.001f;
    float ang = fmodf(sec * 0.55f, TWO_PI_F);
    float flap = 0.055f * sinf(sec * 2.2f);
    drawOuroborosClean(x, y, size, ang, flap, modTint(ar, ag, ab, alpha));
}

void ouroborosDrawAnimation(int x, int y, int size, int aligned, int alpha)
{
    if (!ensureLayers()) return;
    if (size <= 0) size = 48;

    int ar, ag, ab;
    getOuroborosAccentRgb(&ar, &ag, &ab);
    float sec = (float)elapsedMs() * 0.001f;
    float ang = fmodf(sec * 1.15f, TWO_PI_F);
    float flap = 0.07f * sinf(sec * 2.8f);

    int sw = rmWideScale(size);
    int sh = size;
    int cx = x, cy = y;
    if (aligned & ALIGN_HCENTER) cx = x;
    else if (aligned & ALIGN_RIGHT) cx = x - sw / 2;
    else cx = x + sw / 2;
    if (aligned & ALIGN_VCENTER) cy = y;
    else if (aligned & ALIGN_BOTTOM) cy = y - sh / 2;
    else cy = y + sh / 2;

    drawOuroborosClean(cx, cy, size, ang, flap, modTint(ar, ag, ab, alpha));
}

void ouroborosDrawEclipse(int alpha)
{
    if (!ensureLayers()) return;

    int ar, ag, ab;
    getOuroborosAccentRgb(&ar, &ag, &ab);
    float ms = (float)elapsedMs();
    float sec = ms * 0.001f;

    /* Pure Deep OLED Black canvas (no top/bottom white bars) */
    rmDrawRect(0, 0, 640, 480, GS_SETREG_RGBA(5, 6, 8, alpha));

    /* Pure, smooth opacity fade-in (zero scale bounce, zero jitter) */
    float fadeIn = easeOutCubic(ms / 650.0f);
    float textIn = easeOutCubic((ms - 240.0f) / 580.0f);

    float serpentAngle = fmodf(sec * 0.85f, TWO_PI_F);
    float wingFlap = 0.065f * sinf(sec * 2.4f);

    int ea = (int)(alpha * fadeIn);
    drawOuroborosClean(320, 200, 216, serpentAngle, wingFlap, modTint(ar, ag, ab, ea));

    if (textIn > 0.01f) {
        int ta = (int)(alpha * textIn);

        /* Swiss Hardware "OUROBOROS" wordmark centered cleanly */
        if (texWordmark.Mem) {
            int wmW = rmWideScale(OURO_WM_W);
            rmDrawPixmap(&texWordmark, 320, 356, ALIGN_CENTER, wmW, OURO_WM_H,
                         SCALING_NONE, GS_SETREG_RGBA(128, 128, 128, ta));
        }

        /* Modern slim loading bar (220x4px) with smooth progress + luminous tip */
        int trackW = 220;
        int trackX = 320 - trackW / 2;
        int trackY = 406;
        int trA = (int)(alpha * 0.30f * textIn);
        rmDrawRect(trackX, trackY, trackW, 4, GS_SETREG_RGBA(42, 46, 56, trA));
        rmDrawRect(trackX + 1, trackY + 1, trackW - 2, 2,
                   GS_SETREG_RGBA(20, 23, 30, (int)(alpha * 0.85f * textIn)));

        float prog = easeOutCubic(clampf((ms - 220.0f) / 2800.0f, 0.0f, 1.0f));
        int fillW = (int)(prog * (float)(trackW - 2));
        if (fillW > 0) {
            int hiR = ar + 88 > 255 ? 255 : ar + 88;
            int hiG = ag + 88 > 255 ? 255 : ag + 88;
            int hiB = ab + 88 > 255 ? 255 : ab + 88;
            int tipR = ar + 138 > 255 ? 255 : ar + 138;
            int tipG = ag + 138 > 255 ? 255 : ag + 138;
            int tipB = ab + 138 > 255 ? 255 : ab + 138;
            rmDrawRect(trackX + 1, trackY + 1, fillW, 2, GS_SETREG_RGBA(ar, ag, ab, ta));
            int tipW = fillW < 18 ? fillW : 18;
            rmDrawRect(trackX + 1 + fillW - tipW, trackY + 1, tipW, 2,
                       GS_SETREG_RGBA(hiR, hiG, hiB, (int)(ta * 0.85f)));
            rmDrawRect(trackX + 1 + fillW - 3, trackY, 4, 4,
                       GS_SETREG_RGBA(tipR, tipG, tipB, (int)(ta * 0.72f)));
        }
    }
}

void ouroborosAnimationEnd(void)
{
    freeLayerTex(&texSerpent);
    freeLayerTex(&texHex);
    freeLayerTex(&texWingL);
    freeLayerTex(&texWingR);
    freeLayerTex(&texWordmark);
    layersReady = 0;
    introStarted = 0;
}
