/* Ouroboros 2.0 (DEV38) — Complete UI Rebuild from Scratch.
 * Architecture:
 *  - Library: Full-bleed Hero Showcase + Horizontal 7-Cover Dock + Editorial Top/Action Bars
 *  - Settings / Forms: Split-Rail Console OS (full-bleed left rail + open right canvas)
 *  - Strict 8pt grid, WCAG-calibrated Light/Dark surfaces, purpose-driven elevation.
 * Device/input/menu callbacks remain owned by OPL.
 */
#include "include/opl.h"
#include "include/modern_ui.h"
#include "include/ethsupport.h"
#include "include/popssupport.h"
#include "include/ember_ui.h"
#include "include/ouroboros_anim.h"
#include "include/usb_players.h"
#include "modules/pademu/usb_player_order.h"
#include "include/pad.h"
#include "include/themes.h"
#include "include/gui.h"
#include "include/lang.h"
#include "include/fntsys.h"
#include "include/renderman.h"
#include <math.h>
#include <malloc.h>
#include <time.h>

#define UI_RECORDS 28
#define UI_ARTS 6

typedef struct {
    item_list_t *list;
    char startup[256];
    int used, ids[UI_ARTS], uids[UI_ARTS], paletteUID;
    int retries[UI_ARTS], retryFrame[UI_ARTS];
    u64 colors[2];
} ui_art_record;

static image_cache_t *art[UI_ARTS];
static ui_art_record records[UI_RECORDS];
static const char *patterns[UI_ARTS] = {"COV", "BG", "LGO", "ICO", "SCR", "SCR2"};
int gModernAccent = 7;
static clock_t toastUntil;
static int toastSaved;
static char toastCustom[128];
static char letterBadgeChar;
static clock_t letterBadgeUntil;
static char gSearchQueryBadge[32];
static int gSearchMatchIdx = 0, gSearchMatchTotal = 0;

#define MAX_UI_FAVORITES 256
static char gFavoriteIds[MAX_UI_FAVORITES][32];
static int gFavoriteCount = 0;
#define MAX_UI_PLAYSTATS 256
static char gPlayStatIds[MAX_UI_PLAYSTATS][32];
static int gPlayStatCounts[MAX_UI_PLAYSTATS];
static int gPlayStatCount = 0;
static int gInfoFullscreenShot = 0;

/* 12 WCAG-calibrated accent colors (compatible with saved user configs). */
static const unsigned char accents[12][3] = {
    {58, 142, 214},  {154, 114, 212}, {208, 102, 150}, {56, 168, 134},
    {42, 156, 174},  {218, 112, 96},  {218, 154, 86},  {224, 42, 54},
    {104, 108, 212}, {124, 134, 148}, {162, 176, 192}, {212, 168, 64}
};

static u64 rgba(int r, int g, int b, int a) { return GS_SETREG_RGBA(r, g, b, a); }
static int gFavOnlyFilter = 0;
static int gSortMode = 0; /* 0 = A-Z (favs first), 1 = Most Played, 2 = Favorites Only */

int modernUIGetFavFilter(void) { return gFavOnlyFilter; }
void modernUISetFavFilter(int on) { gFavOnlyFilter = on ? 1 : 0; if (on) gSortMode = 2; else if (gSortMode == 2) gSortMode = 0; }
int modernUIGetSortMode(void) { return gSortMode; }
void modernUISetSortMode(int mode) { if (mode < 0 || mode > 2) mode = 0; gSortMode = mode; gFavOnlyFilter = (mode == 2) ? 1 : 0; }

static int uiIsPt(void)
{
    const char *l = lngGetValue();
    return (l && (strstr(l, "Portug") || strstr(l, "portug") || strstr(l, "PT")));
}

/* Font atlases use white texels: GS modulation doubles RGB. */
static u64 textTint(u64 c) { return rgba((c & 255) / 2, ((c >> 8) & 255) / 2, ((c >> 16) & 255) / 2, (c >> 24) & 255); }

static u64 accentColor(void)
{
    int i = (gModernAccent >= 0 && gModernAccent < 12) ? gModernAccent : 7;
    return rgba(accents[i][0], accents[i][1], accents[i][2], 128);
}

/* Exclusive Deep OLED Black 3-Tier Surface System */
static u64 canvasColor(void)      { return rgba(5, 6, 8, 128); }
static u64 railColor(void)        { return rgba(10, 11, 14, 128); }
static u64 panelColor(void)       { return rgba(14, 16, 20, 128); }
static u64 rowSurfaceColor(void)  { return rgba(19, 21, 26, 128); }
static u64 hairlineColor(void)    { return rgba(34, 38, 46, 128); }
static u64 specLineColor(void)    { return rgba(255, 255, 255, 14); }
static u64 inkColor(void)         { return rgba(242, 244, 248, 128); }
static u64 mutedInkColor(void)    { return rgba(136, 146, 164, 128); }

static u64 focusColor(void)
{
    u64 c = accentColor();
    int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
    return rgba(12 + r / 6, 13 + g / 6, 16 + b / 6, 128);
}

void modernUIHighlight(int x, int y, int w, int h, int editing)
{
    u64 a = accentColor();
    u64 c = rgba(a & 255, (a >> 8) & 255, (a >> 16) & 255, editing ? 44 : 26);
    rmDrawRect(x, y, w, h, c);
    rmDrawRect(x, y, 3, h, accentColor());
}

void modernUISetColors(void)
{
    u64 bg, ink, accent;
    if (gModernAccent < 0 || gModernAccent >= 12) gModernAccent = 7;
    bg = canvasColor();
    ink = inkColor();
    accent = accentColor();
    for (int i = 0; i < 3; i++) {
        gDefaultBgColor[i] = (bg >> (8 * i)) & 255;
        gDefaultTextColor[i] = ((ink >> (8 * i)) & 255) / 2;
        gDefaultUITextColor[i] = ((ink >> (8 * i)) & 255) / 2;
        gDefaultSelTextColor[i] = ((accent >> (8 * i)) & 255) / 2;
    }
}

void modernUIBackground(void)
{
    rmDrawRect(0, 0, 640, 480, canvasColor());
}

static void solid(int x, int y, int w, int h, u64 color)
{
    if (w <= 0 || h <= 0) return;
    rmDrawRect(x, y, w, h, color);
}

typedef struct { GSTEXTURE texture; u64 a, b; int used; } ui_panel;
static ui_panel panels[12];
static u8 gPanelAlphaMask[64 * 64];
static GSTEXTURE gWhitePanelTex;
static int gPanelMaskReady = 0;

static void initPanelMask(void)
{
    if (gPanelMaskReady) return;
    gPanelMaskReady = 1;
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            int coverage = 0;
            for (int sy = 0; sy < 4; sy++) {
                float fy = y + (sy + 0.5f) * 0.25f;
                float dy = fy < 16.0f ? 16.0f - fy : (fy > 48.0f ? fy - 48.0f : 0.0f);
                float dy2 = dy * dy;
                for (int sx = 0; sx < 4; sx++) {
                    float fx = x + (sx + 0.5f) * 0.25f;
                    float dx = fx < 16.0f ? 16.0f - fx : (fx > 48.0f ? fx - 48.0f : 0.0f);
                    if (dx * dx + dy2 <= 256.0f) coverage++;
                }
            }
            gPanelAlphaMask[y * 64 + x] = (u8)coverage;
        }
    }
    memset(&gWhitePanelTex, 0, sizeof(gWhitePanelTex));
    gWhitePanelTex.Mem = memalign(128, 64 * 64 * 4);
    if (gWhitePanelTex.Mem) {
        gWhitePanelTex.Width = gWhitePanelTex.Height = 64;
        gWhitePanelTex.PSM = GS_PSM_CT32;
        gWhitePanelTex.Filter = GS_FILTER_LINEAR;
        gWhitePanelTex.Delayed = 1;
        u32 *dst = (u32 *)gWhitePanelTex.Mem;
        for (int i = 0; i < 64 * 64; i++) {
            u32 a = ((u32)gPanelAlphaMask[i] * 128u) >> 4;
            dst[i] = 0x00FFFFFFu | (a << 24);
        }
    }
}

static u64 panelTint(u64 c)
{
    int r = (c & 255), g = ((c >> 8) & 255), b = ((c >> 16) & 255), a = ((c >> 24) & 255);
    return rgba((r + 1) >> 1, (g + 1) >> 1, (b + 1) >> 1, a);
}

static GSTEXTURE *panelTexture(u64 a, u64 b)
{
    int i, x, y, slot = -1;
    initPanelMask();
    for (i = 0; i < 12; i++) {
        if (panels[i].texture.Mem && panels[i].a == a && panels[i].b == b) {
            panels[i].used = guiFrameId;
            return &panels[i].texture;
        }
        if (!panels[i].texture.Mem) slot = i;
    }
    if (slot < 0)
        for (i = 0; i < 12; i++)
            if (panels[i].used < guiFrameId - 2 && (slot < 0 || panels[i].used < panels[slot].used)) slot = i;
    if (slot < 0) return NULL;
    ui_panel *p = &panels[slot];
    if (p->texture.Mem) { rmUnloadTexture(&p->texture); free(p->texture.Mem); }
    memset(&p->texture, 0, sizeof(p->texture));
    p->texture.Mem = memalign(128, 64 * 64 * 4);
    if (!p->texture.Mem) return NULL;
    p->texture.Width = p->texture.Height = 64;
    p->texture.PSM = GS_PSM_CT32;
    p->texture.Filter = GS_FILTER_LINEAR;
    p->texture.Delayed = 1;
    p->a = a; p->b = b; p->used = guiFrameId;

    /* Precompute 127-entry diagonal gradient LUT: zero floats, zero divisions in 64x64 loop */
    u32 gradRGB[127];
    u8 gradA[127];
    int ar = a & 255, ag = (a >> 8) & 255, ab = (a >> 16) & 255, aa = (a >> 24) & 255;
    int br = b & 255, bg = (b >> 8) & 255, bb = (b >> 16) & 255, ba = (b >> 24) & 255;
    for (int d = 0; d < 127; d++) {
        int inv = 126 - d;
        int r = (ar * inv + br * d) / 126;
        int g = (ag * inv + bg * d) / 126;
        int bl = (ab * inv + bb * d) / 126;
        gradRGB[d] = (u32)r | ((u32)g << 8) | ((u32)bl << 16);
        gradA[d] = (u8)((aa * inv + ba * d) / 126);
    }
    u32 *dst = (u32 *)p->texture.Mem;
    for (y = 0; y < 64; y++) {
        const u8 *maskRow = gPanelAlphaMask + y * 64;
        u32 *dstRow = dst + y * 64;
        for (x = 0; x < 64; x++) {
            int d = x + y;
            u32 alpha = ((u32)gradA[d] * (u32)maskRow[x]) >> 4;
            dstRow[x] = gradRGB[d] | (alpha << 24);
        }
    }
    return &p->texture;
}

static void gradientPanel(int x, int y, int w, int h, int radius, u64 a, u64 b)
{
    GSTEXTURE *t;
    u64 tint;
    if (a == b) {
        initPanelMask();
        t = gWhitePanelTex.Mem ? &gWhitePanelTex : NULL;
        tint = panelTint(a);
    } else {
        t = panelTexture(a, b);
        tint = gDefaultCol;
    }
    int i, j, rx = rmWideScale(radius);
    if (rx * 2 > w) rx = w / 2;
    if (radius * 2 > h) radius = h / 2;
    int xs[4] = {x, x + rx, x + w - rx, x + w};
    int ys[4] = {y, y + radius, y + h - radius, y + h};
    float uv[4] = {0, 16, 48, 64};
    if (!t) { solid(x, y, w, h, a); return; }
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) {
        rm_quad_t q;
        q.ul.x = rmScaleX(xs[i]); q.br.x = rmScaleX(xs[i + 1]);
        q.ul.y = rmScaleY(ys[j]); q.br.y = rmScaleY(ys[j + 1]);
        q.ul.u = uv[i]; q.br.u = uv[i + 1]; q.ul.v = uv[j]; q.br.v = uv[j + 1];
        q.txt = t; q.color = tint; rmDrawQuad(&q);
    }
}

