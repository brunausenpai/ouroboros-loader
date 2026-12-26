/* Ouroboros 2.0 (DEV38) — Complete UI Rebuild from Scratch.
 * Architecture:
 *  - Library: Full-bleed Hero Showcase + Horizontal 7-Cover Dock + Editorial Top/Action Bars
 *  - Settings / Forms: Split-Rail Console OS (full-bleed left rail + open right canvas)
 *  - Strict 8pt grid, WCAG-calibrated Light/Dark surfaces, purpose-driven elevation.
 * Device/input/menu callbacks remain owned by OPL.
 */
#include "include/opl.h"
#include "include/modern_ui.h"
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

#define UI_RECORDS 20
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

/* 12 WCAG-calibrated accent colors (compatible with saved user configs). */
static const unsigned char accents[12][3] = {
    {58, 142, 214},  {154, 114, 212}, {208, 102, 150}, {56, 168, 134},
    {42, 156, 174},  {218, 112, 96},  {218, 154, 86},  {224, 42, 54},
    {104, 108, 212}, {124, 134, 148}, {162, 176, 192}, {212, 168, 64}
};

static u64 rgba(int r, int g, int b, int a) { return GS_SETREG_RGBA(r, g, b, a); }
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
    static u32 pixels[64] __attribute__((aligned(128)));
    static GSTEXTURE fill;
    rm_quad_t q;
    if (!fill.Mem) {
        memset(&fill, 0, sizeof(fill));
        for (int i = 0; i < 64; i++) pixels[i] = 0x80808080;
        fill.Width = 8; fill.Height = 8; fill.PSM = GS_PSM_CT32;
        fill.Mem = pixels; fill.Filter = GS_FILTER_NEAREST; fill.Delayed = 1;
    }
    q.ul.x = rmScaleX(x); q.ul.y = rmScaleY(y);
    q.br.x = rmScaleX(x + w); q.br.y = rmScaleY(y + h);
    if (q.br.x <= q.ul.x || q.br.y <= q.ul.y) return;
    q.ul.u = q.br.u = 4; q.ul.v = q.br.v = 4;
    q.color = color; q.txt = &fill; rmDrawQuad(&q);
}

typedef struct { GSTEXTURE texture; u64 a, b; int used; } ui_panel;
static ui_panel panels[24];

static GSTEXTURE *panelTexture(u64 a, u64 b)
{
    int i, x, y, slot = -1;
    for (i = 0; i < 24; i++) {
        if (panels[i].texture.Mem && panels[i].a == a && panels[i].b == b) {
            panels[i].used = guiFrameId;
            return &panels[i].texture;
        }
        if (!panels[i].texture.Mem) slot = i;
    }
    if (slot < 0)
        for (i = 0; i < 24; i++)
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
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) {
        int sx, sy, coverage = 0, c; u32 pixel = 0;
        for (sy = 0; sy < 4; sy++) for (sx = 0; sx < 4; sx++) {
            float fx = x + (sx + 0.5f) / 4.0f, fy = y + (sy + 0.5f) / 4.0f;
            float dx = fx < 16 ? 16 - fx : (fx > 48 ? fx - 48 : 0);
            float dy = fy < 16 ? 16 - fy : (fy > 48 ? fy - 48 : 0);
            if (dx * dx + dy * dy <= 256.0f) coverage++;
        }
        for (c = 0; c < 4; c++) {
            int av = (a >> (c * 8)) & 255, bv = (b >> (c * 8)) & 255;
            int value = (av * (126 - x - y) + bv * (x + y)) / 126;
            if (c == 3) value = value * coverage / 16;
            pixel |= (u32)value << (c * 8);
        }
        ((u32 *)p->texture.Mem)[y * 64 + x] = pixel;
    }
    return &p->texture;
}