static void panel(int x, int y, int w, int h, int radius, u64 color)
{
    gradientPanel(x, y, w, h, radius, color, color);
}

static int textWidth(const char *value)
{
    return rmUnScaleX(fntCalcDimensions(FNT_DEFAULT, value));
}

static void textLinesAligned(int x, int y, int width, const char *value, u64 color, int outline, int maxRows, int align)
{
    char line[256], part[256];
    const char *cursor;
    int row;
    if (!value) value = "";
    size_t length = strlen(value), copy = length < sizeof(line) ? length : sizeof(line) - 1;
    if (copy < length) while (copy > 0 && ((unsigned char)value[copy] & 0xc0) == 0x80) copy--;
    memcpy(line, value, copy); line[copy] = 0;
    color = textTint(color);
    cursor = line;
    for (row = 0; *cursor && row < maxRows; row++) {
        int n = 0, lastSpace = -1, cut = 0;
        while (cursor[n] && cursor[n] != '\n') {
            int next = n + 1;
            while (cursor[next] && ((unsigned char)cursor[next] & 0xc0) == 0x80) next++;
            memcpy(part, cursor, next); part[next] = 0;
            if (textWidth(part) > width) break;
            if (cursor[n] == ' ') lastSpace = n;
            n = next;
        }
        cut = n;
        if (cursor[n] && cursor[n] != '\n' && lastSpace > 0) cut = lastSpace;
        if (!cut) break;
        memcpy(part, cursor, cut); part[cut] = 0;
        if (outline) {
            fntRenderString(FNT_DEFAULT, x, y + 1 + row * 20, align, 0, 0, part, rgba(0, 0, 0, 92));
            fntRenderString(FNT_DEFAULT, x + 1, y + 1 + row * 20, align, 0, 0, part, rgba(0, 0, 0, 64));
        }
        fntRenderString(FNT_DEFAULT, x, y + row * 20, align, 0, 0, part, color);
        cursor += cut; while (*cursor == ' ' || *cursor == '\n') cursor++;
    }
}

static void textLines(int x, int y, int width, const char *value, u64 color, int outline, int maxRows)
{
    textLinesAligned(x, y, width, value, color, outline, maxRows, ALIGN_HCENTER);
}

static void text(int x, int y, int width, const char *value, u64 color, int outline)
{
    textLines(x, y, width, value, color, outline, 3);
}

/* Cached corner-inset LUTs (eliminates per-frame sqrtf calls in rounded covers) */
static float cornerInsetFor(int radius, int bandIdx)
{
    static float lut6[3], lut8[4], lut10[5];
    static int ready = 0;
    if (!ready) {
        for (int i = 0; i < 3; i++) { float d = 6.0f - (i * 2.0f + 1.0f); lut6[i] = 6.0f - sqrtf(fmaxf(0.0f, 36.0f - d * d)); }
        for (int i = 0; i < 4; i++) { float d = 8.0f - (i * 2.0f + 1.0f); lut8[i] = 8.0f - sqrtf(fmaxf(0.0f, 64.0f - d * d)); }
        for (int i = 0; i < 5; i++) { float d = 10.0f - (i * 2.0f + 1.0f); lut10[i] = 10.0f - sqrtf(fmaxf(0.0f, 100.0f - d * d)); }
        ready = 1;
    }
    if (radius == 6 && bandIdx >= 0 && bandIdx < 3) return lut6[bandIdx];
    if (radius == 8 && bandIdx >= 0 && bandIdx < 4) return lut8[bandIdx];
    if (radius == 10 && bandIdx >= 0 && bandIdx < 5) return lut10[bandIdx];
    float d = (float)radius - (bandIdx * 2.0f + 1.0f);
    return (float)radius - sqrtf(fmaxf(0.0f, (float)(radius * radius) - d * d));
}

/* Crop-to-fill with rounded corners; UVs stay inside the texture. */
static void picture(GSTEXTURE *t, int x, int y, int w, int h, int radius, int crop, u64 tint)
{
    float u = 0, v = 0, uw, vh, row;
    if (!t || !t->Mem || w <= 0 || h <= 0) return;
    uw = t->Width; vh = t->Height;
    if (crop) {
        float target = (float)w / (float)rmWideScale(h);
        if (uw / vh > target) { float n = vh * target; u = (uw - n) / 2; uw = n; }
        else { float n = uw / target; v = (vh - n) / 2; vh = n; }
    }
    int sw, sh;
    rmGetScreenExtentsNative(&sw, &sh);
    float sx = (float)sw / 640.0f, sy = (float)sh / 480.0f;
    if (radius <= 0) {
        rm_quad_t q;
        q.ul.x = x * sx; q.ul.y = y * sy;
        q.br.x = (x + w) * sx; q.br.y = (y + h) * sy;
        q.ul.u = u; q.br.u = u + uw;
        q.ul.v = v; q.br.v = v + vh;
        q.color = tint; q.txt = t; rmDrawQuad(&q);
        return;
    }
    float invW = uw / (float)w, invH = vh / (float)h;
    for (row = 0; row < h;) {
        float band = 2.0f, inset = 0;
        rm_quad_t q;
        if (row >= radius && row < h - radius) band = h - 2 * radius;
        else {
            if (row < radius && row + band > radius) band = radius - row;
            else if (row + band > h) band = h - row;
            if (band == 2.0f) {
                int idx = (row < radius) ? ((int)row / 2) : ((int)(h - row - 2) / 2);
                inset = cornerInsetFor(radius, idx);
            } else {
                float d = row < radius ? radius - (row + band * 0.5f) : (row + band * 0.5f) - (h - radius);
                inset = radius - sqrtf(fmaxf(0.0f, (float)(radius * radius) - d * d));
            }
        }
        q.ul.x = (x + inset) * sx; q.ul.y = (y + row) * sy;
        q.br.x = (x + w - inset) * sx; q.br.y = (y + row + band) * sy;
        q.ul.u = u + inset * invW; q.br.u = u + (w - inset) * invW;
        q.ul.v = v + row * invH; q.br.v = v + (row + band) * invH;
        q.color = tint; q.txt = t; rmDrawQuad(&q); row += band;
    }
}

static void contain(GSTEXTURE *t, int x, int y, int w, int h)
{
    int tw, th;
    if (!t || !t->Mem) return;
    tw = rmWideScale((int)t->Width); th = t->Height;
    if (tw * h > th * w) { th = th * w / tw; tw = w; }
    else { tw = tw * h / th; th = h; }
    rmDrawPixmap(t, x + (w - tw) / 2, y + (h - th) / 2, ALIGN_NONE, tw, th, SCALING_NONE, gDefaultCol);
}

static GSTEXTURE *gLastBgTex = NULL;
static int gBgFadeAlpha = 128;
static submenu_list_t *gLastHeroItem = NULL;
static menu_list_t *gLastSelectedDevice = NULL;

void modernUIReset(void)
{
    memset(records, 0, sizeof(records));
    for (int i = 0; i < UI_RECORDS; i++)
        for (int k = 0; k < UI_ARTS; k++) records[i].ids[k] = -1;
    gLastBgTex = NULL;
    gBgFadeAlpha = 128;
    gLastHeroItem = NULL;
    gLastSelectedDevice = NULL;
}

static ui_art_record *record(item_list_t *list, submenu_list_t *item)
{
    const char *startup;
    int i, oldest = 0;
    if (!item || !list || !list->itemGetStartup) return NULL;
    startup = list->itemGetStartup(list, item->item.id);
    if (!startup || strlen(startup) >= sizeof(records[0].startup)) return NULL;
    for (i = 0; i < UI_RECORDS; i++) {
        if (records[i].list == list && !strcmp(records[i].startup, startup)) {
            records[i].used = guiFrameId;
            return &records[i];
        }
        if (records[i].used < records[oldest].used) oldest = i;
    }
    records[oldest].list = list;
    snprintf(records[oldest].startup, sizeof(records[oldest].startup), "%s", startup);
    records[oldest].used = guiFrameId;
    records[oldest].paletteUID = 0;
    for (i = 0; i < UI_ARTS; i++) {
        records[oldest].ids[i] = -1; records[oldest].uids[i] = 0;
        records[oldest].retries[i] = records[oldest].retryFrame[i] = 0;
    }
    return &records[oldest];
}

static GSTEXTURE *texturePeek(ui_art_record *r, int kind)
{
    if (!gEnableArt || !r || !art[kind]) return NULL;
    int id = r->ids[kind];
    if (id < 0 || id >= art[kind]->count) return NULL;
    cache_entry_t *e = &art[kind]->content[id];
    if (e->UID != r->uids[kind]) return NULL;
    e->demandedFrame = guiFrameId;
    if (e->qr) return NULL;
    if (e->lastUsed == 0) {
        r->ids[kind] = -2;
        return NULL;
    }
    e->lastUsed = guiFrameId > 0 ? guiFrameId : 1;
    return &e->texture;
}

static int artSlotSettled(ui_art_record *r, int kind)
{
    if (!gEnableArt || !r || !art[kind]) return 1;
    int id = r->ids[kind];
    if (id == -2) return 1;
    if (id < 0 || id >= art[kind]->count) return 0;
    cache_entry_t *e = &art[kind]->content[id];
    return (e->UID == r->uids[kind] && !e->qr);
}

static int artQueueBusy(void)
{
    for (int k = 0; k < 4; k++) {
        if (!art[k]) continue;
        for (int i = 0; i < art[k]->count; i++) {
            if (art[k]->content[i].qr) return 1;
        }
    }
    return 0;
}

static GSTEXTURE *texture(ui_art_record *r, int kind)
{
    if (!gEnableArt || !r || !art[kind]) return NULL;
    if (r->ids[kind] == -2) return NULL;
    return cacheGetTexture(art[kind], r->list, &r->ids[kind], &r->uids[kind], r->startup);
}

void modernUIGetSelectedArt(menu_list_t *selected, GSTEXTURE **outCov, GSTEXTURE **outBg, GSTEXTURE **outDisc)
{
    if (outCov) *outCov = NULL;
    if (outBg) *outBg = NULL;
    if (outDisc) *outDisc = NULL;
    if (!selected || !selected->item || !selected->item->current) return;
    ui_art_record *r = record(selected->item->userdata, selected->item->current);
    if (!r) return;
    if (outCov) {
        GSTEXTURE *t = texture(r, 0);
        if (t && t->Mem) *outCov = t;
    }
    if (outBg) {
        GSTEXTURE *t = texture(r, 1);
        if (t && t->Mem) *outBg = t;
    }
    if (outDisc) {
        /* Never queue _ICO on game switch; use cached disc if present (3D opens disc on demand) */
        GSTEXTURE *t = texturePeek(r, 3);
        if (t && t->Mem) *outDisc = t;
    }
}

static int coverPixel(GSTEXTURE *t, int x, int y, int rgb[3])
{
    unsigned char *p = (unsigned char *)t->Mem;
    int index = y * t->Width + x, k;
    if (t->PSM == GS_PSM_CT24) p += index * 3;
    else if (t->PSM == GS_PSM_CT32) p += index * 4;
    else if (t->Clut && (t->PSM == GS_PSM_T4 || t->PSM == GS_PSM_T8)) {
        if (t->PSM == GS_PSM_T4) index = (p[index / 2] >> ((index & 1) ? 0 : 4)) & 15;
        else { index = p[index]; if ((index & 24) == 8 || (index & 24) == 16) index ^= 24; }
        p = (unsigned char *)t->Clut + index * 4;
    } else return 0;
    for (k = 0; k < 3; k++) rgb[k] = p[k];
    return 1;
}

static void coverColors(ui_art_record *r, GSTEXTURE *t, u64 colors[2])
{
    int sums[2][3] = {{0}}, counts[2] = {0}, x, y, k;
    colors[0] = accentColor(); colors[1] = hairlineColor();
    if (!r || !t || !t->Mem) return;
    if (r->paletteUID != r->uids[0]) {
        for (y = 0; y < 12; y++) for (x = 0; x < 12; x++) {
            int rgb[3], lo, hi, group = (x + y >= 11);
            if (!coverPixel(t, (2 * x + 1) * t->Width / 24, (2 * y + 1) * t->Height / 24, rgb)) continue;
            lo = hi = rgb[0]; for (k = 1; k < 3; k++) { if (rgb[k] < lo) lo = rgb[k]; if (rgb[k] > hi) hi = rgb[k]; }
            if (hi < 40 || hi - lo < 28) continue;
            for (k = 0; k < 3; k++) sums[group][k] += rgb[k];
            counts[group]++;
        }
        for (x = 0; x < 2; x++) {
            if (counts[x])
                r->colors[x] = rgba(52 + sums[x][0] * 170 / (counts[x] * 255),
                                    52 + sums[x][1] * 170 / (counts[x] * 255),
                                    52 + sums[x][2] * 170 / (counts[x] * 255), 128);
            else r->colors[x] = colors[x];
        }
        r->paletteUID = r->uids[0];
    }
    colors[0] = r->colors[0]; colors[1] = r->colors[1];
}

static GSTEXTURE gFavStarTex;
static int gFavStarReady = 0;

static GSTEXTURE *favStarTexture(void)
{
    if (gFavStarReady && gFavStarTex.Mem)
        return &gFavStarTex;
    memset(&gFavStarTex, 0, sizeof(gFavStarTex));
    gFavStarTex.Mem = memalign(128, 16 * 16 * 4);
    if (!gFavStarTex.Mem)
        return NULL;
    gFavStarTex.Width = 16;
    gFavStarTex.Height = 16;
    gFavStarTex.PSM = GS_PSM_CT32;
    gFavStarTex.Filter = GS_FILTER_LINEAR;
    gFavStarTex.Delayed = 1;

    /* 4x4 supersampled 5-pointed star in white + alpha for hardware tinting */
    float vx[10], vy[10];
    for (int k = 0; k < 10; k++) {
        float ang = -1.5707963f + (float)k * 0.6283185f;
        float rad = (k & 1) ? 2.9f : 7.2f;
        vx[k] = 8.0f + cosf(ang) * rad;
        vy[k] = 8.2f + sinf(ang) * rad;
    }
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            int cov = 0;
            for (int sy = 0; sy < 4; sy++) {
                for (int sx = 0; sx < 4; sx++) {
                    float px = (float)x + ((float)sx + 0.5f) * 0.25f;
                    float py = (float)y + ((float)sy + 0.5f) * 0.25f;
                    int inside = 0;
                    for (int i = 0, j = 9; i < 10; j = i++) {
                        if (((vy[i] > py) != (vy[j] > py)) &&
                            (px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i]))
                            inside = !inside;
                    }
                    if (inside)
                        cov++;
                }
            }
            u32 a = (u32)(cov * 128 / 16);
            ((u32 *)gFavStarTex.Mem)[y * 16 + x] = a ? (0x00FFFFFFu | (a << 24)) : 0u;
        }
    }
    rmInvalidateTexture(&gFavStarTex);
    gFavStarReady = 1;
    return &gFavStarTex;
}

static void drawFavStar(int x, int y, int size, u64 color)
{
    GSTEXTURE *st = favStarTexture();
    if (!st || !st->Mem)
        return;
    u64 tint = rgba((color & 255) / 2, ((color >> 8) & 255) / 2, ((color >> 16) & 255) / 2, (color >> 24) & 255);
    rmDrawPixmap(st, x, y, ALIGN_NONE, rmWideScale(size), size, SCALING_NONE, tint);
}

static void buildFavoritesPath(char *out, size_t outSz, int usbFallback)
{
    if (usbFallback) {
        snprintf(out, outSz, "mass0:/favorites.cfg");
        return;
    }
    const char *dir = configGetDir();
    if (!dir || !*dir) {
        snprintf(out, outSz, "mc0:OPL/favorites.cfg");
        return;
    }
    size_t len = strlen(dir);
    char last = dir[len - 1];
    if (last == '/' || last == '\\' || last == ':')
        snprintf(out, outSz, "%sfavorites.cfg", dir);
    else
        snprintf(out, outSz, "%s/favorites.cfg", dir);
}

static void buildPlayStatsPath(char *out, size_t outSz, int usbFallback)
{
    if (usbFallback) {
        snprintf(out, outSz, "mass0:/play_stats.cfg");
        return;
    }
    const char *dir = configGetDir();
    if (!dir || !*dir) {
        snprintf(out, outSz, "mc0:OPL/play_stats.cfg");
        return;
    }
    size_t len = strlen(dir);
    char last = dir[len - 1];
    if (last == '/' || last == '\\' || last == ':')
        snprintf(out, outSz, "%splay_stats.cfg", dir);
    else
        snprintf(out, outSz, "%s/play_stats.cfg", dir);
}

static void modernUILoadPlayStats(void)
{
    gPlayStatCount = 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        char path[256];
        buildPlayStatsPath(path, sizeof(path), attempt);
        config_set_t *cfg = configAlloc(0, NULL, path);
        if (!cfg)
            continue;
        if (configRead(cfg)) {
            for (struct config_value_t *p = cfg->head; p && gPlayStatCount < MAX_UI_PLAYSTATS; p = p->next) {
                int cnt = atoi(p->val);
                if (!p->key[0] || p->key[0] == '#' || cnt <= 0)
                    continue;
                snprintf(gPlayStatIds[gPlayStatCount], sizeof(gPlayStatIds[0]), "%s", p->key);
                gPlayStatCounts[gPlayStatCount] = cnt;
                gPlayStatCount++;
            }
            configFree(cfg);
            if (gPlayStatCount > 0)
                break;
        } else {
            configFree(cfg);
        }
    }
}

static void modernUISavePlayStats(void)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        char path[256];
        buildPlayStatsPath(path, sizeof(path), attempt);
        config_set_t *cfg = configAlloc(0, NULL, path);
        if (!cfg)
            continue;
        for (int i = 0; i < gPlayStatCount; i++)
            configSetInt(cfg, gPlayStatIds[i], gPlayStatCounts[i]);
        cfg->modified = 1;
        int ok = configWrite(cfg);
        configFree(cfg);
        if (ok)
            break;
    }
}

int modernUIGetPlayCount(const char *startup)
{
    if (!startup || !*startup)
        return 0;
    char key[32];
    snprintf(key, sizeof(key), "%.31s", startup);
    for (int i = 0; i < gPlayStatCount; i++) {
        if (strcasecmp(gPlayStatIds[i], key) == 0)
            return gPlayStatCounts[i];
    }
    return 0;
}

void modernUIRecordPlay(const char *startup)
{
    if (!startup || !*startup || strcmp(startup, "SHARE") == 0)
        return;
    char key[32];
    snprintf(key, sizeof(key), "%.31s", startup);
    for (int i = 0; i < gPlayStatCount; i++) {
        if (strcasecmp(gPlayStatIds[i], key) == 0) {
            if (gPlayStatCounts[i] < 9999)
                gPlayStatCounts[i]++;
            modernUISavePlayStats();
            return;
        }
    }
    if (gPlayStatCount < MAX_UI_PLAYSTATS) {
        snprintf(gPlayStatIds[gPlayStatCount], sizeof(gPlayStatIds[0]), "%s", key);
        gPlayStatCounts[gPlayStatCount] = 1;
        gPlayStatCount++;
        modernUISavePlayStats();
    }
}

void modernUILoadFavorites(void)
{
    gFavoriteCount = 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        char path[256];
        buildFavoritesPath(path, sizeof(path), attempt);
        config_set_t *cfg = configAlloc(0, NULL, path);
        if (!cfg)
            continue;
        int ok = configRead(cfg);
        if (ok) {
            for (struct config_value_t *p = cfg->head; p && gFavoriteCount < MAX_UI_FAVORITES; p = p->next) {
                if (!p->key[0] || p->key[0] == '#' || p->val[0] == '0')
                    continue;
                snprintf(gFavoriteIds[gFavoriteCount++], sizeof(gFavoriteIds[0]), "%s", p->key);
            }
            configFree(cfg);
            if (gFavoriteCount > 0)
                break;
        } else {
            configFree(cfg);
        }
    }
    modernUILoadPlayStats();
}

static void modernUISaveFavorites(void)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        char path[256];
        buildFavoritesPath(path, sizeof(path), attempt);
        config_set_t *cfg = configAlloc(0, NULL, path);
        if (!cfg)
            continue;
        for (int i = 0; i < gFavoriteCount; i++)
            configSetInt(cfg, gFavoriteIds[i], 1);
        cfg->modified = 1;
        int ok = configWrite(cfg);
        configFree(cfg);
        if (ok)
            break;
    }
}

int modernUIIsFavorite(const char *startup)
{
    if (!startup || !*startup)
        return 0;
    char key[32];
    snprintf(key, sizeof(key), "%.31s", startup);
    for (int i = 0; i < gFavoriteCount; i++) {
        if (strcasecmp(gFavoriteIds[i], key) == 0)
            return 1;
    }
    return 0;
}

int modernUIToggleFavorite(const char *startup)
{
    if (!startup || !*startup)
        return 0;
    char key[32];
    snprintf(key, sizeof(key), "%.31s", startup);
    for (int i = 0; i < gFavoriteCount; i++) {
        if (strcasecmp(gFavoriteIds[i], key) == 0) {
            for (int j = i; j + 1 < gFavoriteCount; j++)
                memcpy(gFavoriteIds[j], gFavoriteIds[j + 1], sizeof(gFavoriteIds[0]));
            gFavoriteCount--;
            modernUISaveFavorites();
            return 0;
        }
    }
    if (gFavoriteCount < MAX_UI_FAVORITES) {
        snprintf(gFavoriteIds[gFavoriteCount++], sizeof(gFavoriteIds[0]), "%s", key);
        modernUISaveFavorites();
        return 1;
    }
    return 0;
}

void modernUISetSearchBadge(const char *query, int matchIndex, int matchTotal)
{
    if (query && *query) {
        snprintf(gSearchQueryBadge, sizeof(gSearchQueryBadge), "%s", query);
        gSearchMatchIdx = matchIndex;
        gSearchMatchTotal = matchTotal;
    } else {
        modernUIClearSearchBadge();
    }
}

void modernUIClearSearchBadge(void)
{
    gSearchQueryBadge[0] = '\0';
    gSearchMatchIdx = 0;
    gSearchMatchTotal = 0;
}

int modernUIHasSearchBadge(void)
{
    return gSearchQueryBadge[0] != '\0';
}

int modernUIInfoGetFullscreen(void)
{
    return gInfoFullscreenShot;
}

void modernUIInfoCloseFullscreen(void)
{
    gInfoFullscreenShot = 0;
}

static int barFont = FNT_DEFAULT;
static int barWidth(const char *s) { return rmUnScaleX(fntCalcDimensions(barFont, s)); }