static void gradientPanel(int x, int y, int w, int h, int radius, u64 a, u64 b)
{
    GSTEXTURE *t = panelTexture(a, b);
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
        q.txt = t; q.color = gDefaultCol; rmDrawQuad(&q);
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
    for (row = 0; row < h;) {
        float band = 2.0f, inset = 0, d;
        rm_quad_t q;
        if (row >= radius && row < h - radius) band = h - 2 * radius;
        else {
            if (row < radius && row + band > radius) band = radius - row;
            else if (row + band > h) band = h - row;
            d = row < radius ? radius - (row + band * 0.5f) : (row + band * 0.5f) - (h - radius);
            inset = radius - sqrtf(fmaxf(0.0f, (float)(radius * radius) - d * d));
        }
        q.ul.x = (x + inset) * sx; q.ul.y = (y + row) * sy;
        q.br.x = (x + w - inset) * sx; q.br.y = (y + row + band) * sy;
        q.ul.u = u + uw * inset / w; q.br.u = u + uw * (w - inset) / w;
        q.ul.v = v + vh * row / h; q.br.v = v + vh * (row + band) / h;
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

static void rotatingDisc(GSTEXTURE *t, int x, int y, int w, int h)
{
    if (!t || !t->Mem || !t->Width || !t->Height) return;
    int tw = rmWideScale((int)t->Width), th = t->Height;
    if (tw * h > th * w) { th = th * w / tw; tw = w; }
    else { tw = tw * h / th; th = h; }
    float seconds = fmodf((float)clock() / CLOCKS_PER_SEC, 60.0f);
    rmDrawRotatedPixmap(t, x + (w - tw) / 2, y + (h - th) / 2, tw, th, seconds * 0.20943951f, gDefaultCol);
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
        GSTEXTURE *t = texture(r, 3);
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

static int barFont = FNT_DEFAULT;
static int barWidth(const char *s) { return rmUnScaleX(fntCalcDimensions(barFont, s)); }

/* Full-width editorial top bar with live Ouroboros emblem + device tabs + counter. */
static void libraryTopBar(menu_list_t *first, menu_list_t *selected, int currentIdx, int totalCount, int hasBg)
{
    menu_list_t *tabs[MODE_COUNT + 4], *p;
    const char *labels[MODE_COUNT + 4];
    int n = 0, i, x = 52, haveBDM = 0, haveHDD = 0, haveETH = 0, haveAPP = 0;

    for (p = first; p && n < MODE_COUNT; p = p->next) {
        item_list_t *list = p->item->userdata;
        if (list && list->mode < ETH_MODE && !p->item->visible && p != selected) continue;
        tabs[n] = p; labels[n++] = menuItemGetText(p->item);
        if (list) {
            if (list->mode < ETH_MODE) haveBDM = 1;
            if (list->mode == HDD_MODE) haveHDD = 1;
            if (list->mode == ETH_MODE) haveETH = 1;
            if (list->mode == APP_MODE) haveAPP = 1;
        }
    }
    if (!haveBDM) { tabs[n] = NULL; labels[n++] = "USB"; }
    if (!haveHDD) { tabs[n] = NULL; labels[n++] = "HDD"; }
    if (!haveETH) { tabs[n] = NULL; labels[n++] = "SMB"; }
    if (!haveAPP) { tabs[n] = NULL; labels[n++] = "APPS"; }

    u64 barBg = hasBg ? rgba(5, 6, 8, 114) : railColor();
    u64 barLine = hasBg ? rgba(255, 255, 255, 20) : hairlineColor();
    u64 activeInk = rgba(244, 247, 252, 128);
    u64 idleInk = hasBg ? rgba(176, 188, 206, 128) : mutedInkColor();

    solid(0, 0, 640, 48, barBg);
    solid(0, 48, 640, 1, barLine);
    ouroborosDrawBadge(26, 24, 24, 128);

    for (i = 0; i < n; i++) {
        int tw = barWidth(labels[i]) + 20;
        if (x + tw > 532) break;
        int isSel = (tabs[i] == selected);
        int enabled = tabs[i] && tabs[i]->item->visible;
        if (isSel) {
            solid(x + 8, 46, tw - 16, 2, accentColor());
        }
        u64 ink = isSel ? activeInk : (enabled ? activeInk : idleInk);
        fntRenderString(barFont, x + tw / 2, 16, ALIGN_HCENTER, 0, 0, labels[i], textTint(ink));
        x += tw;
    }

    if (totalCount > 0) {
        char counter[32];
        snprintf(counter, sizeof(counter), "%02d / %02d", currentIdx + 1, totalCount);
        int cw = barWidth(counter);
        fntRenderString(barFont, 616 - cw, 16, ALIGN_NONE, 0, 0, counter, textTint(idleInk));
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
    toastSaved = saved;
    toastUntil = clock() + 3 * CLOCKS_PER_SEC;
}

void modernUIClearToast(void) { toastUntil = 0; }

void modernUIDrawToast(void)
{
    if (!toastUntil || clock() >= toastUntil) return;
    floatingPanel(112, 368, 416, 56);
    solid(120, 380, 3, 32, toastSaved ? accentColor() : rgba(214, 48, 60, 128));
    text(320, 386, 384, toastSaved ? (uiIsPt() ? "Alterações salvas" : "Settings saved") : (uiIsPt() ? "Falha ao salvar. Confira o dispositivo." : "Save failed. Check your device."), inkColor(), 0);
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
        return "8BitDo XInput USB";
    }
    if (vid == 0x2345) return pid == 0xe02f ? "Machenike G5 Pro" : "Machenike XInput";
    if (vid == 0x045e) return "Microsoft Xbox 360 / XInput";
    if (vid == 0x046d) return pid == 0xc21f ? "Logitech F710" : "Logitech F310 / XInput";
    if (vid == 0x3537) return "GameSir XInput";
    if (vid == 0x37d7) return "Flydigi XInput";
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
    int pt = uiIsPt();
    modernUIBackground();
    libraryTopBar(first, selected, 0, 0, 0);
    ouroborosDrawBadge(320, 152, 72, 128);
    text(320, 212, 480, apps ? (pt ? "Nenhum aplicativo encontrado" : "No applications found") : (pt ? "Nenhum jogo encontrado" : "No games found"), inkColor(), 0);
    const char *hint = apps ? (pt ? "Adicione aplicativos e atualize a lista." : "Add applications and refresh the list.")
        : (list && list->mode == ETH_MODE) ? (pt ? "Confira a conexão de rede e a pasta compartilhada." : "Check your network connection and shared folder.")
        : (pt ? "Verifique o dispositivo conectado e as pastas CD/DVD." : "Check your connected device and CD/DVD folders.");
    text(320, 252, 464, hint, mutedInkColor(), 0);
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
            art[k] = cacheInitCache(k >= 2 ? -22 : -21, "ART", 1, patterns[k], k == 0 ? 11 : 2);
            if (art[k]) created = 1;
        }
        if (created) modernUIReset();
        nextCacheAttempt = (unsigned)guiFrameId + 120;
    }

    for (p = selected->item->submenu; p; p = p->next) {
        if (p == item) currentIdx = totalCount;
        totalCount++;
    }

    /* Non-blocking prioritized art loading for real PS2 USB 1.1 / SMB:
     * While scrolling (guiInactiveFrames < 8), only display already-cached textures
     * (0 I/O stalls -> locked 60fps scrolling). Once cursor rests, load strictly
     * one asset at a time: Cover -> BG -> Logo -> Visible Thumbs.
     */
    r = record(list, item);
    int canLoad = (guiInactiveFrames >= 8);
    cover = texturePeek(r, 0);
    bg    = texturePeek(r, 1);
    logo  = texturePeek(r, 2);
    if (canLoad) {
        if (!artSlotSettled(r, 0)) {
            if (!artQueueBusy()) cover = texture(r, 0);
        } else if (!artSlotSettled(r, 1)) {
            if (!artQueueBusy()) bg = texture(r, 1);
        } else if (!artSlotSettled(r, 2)) {
            if (!artQueueBusy()) logo = texture(r, 2);
        }
    }
    int hasBg = (bg && bg->Mem) ? 1 : 0;

    /* 1. Full-bleed clean backdrop with safe fade-in (never holds stale/freed prevBgTex across devices!) */
    if (bg != gLastBgTex) {
        gLastBgTex = bg;
        gBgFadeAlpha = hasBg ? 20 : 128;
    }
    if (gBgFadeAlpha < 128) {
        gBgFadeAlpha += 14;
        if (gBgFadeAlpha > 128) gBgFadeAlpha = 128;
    }

    modernUIBackground();
    if (hasBg) {
        picture(bg, 0, 0, 640, 480, 0, 1, rgba(128, 128, 128, gBgFadeAlpha));
        rmDrawRect(0, 0, 640, 480, rgba(5, 6, 8, 66));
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

    /* 3. Left Vertical Thumbnail Strip (up to 5 covers) */
    p = item;
    for (i = 0; i < 2 && p->prev; i++) p = p->prev;
    for (i = 0; i < 5 && p; i++, p = p->next) thumbs[i] = p;
    int thumbCount = i;
    int heroSettled = canLoad && artSlotSettled(r, 0) && artSlotSettled(r, 1) && artSlotSettled(r, 2);
    int queuedThumb = 0;
    for (i = 0; i < thumbCount; i++) {
        int ty = 104 + i * 60;
        int tx = 56 - thumbw / 2;
        ui_art_record *tr = record(list, thumbs[i]);
        GSTEXTURE *t = (thumbs[i] == item) ? cover : texturePeek(tr, 0);
        if (thumbs[i] != item && !t && heroSettled && !queuedThumb && !artSlotSettled(tr, 0) && !artQueueBusy()) {
            t = texture(tr, 0);
            queuedThumb = 1;
        }
        if (thumbs[i] == item) {
            panel(tx - 2, ty - 2, thumbw + 4, 56, 8, accentColor());
        } else {
            panel(tx - 1, ty - 1, thumbw + 2, 54, 7, hasBg ? rgba(255, 255, 255, 32) : hairlineColor());
        }
        if (t && t->Mem) picture(t, tx, ty, thumbw, 52, 6, 1, gDefaultCol);
        else {
            panel(tx, ty, thumbw, 52, 6, rowSurfaceColor());
            text(tx + thumbw / 2, ty + 14, thumbw - 4, "PS2", mutedInkColor(), 0);
        }
    }

    /* 4. Large Featured Cover in Center-Left */
    int cy = 112 + hs;
    {
        u64 colors[2]; coverColors(r, cover, colors);
        panel(cx, cy + 6, cw, 286, 10, rgba(3, 5, 9, 98));
        gradientPanel(cx - 2, cy - 2, cw + 4, 290, 10, colors[0], colors[1]);
    }
    if (!cover || !cover->Mem) cover = thmGetTexture(COVER_DEFAULT);
    picture(cover, cx, cy, cw, 286, 8, 1, gDefaultCol);

    /* 5. Right Column: Centered Clear Logo + Title (no spinning disc on main screen) */
    int dx = cx + cw + 24;
    int dw = 616 - dx;
    if (logo && logo->Mem) {
        contain(logo, dx - 4, 172 + hs, dw + 8, 114);
        text(dx + dw / 2, 298 + hs, dw, submenuItemGetText(&item->item), hasBg ? rgba(244, 247, 252, 128) : inkColor(), hasBg);
    } else {
        text(dx + dw / 2, 240 + hs, dw, submenuItemGetText(&item->item), hasBg ? rgba(244, 247, 252, 128) : inkColor(), hasBg);
    }

    /* 6. Editorial Full-Width Action Bar */
    libraryActionBar(hasBg);
}

static const char *cfgField(config_set_t *cfg, const char *key, const char *fallback)
{
    const char *v = NULL;
    if (cfg && configGetStr(cfg, key, &v) && v && *v) return v;
    return fallback;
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

    /* Lazy-init SCR & SCR2 caches only when Info screen is opened */
    for (int k = 4; k < 6; k++) {
        if (!art[k]) art[k] = cacheInitCache(-21, "ART", 1, patterns[k], 2);
    }
    ui_art_record *r = record(list, item);
    GSTEXTURE *scr1 = texture(r, 4);
    GSTEXTURE *scr2 = texture(r, 5);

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
        if (rightMeta[0]) {
            int rw = barWidth(rightMeta);
            fntRenderString(barFont, 616 - rw, 20, ALIGN_NONE, 0, 0, rightMeta, textTint(mutedInkColor()));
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

    /* Left Card: Technical Specs (x=24, y=72, w=316, h=172) */
    int pt = uiIsPt();
    modernUIPanel(24, 72, 316, 172);
    modernUILabel(barFont, 40, 84, 180, pt ? "FICHA TÉCNICA" : "TECHNICAL SPECS", textTint(accentColor()));

    /* Clean dark pills for Media (DVD/CD) and Format (ISO/UL/ZSO) */
    int pillX = 324;
    if (*format) {
        int pw = barWidth(format) + 16;
        pillX -= pw;
        panel(pillX, 82, pw, 22, 5, focusColor());
        fntRenderString(barFont, pillX + pw / 2, 85, ALIGN_HCENTER, 0, 0, format, textTint(inkColor()));
        pillX -= 8;
    }
    if (*media) {
        int pw = barWidth(media) + 16;
        pillX -= pw;
        panel(pillX, 82, pw, 22, 5, rowSurfaceColor());
        fntRenderString(barFont, pillX + pw / 2, 85, ALIGN_HCENTER, 0, 0, media, textTint(mutedInkColor()));
    }
    solid(40, 110, 284, 1, hairlineColor());

    const char *specLabels[4] = {
        pt ? "Tamanho" : "Size",
        pt ? "Gênero" : "Genre",
        pt ? "Lançamento" : "Release",
        pt ? "Desenvolvedor" : "Developer"
    };
    const char *specValues[4] = {sizeBuf, genre, release, developer};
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
    int labels[2] = {_STR_RUN, _STR_BACK};
    int icons[2] = {gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON,
                    gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON};
    int hx = guiAlignSubMenuHints(2, labels, icons, FNT_DEFAULT, 28, 1);
    hx = guiDrawIconAndText(icons[0], labels[0], FNT_DEFAULT, hx, 448, textTint(inkColor()));
    guiDrawIconAndText(icons[1], labels[1], FNT_DEFAULT, hx + 28, 448, textTint(inkColor()));
}