/* Full-width editorial top bar with live Ouroboros emblem + device tabs + counter. */
static void libraryTopBar(menu_list_t *first, menu_list_t *selected, int currentIdx, int totalCount, int hasBg)
{
    menu_list_t *tabs[MODE_COUNT + 5], *p;
    const char *labels[MODE_COUNT + 5];
    int n = 0, i, x = 48, haveBDM = 0, haveHDD = 0, haveETH = 0, haveAPP = 0, havePOPS = 0;

    for (p = first; p && n < MODE_COUNT; p = p->next) {
        item_list_t *list = p->item->userdata;
        if (list && list->mode < ETH_MODE && !p->item->visible && p != selected) continue;
        tabs[n] = p; labels[n++] = menuItemGetText(p->item);
        if (list) {
            if (list->mode < ETH_MODE) haveBDM = 1;
            if (list->mode == HDD_MODE) haveHDD = 1;
            if (list->mode == ETH_MODE) haveETH = 1;
            if (list->mode == APP_MODE) haveAPP = 1;
            if (list->mode == POPS_MODE) havePOPS = 1;
        }
    }
    if (!haveBDM) { tabs[n] = NULL; labels[n++] = "USB"; }
    if (!haveHDD) { tabs[n] = NULL; labels[n++] = "HDD"; }
    if (!haveETH) { tabs[n] = NULL; labels[n++] = "SMB"; }
    if (!haveAPP) { tabs[n] = NULL; labels[n++] = "APPS"; }
    if (!havePOPS) { tabs[n] = NULL; labels[n++] = "PS1"; }

    u64 barBg = hasBg ? rgba(5, 6, 8, 114) : railColor();
    u64 barLine = hasBg ? rgba(255, 255, 255, 20) : hairlineColor();
    u64 activeInk = rgba(244, 247, 252, 128);
    u64 idleInk = hasBg ? rgba(176, 188, 206, 128) : mutedInkColor();

    solid(0, 0, 640, 48, barBg);
    solid(0, 48, 640, 1, barLine);
    ouroborosDrawBadge(24, 24, 24, 128);

    for (i = 0; i < n; i++) {
        int tw = barWidth(labels[i]) + 16;
        if (x + tw > 516) break;
        int isSel = (tabs[i] == selected);
        int enabled = tabs[i] && tabs[i]->item->visible;
        if (isSel) {
            solid(x + 6, 46, tw - 12, 2, accentColor());
        }
        u64 ink = isSel ? activeInk : (enabled ? activeInk : idleInk);
        fntRenderString(barFont, x + tw / 2, 16, ALIGN_HCENTER, 0, 0, labels[i], textTint(ink));
        x += tw;
    }

    int rightEdge = 616;
    if (totalCount > 0) {
        char counter[32];
        snprintf(counter, sizeof(counter), "%02d / %02d", currentIdx + 1, totalCount);
        int cw = barWidth(counter);
        fntRenderString(barFont, rightEdge - cw, 16, ALIGN_NONE, 0, 0, counter, textTint(idleInk));
        rightEdge -= cw + 12;
    }

    /* Live SMB connection indicator pill in top bar whenever SMB is enabled */
    if (gETHStartMode != START_MODE_DISABLED) {
        int smbOk = (gNetworkStartup == 0);
        const char *smbLbl = smbOk ? "SMB" : "SMB OFF";
        int pw = barWidth(smbLbl) + 22;
        int px = rightEdge - pw;
        if (px > x + 6) {
            u64 dotCol = smbOk ? rgba(48, 204, 114, 128) : rgba(224, 68, 72, 128);
            u64 bgPill = smbOk ? rgba(16, 42, 28, 120) : rgba(48, 18, 22, 120);
            panel(px, 13, pw, 22, 6, bgPill);
            panel(px + 6, 21, rmWideScale(6), 6, 3, dotCol);
            fntRenderString(barFont, px + 16, 16, ALIGN_NONE, 0, 0, smbLbl, textTint(smbOk ? rgba(196, 246, 214, 128) : rgba(248, 196, 198, 128)));
            rightEdge = px - 8;
        }
    }

    /* Discreet USB controller badge (polled every 30 frames = 0% CPU overhead) */
    {
        static int usbPadConnected = 0;
        static unsigned nextUsbCheck = 0;
        if ((unsigned)guiFrameId >= nextUsbCheck) {
            usb_player_info devs[6];
            int cnt = usbPlayersCollect(devs);
            usbPadConnected = 0;
            for (int d = 0; d < cnt; d++) {
                if (devs[d].source != 2) { usbPadConnected = 1; break; }
            }
            nextUsbCheck = (unsigned)guiFrameId + 30;
        }
        if (usbPadConnected) {
            const char *padLbl = "USB PAD";
            int pw = barWidth(padLbl) + 16;
            int px = rightEdge - pw;
            if (px > x + 6) {
                panel(px, 13, pw, 22, 6, focusColor());
                fntRenderString(barFont, px + pw / 2, 16, ALIGN_HCENTER, 0, 0, padLbl, textTint(accentColor()));
                rightEdge = px - 8;
            }
        }
    }

    /* Active Sort / Filter pill in top bar (Most Played or Favorites-Only) */
    if (gFavOnlyFilter) {
        const char *favLbl = "FAV";
        int pw = barWidth(favLbl) + rmWideScale(12) + 16;
        int px = rightEdge - pw;
        if (px > x + 6) {
            panel(px, 13, pw, 22, 6, rgba(46, 36, 12, 124));
            drawFavStar(px + 6, 18, 11, rgba(246, 206, 86, 128));
            fntRenderString(barFont, px + rmWideScale(11) + 10, 16, ALIGN_NONE, 0, 0, favLbl, textTint(rgba(250, 218, 112, 128)));
        }
    } else if (gSortMode == 1) {
        const char *topLbl = uiIsPt() ? "TOP" : "TOP";
        int pw = barWidth(topLbl) + 16;
        int px = rightEdge - pw;
        if (px > x + 6) {
            panel(px, 13, pw, 22, 6, focusColor());
            fntRenderString(barFont, px + pw / 2, 16, ALIGN_HCENTER, 0, 0, topLbl, textTint(accentColor()));
        }
    }
}

/* Full-width bottom action bar for the library. */
static void libraryActionBar(int hasBg)
{
    int icons[5] = {START_ICON, gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, SQUARE_ICON, TRIANGLE_ICON, SELECT_ICON};
    int labels[5] = {_STR_MENU, _STR_RUN, _STR_INFO, _STR_OPTIONS, _STR_REFRESH};
    int widths[5], i, w = 0, x;
    u64 barBg = hasBg ? rgba(5, 6, 8, 118) : railColor();
    u64 barLine = hasBg ? rgba(255, 255, 255, 20) : hairlineColor();
    u64 ink = rgba(238, 242, 248, 128);

    solid(0, 440, 640, 40, barBg);
    solid(0, 440, 640, 1, barLine);

    for (i = 0; i < 5; i++) {
        int iw = rmWideScale(i == 4 ? 38 : (i == 0 ? 34 : 24));
        widths[i] = barWidth(_l(labels[i])) + iw + 18;
        w += widths[i];
    }
    x = (640 - w) / 2;
    for (i = 0; i < 5; i++) {
        GSTEXTURE *t = thmGetTexture(icons[i]);
        int iw = rmWideScale(i == 4 ? 38 : (i == 0 ? 34 : 24));
        if (t && t->Mem) rmDrawPixmap(t, x, 448, ALIGN_NONE, iw, 24, SCALING_NONE, gDefaultCol);
        fntRenderString(barFont, x + iw + 6, 452, ALIGN_NONE, 0, 0, _l(labels[i]), textTint(ink));
        x += widths[i];
    }
}

static void buttonHint(int icon, const char *label, int x, int y, int width)
{
    GSTEXTURE *t = thmGetTexture(icon);
    int iw = rmWideScale(icon == SELECT_ICON ? 38 : (icon == START_ICON ? 34 : 24));
    if (t && t->Mem) rmDrawPixmap(t, x, y, ALIGN_NONE, iw, 24, SCALING_NONE, gDefaultCol);
    modernUILabel(FNT_DEFAULT, x + iw + 6, y + 3, width - iw - 6, label, textTint(inkColor()));
}

void modernUIPanel(int x, int y, int w, int h)
{
    panel(x, y, w, h, 8, hairlineColor());
    panel(x + 1, y + 1, w - 2, h - 2, 7, panelColor());
    solid(x + 8, y + 1, w - 16, 1, specLineColor());
}

void modernUIRoundedRect(int x, int y, int w, int h, int radius, u64 color)
{
    panel(x, y, w, h, radius, color);
}

u64 modernUIAccentColor(int dim)
{
    int i = (gModernAccent >= 0 && gModernAccent < 12) ? gModernAccent : 7;
    int r = accents[i][0], g = accents[i][1], b = accents[i][2];
    if (dim == 1) return rgba((r * 58) / 100, (g * 58) / 100, (b * 58) / 100, 128);
    if (dim == 2) return rgba(r / 2, g / 2, b / 2, 128); /* textTint for fntRenderString */
    return rgba(r, g, b, 128);
}

static void floatingPanel(int x, int y, int w, int h)
{
    panel(x, y + 6, w, h, 10, rgba(2, 4, 7, 104));
    panel(x, y, w, h, 10, hairlineColor());
    panel(x + 1, y + 1, w - 2, h - 2, 9, panelColor());
    solid(x + 10, y + 1, w - 20, 1, specLineColor());
}

/* Standalone full-bleed Console OS frame (used outside category shell). */
void modernUIFrame(const char *title)
{
    modernUIBackground();
    solid(0, 0, 640, 56, railColor());
    solid(0, 56, 640, 1, hairlineColor());
    ouroborosDrawBadge(26, 28, 24, 128);
    if (title && *title) {
        modernUILabel(FNT_DEFAULT, 50, 18, 566, title, textTint(inkColor()));
    }
    solid(0, 440, 640, 40, railColor());
    solid(0, 440, 640, 1, hairlineColor());
}

void modernUIRow(int x, int y, int w, int h, int selected, int editing)
{
    if (selected) {
        panel(x, y, w, h, 7, accentColor());
        panel(x + 1, y + 1, w - 2, h - 2, 6, focusColor());
        solid(x + 2, y + 5, 3, h - 10, accentColor());
        if (editing) solid(x + 10, y + h - 3, w - 20, 2, accentColor());
    } else {
        panel(x, y, w, h, 6, rowSurfaceColor());
    }
}

void modernUIToggle(int x, int y, int on)
{
    int tw = rmWideScale(36), th = 18;
    int ty = y + 1;
    panel(x, ty, tw, th, 9, on ? accentColor() : rgba(36, 40, 50, 128));
    int kw = rmWideScale(12);
    int kx = on ? (x + tw - kw - rmWideScale(3)) : (x + rmWideScale(3));
    panel(kx, ty + 3, kw, 12, 6, rgba(248, 250, 252, 128));
}

void modernUILevelBars(int x, int y, int filled, int total)
{
    if (total <= 0) return;
    int bw = rmWideScale(10), gap = rmWideScale(4);
    for (int i = 0; i < total; i++) {
        panel(x + i * (bw + gap), y, bw, 8, 2, i < filled ? accentColor() : rgba(36, 40, 50, 128));
    }
}

int modernUILabel(int font, int x, int y, int width, const char *value, u64 color)
{
    char clipped[1024];
    if (!value) value = "";
    int length = strlen(value), len = length < (int)sizeof(clipped) ? length : (int)sizeof(clipped) - 1;
    if (len < length) while (len > 0 && ((unsigned char)value[len] & 0xc0) == 0x80) len--;
    memcpy(clipped, value, len); clipped[len] = 0;
    if (width <= 0) clipped[len = 0] = 0;
    if (rmUnScaleX(fntCalcDimensions(font, clipped)) > width) {
        char ending[4] = "..."; int count = 3;
        while (count && rmUnScaleX(fntCalcDimensions(font, ending)) > width) ending[--count] = 0;
        int dots = rmUnScaleX(fntCalcDimensions(font, ending));
        while (len > 0 && rmUnScaleX(fntCalcDimensions(font, clipped)) + dots > width) {
            do { len--; } while (len > 0 && ((unsigned char)clipped[len] & 0xc0) == 0x80);
            clipped[len] = 0;
        }
        if (len + count < (int)sizeof(clipped)) strcat(clipped, ending);
    }
    return fntRenderString(font, x, y, ALIGN_NONE, 0, 0, clipped, color);
}

static int modernUIWrappedLabelMax(int font, int x, int y, int width, const char *value, u64 color, int draw, int maxLines)
{
    const char *p = value ? value : ""; int lines = 0;
    if (width <= 0) return 1;
    if (!strchr(p, '\n') && rmUnScaleX(fntCalcDimensions(font, p)) <= width) {
        if (draw) modernUILabel(font, x, y, width, p, color);
        return 1;
    }
    while (*p) {
        if (maxLines > 0 && lines == maxLines - 1) {
            /* Last allowed line: clip cleanly with "..." if remaining text overflows */
            if (draw) modernUILabel(font, x, y + lines * 18, width, p, color);
            return maxLines;
        }
        char line[1024]; int n = 0, space = -1, fit = 0;
        while (p[n] && p[n] != '\n' && n < (int)sizeof(line) - 1) {
            int end = n + 1;
            while (p[end] && ((unsigned char)p[end] & 0xc0) == 0x80) end++;
            if (end >= (int)sizeof(line)) break;
            memcpy(line, p, end); line[end] = 0;
            if (rmUnScaleX(fntCalcDimensions(font, line)) > width && fit) break;
            if (p[n] == ' ') space = n;
            fit = end; n = end;
        }
        int consumed = fit;
        if (p[n] && p[n] != '\n' && space > 0 && space < fit) consumed = space;
        if (!consumed) consumed = n ? n : 1;
        memcpy(line, p, consumed); line[consumed] = 0;
        while (consumed > 0 && line[consumed - 1] == ' ') line[--consumed] = 0;
        if (draw) modernUILabel(font, x, y + lines * 18, width, line, color);
        lines++; p += consumed;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
    }
    return lines ? lines : 1;
}

int modernUIWrappedLabel(int font, int x, int y, int width, const char *value, u64 color, int draw)
{
    return modernUIWrappedLabelMax(font, x, y, width, value, color, draw, 0);
}

static const char *usbPlayerName(unsigned vid, unsigned pid);
#include "include/modern_ui_categories_impl.h"

void modernUIList(const char *title, const char *subtitle, submenu_list_t *first, submenu_list_t *selected)
{
    int count = 0, index = 0, i, start = 0, top = subtitle ? 104 : 76, visible = subtitle ? 10 : 11;
    submenu_list_t *p;
    modernUISetCategory(-1, 0);
    modernUIFrame(title);
    if (subtitle) modernUILabel(FNT_DEFAULT, 32, 72, 576, subtitle, textTint(mutedInkColor()));
    for (p = first; p; p = p->next) { if (p == selected) index = count; count++; }
    if (index >= visible) start = index - visible + 1;
    for (i = 0, p = first; p; p = p->next, i++) {
        if (i < start || i >= start + visible) continue;
        int y = top + (i - start) * 32;
        modernUIRow(32, y, 576, 28, p == selected, 0);
        modernUILabel(FNT_DEFAULT, 48, y + 5, 544, submenuItemGetText(&p->item), textTint(inkColor()));
    }
    if (start > 0) text(618, 72, 16, "^", accentColor(), 0);
    if (start + visible < count) text(618, 412, 16, "v", accentColor(), 0);
}

void modernUIModal(const char *message)
{
    rmDrawRect(0, 0, 640, 480, rgba(4, 6, 10, 88));
    floatingPanel(48, 96, 544, 280);
    solid(48, 106, 3, 260, accentColor());
    floatingPanel(48, 398, 544, 64);
    text(320, 200, 496, message, inkColor(), 0);
}

void modernUIHelp(const char *value)
{
    modernUIPanel(32, 344, 576, 76);
    solid(32, 352, 3, 60, accentColor());
    text(320, 360, 540, value, inkColor(), 0);
}

void modernUISetToast(int saved)
{
    toastCustom[0] = '\0';
    toastSaved = saved;
    toastUntil = clock() + 3 * CLOCKS_PER_SEC;
}

void modernUISetToastMsg(const char *msg, int ok)
{
    if (msg && *msg) {
        snprintf(toastCustom, sizeof(toastCustom), "%s", msg);
    } else {
        toastCustom[0] = '\0';
    }
    toastSaved = ok;
    toastUntil = clock() + 3 * CLOCKS_PER_SEC;
}

void modernUISetLetterBadge(char letter)
{
    letterBadgeChar = letter;
    letterBadgeUntil = clock() + (CLOCKS_PER_SEC * 9) / 10;
}

void modernUIClearToast(void) { toastUntil = 0; toastCustom[0] = '\0'; }

void modernUIDrawToast(void)
{
    if (!toastUntil || clock() >= toastUntil) return;
    floatingPanel(112, 368, 416, 56);
    solid(120, 380, 3, 32, toastSaved ? accentColor() : rgba(214, 48, 60, 128));
    const char *msg = toastCustom[0] ? toastCustom
        : (toastSaved ? (uiIsPt() ? "Alterações salvas" : "Settings saved")
                      : (uiIsPt() ? "Falha ao salvar. Confira o dispositivo." : "Save failed. Check your device."));
    text(320, 386, 384, msg, inkColor(), 0);
}

static const char *usbPlayerName(unsigned vid, unsigned pid)
{
    int pt = uiIsPt();
    if (!vid && pid == 1) return pt ? "PS2 — porta nativa 1" : "PS2 — native port 1";
    if (!vid && pid == 2) return pt ? "PS2 — porta nativa 2" : "PS2 — native port 2";
    if (vid == 0x054c) {
        if (pid == 0x0268) return "Sony DualShock 3";
        if (pid == 0x05c4 || pid == 0x09cc || pid == 0x0ba0) return "Sony DualShock 4";
        if (pid == 0x0ce6) return "Sony DualSense (PS5)";
        if (pid == 0x0df2) return "Sony DualSense Edge";
        return "Sony PlayStation USB";
    }
    if (vid == 0x2dc8) {
        if (pid == 0x310a) return "8BitDo Ultimate 2C";
        if (pid == 0x310b) return "8BitDo Arcade Leverless";
        if (pid == 0x3106 || pid == 0x3107 || pid == 0x3016) return "8BitDo Ultimate";
        if (pid == 0x6003 || pid == 0x6006) return "8BitDo Pro 2";
        if (pid == 0x6001 || pid == 0x6101) return "8BitDo SN30 Pro";
        return "8BitDo XInput USB";
    }
    if (vid == 0x2345) return pid == 0xe02f ? "Machenike G5 Pro" : "Machenike XInput";
    if (vid == 0x045e) {
        if (pid == 0x028e || pid == 0x028f || pid == 0x0719) return "Microsoft Xbox 360";
        if (pid == 0x0b12 || pid == 0x0b13) return "Microsoft Xbox Series";
        if (pid == 0x02d1 || pid == 0x02dd || pid == 0x02ea) return "Microsoft Xbox One";
        return "Microsoft Xbox XInput";
    }
    if (vid == 0x046d) return pid == 0xc21f ? "Logitech F710" : "Logitech F310 / XInput";
    if (vid == 0x3537) {
        if (pid == 0x1041 || pid == 0x1042) return "GameSir Nova Lite";
        if (pid == 0x1002 || pid == 0x1003) return "GameSir G7";
        return "GameSir XInput";
    }
    if (vid == 0x37d7) return "Flydigi Vader / Direwolf";
    if (vid == 0x2f24 || vid == 0x352d) return "GuliKit KingKong";
    if (vid == 0x2563) return "Redragon / ShanWan XInput";
    if (vid == 0x24c6 || vid == 0x20d6) return "PowerA XInput";
    if (vid == 0x0e6f) return "PDP XInput";
    if (vid == 0x0f0d) return "Hori XInput";
    if (vid == 0x1532) return "Razer XInput";
    return pt ? "Controle USB XInput" : "USB XInput Controller";
}

int modernUIUSBPlayers(int initial)
{
    static int fontReady = 0;
    if (!fontReady) { barFont = fntLoadFile(NULL, 15); if (barFont < 0) barFont = FNT_DEFAULT; fontReady = 1; }
    int choice = initial, selected = 0;
    while (1) {
        guiStartFrame(); readPads();
        usb_player_info devices[6]; int count = usbPlayersCollect(devices), primary = -1, secondary = -1;
        if (selected >= count) selected = count ? count - 1 : 0;
        if (count && getKey(KEY_UP)) selected = selected ? selected - 1 : count - 1;
        else if (count && getKey(KEY_DOWN)) selected = (selected + 1) % count;
        unsigned shown = choice ? choice : usbPlayersAutoPreference();
        unsigned first = usbPlayerFirst(shown), second = usbPlayerSecond(shown);

        /* Simplified one-button toggle: Confirm assigns to P1 (or swaps to P2 if already P1) */
        if (count && getKeyOn(gSelectButton)) {
            unsigned next = devices[selected].preference;
            if (next == first) {
                unsigned other = second;
                if (!other || other == next) {
                    other = next == 1 ? 2 : 1;
                    for (int i = 0; i < count; i++) if (i != selected) { other = devices[i].preference; break; }
                }
                choice = usbPlayerProfile(other, next);
            } else {
                unsigned other = (second == next) ? first : second;
                if (!other || other == next) {
                    other = next == 1 ? 2 : 1;
                    for (int i = 0; i < count; i++) if (i != selected) { other = devices[i].preference; break; }
                }
                choice = usbPlayerProfile(next, other);
            }
        }
        /* Optional Select shortcut directly assigns to P2 */
        if (count && getKeyOn(KEY_SELECT)) {
            unsigned next = devices[selected].preference, other = first;
            if (other == next) other = second;
            if (!other || other == next) {
                other = next == 1 ? 2 : 1;
                for (int i = 0; i < count; i++) if (i != selected) { other = devices[i].preference; break; }
            }
            choice = usbPlayerProfile(other, next);
        }
        if (getKeyOn(KEY_SQUARE) || getKey(KEY_LEFT) || getKey(KEY_RIGHT)) {
            if (shown) choice = usbPlayerProfile(usbPlayerSecond(shown), usbPlayerFirst(shown));
            else if (count >= 2) choice = usbPlayerProfile(devices[1].preference, devices[0].preference);
        }
        if (getKeyOn(KEY_TRIANGLE)) choice = 0;

        shown = choice ? choice : usbPlayersAutoPreference();
        primary = -1; secondary = -1;
        for (int i = 0; i < count; i++) {
            if (devices[i].preference == usbPlayerFirst(shown)) primary = i;
            if (devices[i].preference == usbPlayerSecond(shown)) secondary = i;
        }

        int pt = uiIsPt();
        modernUIFrame(pt ? "Jogadores" : "Players");

        /* Status mode pill on top right */
        {
            const char *modeTxt = choice ? "MANUAL" : (pt ? "AUTOMÁTICO" : "AUTOMATIC");
            int mw = barWidth(modeTxt) + 20;
            int mx = 616 - mw;
            panel(mx, 17, mw, 24, 6, choice ? focusColor() : rowSurfaceColor());
            fntRenderString(barFont, mx + mw / 2, 21, ALIGN_HCENTER, 0, 0, modeTxt,
                            textTint(choice ? accentColor() : mutedInkColor()));
        }

        /* Compact P1 / P2 summary cards (y=72..136) */
        for (int player = 0; player < 2; player++) {
            int x = 24 + player * 304, index = player ? secondary : primary;
            modernUIPanel(x, 72, 288, 64);
            if (index >= 0) solid(x, 82, 3, 44, accentColor());
            modernUILabel(barFont, x + 16, 82, 256, player ? (pt ? "JOGADOR 2" : "PLAYER 2") : (pt ? "JOGADOR 1" : "PLAYER 1"),
                          textTint(index >= 0 ? accentColor() : mutedInkColor()));
            const char *name = index < 0 ? (pt ? "Vazio" : "Empty") : usbPlayerName(devices[index].vid, devices[index].pid);
            if (index >= 0 && devices[index].vid == 0x2dc8 && devices[index].pid == 0x310b) name = "8BitDo Leverless";
            modernUILabel(FNT_DEFAULT, x + 16, 104, 256, name, textTint(index >= 0 ? inkColor() : mutedInkColor()));
        }

        /* Connected Controllers List (y=156..412) */
        modernUILabel(barFont, 24, 154, 300, pt ? "CONTROLES DETECTADOS" : "DETECTED CONTROLLERS", textTint(mutedInkColor()));
        if (!count) {
            modernUIPanel(24, 180, 592, 96);
            text(320, 218, 540, pt ? "Conecte um controle PS2 ou USB para configurar." : "Connect a PS2 or USB controller to configure.", mutedInkColor(), 0);
        } else {
            int offset = selected >= 4 ? selected - 3 : 0;
            for (int i = offset; i < count && i < offset + 4; i++) {
                int y = 180 + (i - offset) * 56;
                char label[96], detail[96];
                modernUIRow(24, y, 592, 48, i == selected, 0);
                snprintf(label, sizeof(label), "%s%s", usbPlayerName(devices[i].vid, devices[i].pid),
                         (devices[i].preference & 8) ? " #2" : "");
                modernUILabel(FNT_DEFAULT, 40, y + 6, 400, label, textTint(inkColor()));
                if (devices[i].source == 2)
                    snprintf(detail, sizeof(detail), pt ? "PS2 · Porta %d%s" : "PS2 · Port %d%s", devices[i].slot + 1,
                             devices[i].buttons ? (pt ? "  ·  Pressionado" : "  ·  Pressed") : "");
                else
                    snprintf(detail, sizeof(detail), "USB · %04X:%04X%s", devices[i].vid, devices[i].pid,
                             devices[i].buttons ? (pt ? "  ·  Pressionado" : "  ·  Pressed") : "");
                modernUILabel(barFont, 40, y + 27, 420, detail, textTint(devices[i].buttons ? accentColor() : mutedInkColor()));

                const char *role = i == primary ? "P1" : i == secondary ? "P2" : (pt ? "Reserva" : "Standby");
                int rw = 76;
                panel(604 - rw, y + 12, rw, 24, 6, (i == primary || i == secondary) ? focusColor() : panelColor());
                fntRenderString(barFont, 604 - rw / 2, y + 16, ALIGN_HCENTER, 0, 0, role,
                                textTint((i == primary || i == secondary) ? accentColor() : mutedInkColor()));
            }
            if (count > 4) text(622, 396, 16, selected < count - 1 ? "v" : "^", accentColor(), 0);
        }

        /* Single clean Action Bar on bottom (y=440..480) */
        buttonHint(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, pt ? "Alternar P1/P2" : "Toggle P1/P2", 24, 448, 176);
        buttonHint(SQUARE_ICON, pt ? "Inverter" : "Swap", 216, 448, 120);
        buttonHint(TRIANGLE_ICON, "Auto", 352, 448, 96);
        buttonHint(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, pt ? "Salvar e voltar" : "Save & Back", 460, 448, 168);

        int back = getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE);
        guiEndFrame();
        if (back) { readPads(); return choice; }
    }
}

int modernUIColorPicker(int current)
{
    static const char *namesPt[12] = {"Azul", "Lilás", "Rosa", "Menta", "Turquesa", "Coral",
                                      "Pêssego", "Vermelho", "Índigo", "Grafite", "Prata", "Dourado"};
    static const char *namesEn[12] = {"Blue", "Lilac", "Rose", "Mint", "Teal", "Coral",
                                      "Peach", "Red", "Indigo", "Graphite", "Silver", "Gold"};
    int pt = uiIsPt();
    const char **names = pt ? namesPt : namesEn;
    int initial = gModernAccent, choice = (current >= 0 && current < 12) ? current : 0;
    while (1) {
        guiStartFrame();
        readPads();
        int cancel = getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE);
        int accept = getKeyOn(gSelectButton);
        if (getKey(KEY_UP)) choice = choice % 6 == 0 ? choice + 5 : choice - 1;
        else if (getKey(KEY_DOWN)) choice = choice % 6 == 5 ? choice - 5 : choice + 1;
        else if (getKey(KEY_LEFT) || getKey(KEY_RIGHT)) choice = (choice + 6) % 12;
        gModernAccent = choice;
        modernUIFrame(pt ? "Cor da interface" : "Interface Color");
        for (int i = 0; i < 12; i++) {
            int x = 32 + (i / 6) * 296, y = 80 + (i % 6) * 56;
            modernUIRow(x, y, 280, 48, i == choice, 0);
            panel(x + 16, y + 12, rmWideScale(24), 24, 6, rgba(accents[i][0], accents[i][1], accents[i][2], 128));
            modernUILabel(FNT_DEFAULT, x + 52, y + 14, 212, names[i], textTint(inkColor()));
        }
        guiDrawIconAndText(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, _STR_ACCEPT, FNT_DEFAULT, 176, 448, textTint(inkColor()));
        guiDrawIconAndText(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _STR_BACK, FNT_DEFAULT, 368, 448, textTint(inkColor()));
        guiEndFrame();
        if (cancel) { gModernAccent = initial; readPads(); return current; }
        if (accept) { readPads(); return choice; }
    }
}

static void emptyLibrary(menu_list_t *first, menu_list_t *selected, item_list_t *list)
{
    int apps = list && list->mode == APP_MODE;
    int pops = list && list->mode == POPS_MODE;
    int pt = uiIsPt();
    modernUIBackground();
    libraryTopBar(first, selected, 0, 0, 0);
    ouroborosDrawBadge(320, 152, 72, 128);
    const char *heading = apps
        ? (pt ? "Nenhum aplicativo encontrado" : "No applications found")
        : pops
            ? (pt ? "Nenhum jogo de PS1 encontrado" : "No PS1 games found")
            : (pt ? "Nenhum jogo encontrado" : "No games found");
    text(320, 212, 480, heading, inkColor(), 0);
    const char *hint = apps
        ? (pt ? "Adicione aplicativos na pasta APPS/ e atualize a lista." : "Add applications to APPS/ and refresh the list.")
        : pops
            ? (pt ? "Coloque jogos em EMBER/games/ (ember.elf + bios.bin) ou .VCD em POPS/." : "Place games in EMBER/games/ (ember.elf + bios.bin) or .VCD in POPS/.")
            : (list && list->mode == ETH_MODE)
                ? (pt ? "Confira a conexão de rede e a pasta compartilhada." : "Check your network connection and shared folder.")
                : (pt ? "Verifique o dispositivo conectado e as pastas CD/DVD." : "Check your connected device and CD/DVD folders.");
    text(320, 252, 484, hint, mutedInkColor(), 0);
    text(320, 304, 464, selected && selected->item ? menuItemGetText(selected->item) : (pt ? "Ative um dispositivo nas configurações." : "Enable a device in Settings."), accentColor(), 0);
    solid(0, 440, 640, 40, railColor());
    solid(0, 440, 640, 1, hairlineColor());
    buttonHint(RIGHT_ICON, pt ? "Dispositivo" : "Device", 56, 448, 192);
    buttonHint(SELECT_ICON, pt ? "Atualizar" : "Refresh", 268, 448, 168);
    buttonHint(START_ICON, "Menu", 464, 448, 132);
}

/* Classic Ouroboros Library Layout (5-thumb vertical strip + Large Cover + Right Logo/Title/Disc) */
void modernUIRender(menu_list_t *first, menu_list_t *selected)
{
    modernUISetCategory(-1, 0);
    int k, i, totalCount = 0, currentIdx = 0;
    int cw = rmWideScale(204), cx = 104, thumbw = rmWideScale(52);
    submenu_list_t *item, *p, *thumbs[5];
    item_list_t *list;
    ui_art_record *r;
    GSTEXTURE *cover, *bg, *logo;
    static int fontReady = 0;
    if (!fontReady) { barFont = fntLoadFile(NULL, 15); if (barFont < 0) barFont = FNT_DEFAULT; fontReady = 1; }
    if (!selected || !selected->item) { gLastBgTex = NULL; gLastHeroItem = NULL; emptyLibrary(first, selected, NULL); return; }
    if (gLastSelectedDevice != selected) {
        gLastSelectedDevice = selected;
        gLastBgTex = NULL;
        gBgFadeAlpha = 24;
        gLastHeroItem = NULL;
    }
    list = selected->item->userdata;
    item = selected->item->current;
    if (!item) { gLastBgTex = NULL; gLastHeroItem = NULL; emptyLibrary(first, selected, list); return; }

    static unsigned nextCacheAttempt;
    if ((unsigned)guiFrameId >= nextCacheAttempt) {
        int created = 0;
        for (k = 0; k < 4; k++) if (!art[k]) {
            int slots = (k == 0) ? 14 : (k == 1 ? 3 : (k == 2 ? 4 : 2));
            art[k] = cacheInitCache(k >= 2 ? -22 : -21, "ART", 1, patterns[k], slots);
            if (art[k]) created = 1;
        }
        if (created) modernUIReset();
        nextCacheAttempt = (unsigned)guiFrameId + 120;
    }

    /* O(1) cached game counter (respects Favorites-Only filter too!) */
    static submenu_list_t *cachedSubmenu = NULL, *cachedItem = NULL;
    static int cachedIdx = 0, cachedTotal = 0, cachedFavMode = -1;
    if (cachedSubmenu != selected->item->submenu || cachedItem != item || cachedFavMode != gFavOnlyFilter) {
        cachedTotal = 0;
        cachedIdx = 0;
        for (p = selected->item->submenu; p; p = p->next) {
            if (gFavOnlyFilter && list && list->itemGetStartup) {
                const char *sid = list->itemGetStartup(list, p->item.id);
                if (!sid || !modernUIIsFavorite(sid)) continue;
            }
            if (p == item) cachedIdx = cachedTotal;
            cachedTotal++;
        }
        cachedSubmenu = selected->item->submenu;
        cachedItem = item;
        cachedFavMode = gFavOnlyFilter;
    }
    currentIdx = cachedIdx;
    totalCount = cachedTotal;

    /* Strict priority waterfall (I/O thread at priority 33 < GUI 31, zero frame drops!):
     * 1. Selected Cover queues IMMEDIATELY at 1 idle frame (~16ms)
     * 2. Selected BG queues right after Cover settles (never competes with Cover!)
     * 3. Selected Logo queues right after BG settles
     * 4. Side thumbnail strip prefetches only after 12 idle frames (~200ms) so fast scrolling
     *    NEVER gets stuck behind a slow USB 1.1 / SMB thumbnail read!
     */
    r = record(list, item);
    int canLoadCover = (guiInactiveFrames >= 1);
    int canLoadBg    = (guiInactiveFrames >= 2 && artSlotSettled(r, 0));
    int canLoadLogo  = (guiInactiveFrames >= 2 && artSlotSettled(r, 0) && artSlotSettled(r, 1));
    int canLoadThumb = (guiInactiveFrames >= 12);
    cover = canLoadCover ? texture(r, 0) : texturePeek(r, 0);
    bg    = canLoadBg    ? texture(r, 1) : texturePeek(r, 1);
    logo  = canLoadLogo  ? texture(r, 2) : texturePeek(r, 2);
    int hasBg = (bg && bg->Mem) ? 1 : 0;

    /* 1. Full-bleed clean backdrop with snappy 50ms fade-in */
    if (bg != gLastBgTex) {
        gLastBgTex = bg;
        gBgFadeAlpha = hasBg ? 48 : 128;
    }
    if (gBgFadeAlpha < 128) {
        gBgFadeAlpha += 28;
        if (gBgFadeAlpha > 128) gBgFadeAlpha = 128;
    }

    /* Single-pass opaque hardware-darkened backdrop when settled (3x less GS fillrate!) */
    if (hasBg) {
        if (gBgFadeAlpha >= 128) {
            picture(bg, 0, 0, 640, 480, 0, 1, rgba(64, 66, 72, 128));
        } else {
            int lum = 5 + (gBgFadeAlpha * 59) / 128;
            picture(bg, 0, 0, 640, 480, 0, 1, rgba(lum, lum + 1, lum + 5, 128));
        }
    } else {
        modernUIBackground();
    }

    /* 2. Editorial Full-Width Top Bar */
    libraryTopBar(first, selected, currentIdx, totalCount, hasBg);

    /* Smooth directional micro-slide when switching games up/down */
    static int lastHeroIdx = -1;
    static float heroSlideY = 0.0f;
    if (gLastHeroItem != item) {
        heroSlideY = (gLastHeroItem && lastHeroIdx >= 0 && currentIdx < lastHeroIdx) ? -12.0f : 12.0f;
        gLastHeroItem = item;
        lastHeroIdx = currentIdx;
    }
    heroSlideY *= 0.76f;
    if (fabsf(heroSlideY) < 0.35f) heroSlideY = 0.0f;
    int hs = (int)(heroSlideY + (heroSlideY >= 0 ? 0.5f : -0.5f));

    /* 3. Left Vertical Thumbnail Strip (up to 5 covers, respecting Favorites-Only filter) */
    {
        submenu_list_t *prevs[2] = {NULL, NULL};
        int nPrev = 0;
        for (p = item->prev; p && nPrev < 2; p = p->prev) {
            if (gFavOnlyFilter && list && list->itemGetStartup) {
                const char *sid = list->itemGetStartup(list, p->item.id);
                if (!sid || !modernUIIsFavorite(sid)) continue;
            }
            prevs[nPrev++] = p;
        }
        i = 0;
        for (int k2 = nPrev - 1; k2 >= 0; k2--) thumbs[i++] = prevs[k2];
        thumbs[i++] = item;
        for (p = item->next; p && i < 5; p = p->next) {
            if (gFavOnlyFilter && list && list->itemGetStartup) {
                const char *sid = list->itemGetStartup(list, p->item.id);
                if (!sid || !modernUIIsFavorite(sid)) continue;
            }
            thumbs[i++] = p;
        }
    }
    int thumbCount = i;
    int heroSettled = canLoadThumb && artSlotSettled(r, 0) && artSlotSettled(r, 1) && artSlotSettled(r, 2);
    int queuedThumb = 0;
    int isPs1Mode = (list && list->mode == POPS_MODE);
    int ch = isPs1Mode ? 216 : 286;
    cw = isPs1Mode ? rmWideScale(216) : rmWideScale(204);
    thumbw = isPs1Mode ? rmWideScale(48) : rmWideScale(52);
    int thumbh = isPs1Mode ? 48 : 52;
    int thumbStep = isPs1Mode ? 56 : 60;
    for (i = 0; i < thumbCount; i++) {
        int ty = (isPs1Mode ? 114 : 104) + i * thumbStep;
        int tx = 56 - thumbw / 2;
        ui_art_record *tr = record(list, thumbs[i]);
        GSTEXTURE *t = (thumbs[i] == item) ? cover : texturePeek(tr, 0);
        if (thumbs[i] != item && !t && heroSettled && !queuedThumb && !artSlotSettled(tr, 0) && !artQueueBusy()) {
            t = texture(tr, 0);
            queuedThumb = 1;
        }
        if (thumbs[i] == item) {
            panel(tx - 2, ty - 2, thumbw + 4, thumbh + 4, 8, accentColor());
        } else {
            panel(tx - 1, ty - 1, thumbw + 2, thumbh + 2, 7, hasBg ? rgba(255, 255, 255, 32) : hairlineColor());
        }
        if (t && t->Mem) picture(t, tx, ty, thumbw, thumbh, 6, 1, gDefaultCol);
        else {
            panel(tx, ty, thumbw, thumbh, 6, rowSurfaceColor());
            text(tx + thumbw / 2, ty + (thumbh - 22) / 2, thumbw - 4, isPs1Mode ? "PS1" : "PS2", mutedInkColor(), 0);
        }
        if (tr && modernUIIsFavorite(tr->startup)) {
            panel(tx + thumbw - rmWideScale(16), ty + 2, rmWideScale(14), 14, 4, rgba(10, 12, 16, 114));
            drawFavStar(tx + thumbw - rmWideScale(14), ty + 4, 10, rgba(242, 194, 72, 128));
        }
    }

    /* 4. Large Featured Cover in Center-Left (1:1 Square for PS1 Jewel Case, 2:3 Tall for PS2 Keep-Case) */
    int cy = (isPs1Mode ? 147 : 112) + hs;
    {
        u64 colors[2]; coverColors(r, cover, colors);
        panel(cx, cy + 6, cw, ch, 10, rgba(3, 5, 9, 98));
        gradientPanel(cx - 2, cy - 2, cw + 4, ch + 4, 10, colors[0], colors[1]);
    }
    if (!cover || !cover->Mem) cover = thmGetTexture(COVER_DEFAULT);
    picture(cover, cx, cy, cw, ch, 8, 1, gDefaultCol);

    /* 5. Right Column: Centered Clear Logo + Title + Favorite/Platform Pill + Shortcut Hint */
    int dx = cx + cw + 24;
    int dw = 616 - dx;
    int pt = uiIsPt();
    int titleY;
    if (logo && logo->Mem) {
        contain(logo, dx - 4, 162 + hs, dw + 8, 112);
        titleY = 286 + hs;
    } else {
        titleY = 228 + hs;
    }
    text(dx + dw / 2, titleY, dw, submenuItemGetText(&item->item), hasBg ? rgba(244, 247, 252, 128) : inkColor(), hasBg);

    /* Subtle Game ID + Favorite / Last Played / PS1 Pill below title */
    {
        int isFav = r && modernUIIsFavorite(r->startup);
        int isPs1 = (list && list->mode == POPS_MODE);
        int isEmber = isPs1 && popsIsItemEmber(item->item.id);
        const char *lastPlayedId = NULL;
        config_set_t *cfgLast = configGetByType(CONFIG_LAST);
        if (cfgLast) configGetStr(cfgLast, "last_played", &lastPlayedId);
        int isLastPlayed = (r && r->startup[0] && lastPlayedId && lastPlayedId[0] && strcmp(r->startup, lastPlayedId) == 0);

        int metaY = titleY + 62;
        if (metaY > 382) metaY = 382;
        if (isFav || isLastPlayed || isPs1) {
            char tagTxt[64];
            if (isFav && isLastPlayed)
                snprintf(tagTxt, sizeof(tagTxt), "%s", pt ? "FAVORITO  ·  ÚLTIMO JOGADO" : "FAVORITE  ·  LAST PLAYED");
            else if (isLastPlayed && isPs1)
                snprintf(tagTxt, sizeof(tagTxt), "%s", isEmber
                    ? (pt ? "EMBER  ·  ÚLTIMO JOGADO" : "EMBER  ·  LAST PLAYED")
                    : (pt ? "PS1  ·  ÚLTIMO JOGADO" : "PS1  ·  LAST PLAYED"));
            else if (isLastPlayed)
                snprintf(tagTxt, sizeof(tagTxt), "%s", pt ? "ÚLTIMO JOGADO" : "LAST PLAYED");
            else if (isFav && isPs1)
                snprintf(tagTxt, sizeof(tagTxt), "%s", isEmber
                    ? (pt ? "EMBER  ·  FAVORITO" : "EMBER  ·  FAVORITE")
                    : (pt ? "PS1  ·  FAVORITO" : "PS1  ·  FAVORITE"));
            else if (isFav)
                snprintf(tagTxt, sizeof(tagTxt), "%s", pt ? "FAVORITO" : "FAVORITE");
            else
                snprintf(tagTxt, sizeof(tagTxt), "%s", isEmber ? "PLAYSTATION 1  ·  EMBER" : "PLAYSTATION 1  ·  VCD");

            int starExtra = isFav ? (rmWideScale(14) + 6) : 0;
            int pw = barWidth(tagTxt) + 20 + starExtra;
            if (pw > dw) pw = dw;
            int px = dx + (dw - pw) / 2;
            panel(px, metaY, pw, 22, 6, hasBg ? rgba(12, 14, 19, 114) : rowSurfaceColor());
            int textX = px + 10;
            if (isFav) {
                drawFavStar(textX, metaY + 4, 13, rgba(242, 194, 72, 128));
                textX += rmWideScale(13) + 6;
            }
            u64 badgeInk = isFav ? rgba(246, 206, 98, 128) : accentColor();
            modernUILabel(barFont, textX, metaY + 3, pw - (textX - px) - 6, tagTxt, textTint(badgeInk));
        } else if (r && r->startup[0] && (!list || list->mode != APP_MODE)) {
            fntRenderString(barFont, dx + dw / 2, metaY + 2, ALIGN_HCENTER, 0, 0, r->startup,
                            textTint(hasBg ? rgba(186, 196, 212, 110) : mutedInkColor()));
        }
    }

    /* Discreet shortcut micro-hint above bottom bar */
    fntRenderString(barFont, dx + dw / 2, 416, ALIGN_HCENTER, 0, 0,
                    pt ? "L1/R1 A-Z · L2 Só Fav · L3 Fav · R3 Buscar" : "L1/R1 A-Z · L2 Favs · L3 Fav · R3 Search",
                    textTint(hasBg ? rgba(190, 198, 214, 96) : rgba(118, 128, 146, 112)));

    /* 6. Editorial Full-Width Action Bar */
    libraryActionBar(hasBg);

    /* 7. Active Search Pill (R3 cycle / Back clear) */
    if (gSearchQueryBadge[0]) {
        char sLbl[112];
        if (gSearchMatchTotal > 1)
            snprintf(sLbl, sizeof(sLbl), pt ? "Busca: \"%s\" (%d/%d)  ·  R3 Próx.  ·  Voltar Limpa"
                                            : "Search: \"%s\" (%d/%d)  ·  R3 Next  ·  Back Clears",
                     gSearchQueryBadge, gSearchMatchIdx, gSearchMatchTotal);
        else
            snprintf(sLbl, sizeof(sLbl), pt ? "Busca: \"%s\" (1/1)  ·  Voltar Limpa"
                                            : "Search: \"%s\" (1/1)  ·  Back Clears",
                     gSearchQueryBadge);
        int sw = barWidth(sLbl) + 24;
        if (sw > 588) sw = 588;
        int sx = 616 - sw;
        floatingPanel(sx, 56, sw, 28);
        solid(sx, 62, 3, 16, accentColor());
        modernUILabel(barFont, sx + 12, 62, sw - 20, sLbl, textTint(inkColor()));
    }

    /* 7. Floating Alphabetical Jump Letter Badge (L1 / R1) */
    if (letterBadgeChar && letterBadgeUntil && clock() < letterBadgeUntil) {
        char btxt[2] = { letterBadgeChar, '\0' };
        int bw = rmWideScale(54), bh = 54;
        int bx = 320 - bw / 2, by = 66;
        floatingPanel(bx, by, bw, bh);
        solid(bx + 10, by + bh - 4, bw - 20, 3, accentColor());
        fntRenderString(FNT_DEFAULT, 320, by + 16, ALIGN_HCENTER, 0, 0, btxt, textTint(inkColor()));
    }
}

static const char *cfgField(config_set_t *cfg, const char *key, const char *fallback)
{
    const char *v = NULL;
    if (cfg && configGetStr(cfg, key, &v) && v && *v) return v;
    return fallback;
}

static const char *cfgCleanToken(config_set_t *cfg, const char *key1, const char *key2, char *buf, size_t bufSz)
{
    const char *v = NULL;
    if (cfg && key1 && configGetStr(cfg, key1, &v) && v && *v) {
        /* ok */
    } else if (cfg && key2 && configGetStr(cfg, key2, &v) && v && *v) {
        /* ok */
    } else {
        return NULL;
    }
    const char *slash = strrchr(v, '/');
    if (slash && slash[1])
        v = slash + 1;
    snprintf(buf, bufSz, "%s", v);
    return buf[0] ? buf : NULL;
}

void modernUIInfoToggleFullscreen(menu_list_t *selected)
{
    if (gInfoFullscreenShot) {
        gInfoFullscreenShot = 0;
        return;
    }
    if (!selected || !selected->item || !selected->item->current)
        return;
    for (int k = 4; k < 6; k++) {
        if (!art[k]) art[k] = cacheInitCache(-21, "ART", 1, patterns[k], 2);
    }
    ui_art_record *r = record(selected->item->userdata, selected->item->current);
    GSTEXTURE *s1 = texturePeek(r, 4);
    GSTEXTURE *s2 = texturePeek(r, 5);
    if (s1 && s1->Mem)
        gInfoFullscreenShot = 1;
    else if (s2 && s2->Mem)
        gInfoFullscreenShot = 2;
}

void modernUIInfoStepFullscreen(menu_list_t *selected, int dir)
{
    if (!gInfoFullscreenShot || !selected || !selected->item || !selected->item->current)
        return;
    ui_art_record *r = record(selected->item->userdata, selected->item->current);
    GSTEXTURE *s1 = texturePeek(r, 4);
    GSTEXTURE *s2 = texturePeek(r, 5);
    int has1 = (s1 && s1->Mem) ? 1 : 0;
    int has2 = (s2 && s2->Mem) ? 1 : 0;
    if (has1 && has2) {
        gInfoFullscreenShot = (gInfoFullscreenShot == 1) ? 2 : 1;
    } else if (has1) {
        gInfoFullscreenShot = 1;
    } else if (has2) {
        gInfoFullscreenShot = 2;
    }
    (void)dir;
}

/* Dedicated Ouroboros 2.0 Game Info screen matching the rest of the OS */
void modernUIInfo(menu_list_t *selected, submenu_list_t *item, config_set_t *itemConfig)
{
    static int fontReady = 0;
    if (!fontReady) { barFont = fntLoadFile(NULL, 15); if (barFont < 0) barFont = FNT_DEFAULT; fontReady = 1; }
    if (!selected || !selected->item || !item) { modernUIFrame(_l(_STR_INFO)); return; }

    item_list_t *list = selected->item->userdata;
    const char *title = submenuItemGetText(&item->item);
    const char *startupId = (list && list->itemGetStartup) ? list->itemGetStartup(list, item->item.id) : NULL;
    int pt = uiIsPt();

    /* Lazy-init SCR & SCR2 caches only when Info screen is opened */
    for (int k = 4; k < 6; k++) {
        if (!art[k]) art[k] = cacheInitCache(-21, "ART", 1, patterns[k], 2);
    }
    ui_art_record *r = record(list, item);
    int canLoadScr = (guiInactiveFrames >= 3);
    GSTEXTURE *scr1 = canLoadScr ? texture(r, 4) : texturePeek(r, 4);
    GSTEXTURE *scr2 = canLoadScr ? texture(r, 5) : texturePeek(r, 5);
    int hasScr1 = (scr1 && scr1->Mem) ? 1 : 0;
    int hasScr2 = (scr2 && scr2->Mem) ? 1 : 0;

    /* Fullscreen Screenshot Lightbox Mode */
    if (gInfoFullscreenShot > 0) {
        GSTEXTURE *activeShot = (gInfoFullscreenShot == 2 && hasScr2) ? scr2 : (hasScr1 ? scr1 : (hasScr2 ? scr2 : NULL));
        int activeIdx = (activeShot == scr2) ? 2 : 1;
        int totalShots = hasScr1 + hasScr2;
        if (!activeShot) {
            gInfoFullscreenShot = 0;
        } else {
            modernUIBackground();
            picture(activeShot, 12, 8, 616, 424, 8, 0, gDefaultCol);
            solid(0, 440, 640, 40, railColor());
            solid(0, 440, 640, 1, hairlineColor());
            char shotMeta[128];
            snprintf(shotMeta, sizeof(shotMeta), "%s  ·  %s %d / %d",
                     title, pt ? "Captura" : "Screenshot", (totalShots == 1) ? 1 : activeIdx, totalShots);
            modernUILabel(barFont, 24, 452, 360, shotMeta, textTint(inkColor()));
            if (totalShots > 1)
                buttonHint(RIGHT_ICON, pt ? "Alternar" : "Switch", 392, 448, 118);
            buttonHint(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, pt ? "Fechar" : "Close", 516, 448, 108);
            return;
        }
    }

    int isFav = startupId && modernUIIsFavorite(startupId);
    modernUIFrame(title);
    {
        int infoIdx = 0, infoTotal = 0;
        for (submenu_list_t *p = selected->item->submenu; p; p = p->next) {
            if (p == item) infoIdx = infoTotal;
            infoTotal++;
        }
        char rightMeta[96];
        if (startupId && *startupId && infoTotal > 1)
            snprintf(rightMeta, sizeof(rightMeta), "%s  ·  %02d / %02d", startupId, infoIdx + 1, infoTotal);
        else if (startupId && *startupId)
            snprintf(rightMeta, sizeof(rightMeta), "%s", startupId);
        else if (infoTotal > 1)
            snprintf(rightMeta, sizeof(rightMeta), "%02d / %02d", infoIdx + 1, infoTotal);
        else
            rightMeta[0] = 0;
        int rightX = 616;
        if (rightMeta[0]) {
            int rw = barWidth(rightMeta);
            rightX -= rw;
            fntRenderString(barFont, rightX, 20, ALIGN_NONE, 0, 0, rightMeta, textTint(mutedInkColor()));
            rightX -= 10;
        }
        if (isFav) {
            drawFavStar(rightX - rmWideScale(15), 20, 15, rgba(242, 194, 72, 128));
            rightX -= rmWideScale(15) + 10;
        }
        int plays = modernUIGetPlayCount(startupId);
        if (plays > 0) {
            char playPill[28];
            snprintf(playPill, sizeof(playPill), pt ? "Jogado %dx" : "Played %dx", plays);
            int pw = barWidth(playPill) + 14;
            if (rightX - pw > 240) {
                rightX -= pw;
                panel(rightX, 17, pw, 22, 6, focusColor());
                fntRenderString(barFont, rightX + pw / 2, 20, ALIGN_HCENTER, 0, 0, playPill, textTint(accentColor()));
            }
        }
    }

    /* Resolve real metadata from itemConfig */
    char sizeBuf[48] = "—";
    const char *sizeStr = NULL;
    int sizeInt = 0;
    if (itemConfig && configGetStr(itemConfig, CONFIG_ITEM_SIZE, &sizeStr) && sizeStr && *sizeStr) {
        snprintf(sizeBuf, sizeof(sizeBuf), "%s", sizeStr);
    } else if (itemConfig && configGetInt(itemConfig, CONFIG_ITEM_SIZE, &sizeInt) && sizeInt > 0) {
        snprintf(sizeBuf, sizeof(sizeBuf), "%d MiB", sizeInt);
    }
    const char *media = cfgField(itemConfig, CONFIG_ITEM_MEDIA, "");
    const char *format = cfgField(itemConfig, CONFIG_ITEM_FORMAT, "");
    const char *genre = cfgField(itemConfig, "Genre", "—");
    const char *release = cfgField(itemConfig, "Release", "—");
    const char *developer = cfgField(itemConfig, "Developer", "—");
    const char *desc = cfgField(itemConfig, "Description", NULL);

    char playersBuf[32], vmodeBuf[24];
    const char *players = cfgCleanToken(itemConfig, "PlayersText", "Players", playersBuf, sizeof(playersBuf));
    const char *vmodeMeta = cfgCleanToken(itemConfig, "VmodeText", "Vmode", vmodeBuf, sizeof(vmodeBuf));
    if (vmodeMeta) {
        for (int c = 0; vmodeBuf[c]; c++)
            if (vmodeBuf[c] >= 'a' && vmodeBuf[c] <= 'z') vmodeBuf[c] -= 32;
    }

    /* Check active per-game features (VMC / GSM / Cheats / Ember Multi-Disc & Cheats) */
    char vmcTmp0[32] = "", vmcTmp1[32] = "";
    int gsmOn = 0, chtOn = 0, emberMulti = 0, emberCheats = 0;
    if (itemConfig) {
        configGetVMC(itemConfig, vmcTmp0, sizeof(vmcTmp0), 0);
        configGetVMC(itemConfig, vmcTmp1, sizeof(vmcTmp1), 1);
        configGetInt(itemConfig, CONFIG_ITEM_ENABLEGSM, &gsmOn);
        configGetInt(itemConfig, CONFIG_ITEM_ENABLECHEAT, &chtOn);
    }
    if (list && list->mode == POPS_MODE && popsIsItemEmber(item->item.id)) {
        popsGetEmberGameInfo(item->item.id, NULL, 0, NULL, 0, NULL, NULL, 0, &emberMulti, &emberCheats);
    }
    int hasVmc = (vmcTmp0[0] != '\0' || vmcTmp1[0] != '\0');

    /* Left Card: Technical Specs (x=24, y=72, w=316, h=172) */
    modernUIPanel(24, 72, 316, 172);
    modernUILabel(barFont, 40, 84, 152, pt ? "FICHA TÉCNICA" : "TECHNICAL SPECS", textTint(accentColor()));

    /* Clean dark pills for Format, Media, Vmode, and active VMC/GSM/CHT/Ember features */
    int pillX = 326;
    const char *pills[5];
    int pillAccent[5], nPills = 0;
    if (*format)   { pills[nPills] = format; pillAccent[nPills++] = 1; }
    if (*media)    { pills[nPills] = media;  pillAccent[nPills++] = 0; }
    else if (vmodeMeta) { pills[nPills] = vmodeBuf; pillAccent[nPills++] = 0; }
    if (emberMulti  && nPills < 5) { pills[nPills] = "MULTI"; pillAccent[nPills++] = 1; }
    if (emberCheats && nPills < 5) { pills[nPills] = "CHT";   pillAccent[nPills++] = 1; }
    if (hasVmc && nPills < 5) { pills[nPills] = "VMC"; pillAccent[nPills++] = 1; }
    if (gsmOn  && nPills < 5) { pills[nPills] = "GSM"; pillAccent[nPills++] = 1; }
    if (chtOn  && nPills < 5) { pills[nPills] = "CHT"; pillAccent[nPills++] = 1; }

    for (int p = 0; p < nPills; p++) {
        int pw = barWidth(pills[p]) + 12;
        if (pillX - pw < 176) break;
        pillX -= pw;
        panel(pillX, 82, pw, 22, 5, pillAccent[p] ? focusColor() : rowSurfaceColor());
        fntRenderString(barFont, pillX + pw / 2, 85, ALIGN_HCENTER, 0, 0, pills[p],
                        textTint(pillAccent[p] ? inkColor() : mutedInkColor()));
        pillX -= 5;
    }
    solid(40, 110, 284, 1, hairlineColor());

    char sizeAndPlayers[64];
    if (players && *players)
        snprintf(sizeAndPlayers, sizeof(sizeAndPlayers), "%s  ·  %sP", sizeBuf, players);
    else
        snprintf(sizeAndPlayers, sizeof(sizeAndPlayers), "%s", sizeBuf);

    const char *specLabels[4] = {
        players ? (pt ? "Tam. / Jog." : "Size / Pl.") : (pt ? "Tamanho" : "Size"),
        pt ? "Gênero" : "Genre",
        pt ? "Lançamento" : "Release",
        pt ? "Desenvolvedor" : "Developer"
    };
    const char *specValues[4] = {sizeAndPlayers, genre, release, developer};
    for (int i = 0; i < 4; i++) {
        int ry = 122 + i * 28;
        modernUILabel(barFont, 40, ry, 108, specLabels[i], textTint(mutedInkColor()));
        modernUILabel(barFont, 152, ry, 172, specValues[i], textTint(inkColor()));
    }

    /* Right Card: Description (x=352, y=72, w=264, h=172) */
    modernUIPanel(352, 72, 264, 172);
    modernUILabel(barFont, 368, 84, 232, pt ? "DESCRIÇÃO" : "DESCRIPTION", textTint(accentColor()));
    solid(368, 110, 232, 1, hairlineColor());
    if (desc && *desc) {
        modernUIWrappedLabelMax(barFont, 368, 122, 232, desc, textTint(inkColor()), 1, 6);
    } else {
        modernUIWrappedLabelMax(barFont, 368, 122, 232, pt ? "Nenhuma descrição cadastrada para este título." : "No description available for this title.", textTint(mutedInkColor()), 1, 6);
    }

    /* Bottom Gallery: Screenshots SCR & SCR2 (y=256..424, height=168) */
    int shotY = 256, shotW = 290, shotH = 168;
    int shotXs[2] = {24, 326};
    GSTEXTURE *shots[2] = {scr1, scr2};
    for (int i = 0; i < 2; i++) {
        int sx = shotXs[i];
        modernUIPanel(sx, shotY, shotW, shotH);
        if (shots[i] && shots[i]->Mem) {
            picture(shots[i], sx + 4, shotY + 4, shotW - 8, shotH - 8, 6, 1, gDefaultCol);
        } else {
            text(sx + shotW / 2, shotY + shotH / 2 - 8, shotW - 24,
                 i == 0 ? (pt ? "Captura 1 indisponível" : "Screenshot 1 unavailable") : (pt ? "Captura 2 indisponível" : "Screenshot 2 unavailable"), mutedInkColor(), 0);
        }
    }

    /* Unified Full-Width Bottom Action Bar (y=440..480) */
    buttonHint(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, _l(_STR_RUN), 44, 448, 132);
    if (hasScr1 || hasScr2)
        buttonHint(SQUARE_ICON, pt ? "Ampliar" : "Zoom", 184, 448, 136);
    buttonHint(TRIANGLE_ICON, isFav ? (pt ? "Desfavoritar" : "Unfavorite") : (pt ? "Favorito" : "Favorite"),
               (hasScr1 || hasScr2) ? 328 : 244, 448, 156);
    buttonHint(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _l(_STR_BACK), 498, 448, 124);
}
