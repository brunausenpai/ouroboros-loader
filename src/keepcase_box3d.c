#include "include/opl.h"
#include "include/gui.h"
#include "include/pad.h"
#include "include/renderman.h"
#include "include/fntsys.h"
#include "include/modern_ui.h"
#include "include/textures.h"
#include "include/sound.h"
#include "include/lang.h"
#include "include/keepcase_box3d.h"
#include "include/keepcase_case_art.h"
#include "include/keepcase_pdf.h"
#include "include/popssupport.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>
#include <ctype.h>
#include <setjmp.h>
#include <png.h>
#include <jpeglib.h>
#include <fcntl.h>
#include <unistd.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

typedef enum {
    KC_MODE_BOX = 0,
    KC_MODE_LAUNCHING,
    KC_MODE_MANUAL
} KcViewMode;

typedef struct {
    GSTEXTURE tex;
    int loaded;
    int origW;
    int origH;
} KcTex;

typedef struct { float x, y, z; } Vec3;
typedef struct { float x, y, z; } ProjPt;

typedef struct {
    ProjPt p[4];
    float sortZ;
    u64 color;
    GSTEXTURE *tex;
    float u0, v0, u1, v1;
    u8 opaqueTex;
} Face3D;

static menu_list_t *gBoxMenu = NULL;
static char gGameId[48];
static char gGameTitle[128];
static char gPrefix[128];
static int  gPlatformKind = 0; /* 0 = PS2, 1 = PS1, 2 = APP */

static KcViewMode gMode = KC_MODE_BOX;
static int gActionIdx = 0; /* 0=Jogar, 1=Abrir, 2=Disco, 3=Manual */
static int gLaunchSeq = 0;
static int gLaunchingOverlay = 0;
static float gLaunchTimer = 0.0f;
static float gInsertAnim = 0.0f;
static float gClock = 0.0f;
static int gSpineTried = 0;
static int gBackTried = 0;
static int gDiscTried = 0;
static int gManualChecked = 0;
static int gHasManual = 0;
static int gPdfLoadingPending = 0;

#define KC_MAX_PDF_BOOKMARKS 16
static struct {
    char gameId[48];
    int page;
} gPdfBookmarks[KC_MAX_PDF_BOOKMARKS];
static int gPdfBookmarkNext = 0;

/* Smooth shelf pull-out / put-back animation (0.0 = on Ouroboros shelf, 1.0 = centered 3D inspect) */
static float gPullAnim = 0.0f;
static int   gClosing = 0;

static float gYaw = 0.0f, gTargetYaw = 0.44f;
static float gPitch = 0.0f, gTargetPitch = 0.06f;
static float gZoom = 1.0f, gTargetZoom = 1.0f;
static float gOpenAnim = 0.0f;
static int   gIsOpen = 0;
static float gDiscPop = 0.0f;
static int   gDiscOut = 0;
static float gDiscSpin = 0.0f;
static int   gAutoRot = 0;

static KcTex gTexFront, gTexBack, gTexSpine, gTexDisc, gTexBg;
static GSTEXTURE *gSharedCov = NULL;
static GSTEXTURE *gSharedBg = NULL;
static GSTEXTURE *gSharedDisc = NULL;
static GSTEXTURE gCaseMoldTex;
static u8 *gCaseMoldIdx = NULL;
static u32 *gCaseMoldClut = NULL;
static GSTEXTURE gPs1TrayTex;
static u8 *gPs1TrayIdx = NULL;
static u32 *gPs1TrayClut = NULL;
static GSTEXTURE gBakedDiscTex;
static int gStaticTexReady = 0;
static KcPdfManual gPdf;

static GSTEXTURE *getFrontTex(void) { return gSharedCov ? gSharedCov : (gTexFront.loaded ? &gTexFront.tex : NULL); }
static GSTEXTURE *getBgTex(void)    { return gSharedBg ? gSharedBg : (gTexBg.loaded ? &gTexBg.tex : NULL); }
static GSTEXTURE *getDiscTex(void)  { return gSharedDisc ? gSharedDisc : (gTexDisc.loaded ? &gTexDisc.tex : &gBakedDiscTex); }

static char gToast[128];
static int  gToastTimer = 0;
static int  gUiFont = -1;

static u64 kcRgba(int r, int g, int b, int a) { return GS_SETREG_RGBA(r, g, b, a); }
static u64 kcTexWhite(void) { return GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00); }
static int kcIsPt(void)
{
    const char *l = lngGetValue();
    return (l && (strstr(l, "Portug") || strstr(l, "portug") || strstr(l, "PT")));
}

static const u8 *kcSpineGlyph5x7(char ch);

static void initStaticBakedTextures(void)
{
    if (gStaticTexReady) return;
    /* Full 256x256 GS_PSM_T8 (8-bit indexed + 256-entry 24-bit RGB CLUT):
       65 KB VRAM (4x smaller & faster than CT32) with 100% crisp 256x256 quality & ZERO dark banding! */
    if (!gCaseMoldIdx || !gCaseMoldClut) {
        gCaseMoldIdx  = (u8 *)memalign(128, (size_t)KC_CASE_TEX_W * (size_t)KC_CASE_TEX_H);
        gCaseMoldClut = (u32 *)memalign(128, 256 * 4);
        if (gCaseMoldIdx && gCaseMoldClut) {
            u32 sumR[256] = {0}, sumG[256] = {0}, sumB[256] = {0}, cnt[256] = {0};
            const u32 *src = (const u32 *)ef_case_rgba;
            int total = KC_CASE_TEX_W * KC_CASE_TEX_H;
            for (int i = 0; i < total; i++) {
                u32 px = src[i];
                u32 r = px & 0xFF, g = (px >> 8) & 0xFF, b = (px >> 16) & 0xFF;
                u32 lum = (r * 77 + g * 150 + b * 29) >> 8;
                if (lum > 255) lum = 255;
                gCaseMoldIdx[i] = (u8)lum;
                sumR[lum] += r; sumG[lum] += g; sumB[lum] += b; cnt[lum]++;
            }
            for (int i = 0; i < 256; i++) {
                u32 r, g, b;
                if (cnt[i]) {
                    r = sumR[i] / cnt[i];
                    g = sumG[i] / cnt[i];
                    b = sumB[i] / cnt[i];
                } else {
                    r = (u32)i; g = (u32)i; b = (u32)i;
                }
                gCaseMoldClut[i] = r | (g << 8) | (b << 16) | (0x80U << 24);
            }
            /* PS2 GS CSM1 CLUT swizzle (swap 8..15 with 16..23 per 32-entry block) */
            for (int i = 0; i < 256; i++) {
                if ((i & 0x18) == 8) {
                    u32 tmp = gCaseMoldClut[i];
                    gCaseMoldClut[i] = gCaseMoldClut[i + 8];
                    gCaseMoldClut[i + 8] = tmp;
                }
            }
        }
    }
    memset(&gCaseMoldTex, 0, sizeof(gCaseMoldTex));
    if (gCaseMoldIdx && gCaseMoldClut) {
        gCaseMoldTex.Width = KC_CASE_TEX_W;
        gCaseMoldTex.Height = KC_CASE_TEX_H;
        gCaseMoldTex.PSM = GS_PSM_T8;
        gCaseMoldTex.ClutPSM = GS_PSM_CT32;
        gCaseMoldTex.ClutStorageMode = GS_CLUT_STORAGE_CSM1;
        gCaseMoldTex.Mem = (u32 *)gCaseMoldIdx;
        gCaseMoldTex.Clut = gCaseMoldClut;
    } else {
        gCaseMoldTex.Width = KC_CASE_TEX_W;
        gCaseMoldTex.Height = KC_CASE_TEX_H;
        gCaseMoldTex.PSM = GS_PSM_CT32;
        gCaseMoldTex.Mem = (u32 *)ef_case_rgba;
    }
    gCaseMoldTex.Filter = GS_FILTER_LINEAR;
    gCaseMoldTex.Delayed = 1;
    rmInvalidateTexture(&gCaseMoldTex);

    memset(&gBakedDiscTex, 0, sizeof(gBakedDiscTex));
    gBakedDiscTex.Width = KC_DISC_TEX_W;
    gBakedDiscTex.Height = KC_DISC_TEX_H;
    gBakedDiscTex.PSM = GS_PSM_CT32;
    gBakedDiscTex.Filter = GS_FILTER_LINEAR;
    gBakedDiscTex.Delayed = 1;
    gBakedDiscTex.Mem = (u32 *)ef_disc_rgba;
    rmInvalidateTexture(&gBakedDiscTex);

    /* Procedural 1:1 Authentic PS1 Jewel Case Black Tray (256x256 T8 = 65 KB VRAM):
     * - Clear crystal-acrylic top/bottom/right outer walls
     * - Left ribbed dark-charcoal spine bar (~12% width)
     * - Recessed circular CD well with upper/lower finger cutouts
     * - Authentic 12-tooth starburst center CD spindle rosette */
    if (!gPs1TrayIdx || !gPs1TrayClut) {
        gPs1TrayIdx  = (u8 *)memalign(128, 256 * 256);
        gPs1TrayClut = (u32 *)memalign(128, 256 * 4);
        if (gPs1TrayIdx && gPs1TrayClut) {
            /* 0..199 = cool matte ABS charcoal ramp; 200..255 = crystal clear acrylic ramp */
            for (int i = 0; i < 200; i++) {
                u32 v = (u32)((i * 210) / 199);
                u32 r = v, g = (v * 258) >> 8, b = (v * 268) >> 8;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                gPs1TrayClut[i] = r | (g << 8) | (b << 16) | (0x80U << 24);
            }
            for (int i = 200; i < 256; i++) {
                int t = i - 200; /* 0..55 */
                u32 r = (u32)(118 + t * 2);
                u32 g = (u32)(128 + t * 2);
                u32 b = (u32)(142 + t * 2);
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                gPs1TrayClut[i] = r | (g << 8) | (b << 16) | (0x80U << 24);
            }
            /* PS2 GS CSM1 CLUT swizzle */
            for (int i = 0; i < 256; i++) {
                if ((i & 0x18) == 8) {
                    u32 tmp = gPs1TrayClut[i];
                    gPs1TrayClut[i] = gPs1TrayClut[i + 8];
                    gPs1TrayClut[i + 8] = tmp;
                }
            }

            const float wellCx = 143.0f, wellCy = 128.0f, wellR = 104.0f;
            for (int y = 0; y < 256; y++) {
                for (int x = 0; x < 256; x++) {
                    u8 px = 26;
                    /* 1. Outer crystal-clear polystyrene acrylic wall (top, bottom, right, and thin outer left edge) */
                    if (y < 7 || y >= 249 || x >= 249 || x < 4) {
                        int edgeDist = y < 7 ? y : (y >= 249 ? (255 - y) : (x >= 249 ? (255 - x) : x));
                        px = (edgeDist <= 1) ? 248 : ((edgeDist <= 3) ? 228 : 210);
                        /* Subtle inner acrylic seam */
                        if (edgeDist == 6) px = 204;
                    } else if (x < 35) {
                        /* 2. Authentic smooth matte-charcoal PS1 left hinge bar (Sketchfab PAL/Original ref!) */
                        int base = 48;
                        /* Soft curved cylinder sheen across the matte charcoal plastic bar */
                        if (x < 9) base = 36 + (x - 4) * 3;
                        else if (x > 29) base = 54 - (x - 29) * 5;
                        /* Subtle vertical highlight gradient */
                        int vGrad = (y < 28) ? 6 : ((y > 228) ? -5 : 0);
                        /* Crisp crystal acrylic divider seam right next to cover */
                        if (x == 33) base = 82;
                        else if (x == 34) base = 18;
                        int v = base + vGrad;
                        if (v < 10) v = 10;
                        if (v > 190) v = 190;
                        px = (u8)v;
                    } else if (x < 39) {
                        /* Deep vertical channel between left bar and CD tray */
                        px = (x == 35) ? 10 : ((x == 36) ? 14 : 20);
                    } else {
                        /* 3. Molded matte-black ABS CD tray with recessed circular well & thumb cutouts */
                        float dx = (float)x - wellCx;
                        float dy = (float)y - wellCy;
                        float r = sqrtf(dx * dx + dy * dy);
                        /* Subtle upper-left directional lighting across matte tray surface */
                        int trayBase = 34 - (int)(dx * 0.03f + dy * 0.04f);

                        /* Top & bottom crescent finger-lift cutouts along outer tray lip (like Photos #1 & #3) */
                        int inFingerCut = ((y < 20 || y >= 236) && x > 110 && x < 178);
                        if (inFingerCut) {
                            px = 14;
                        } else if (r > wellR + 3.0f) {
                            /* Flat outer corner spandrels of the black tray */
                            px = (u8)(trayBase + 4);
                            /* Subtle inner acrylic highlight reflection along top/bottom tray border */
                            if (y == 7 || y == 248 || x == 248) px = 64;
                        } else if (r > wellR - 2.0f) {
                            /* 3D beveled circular rim of the CD well */
                            float dir = (dx * 0.7f + dy * 0.7f) / (r + 0.001f);
                            int rim = 30 + (int)(dir * 26.0f);
                            if (rim < 10) rim = 10;
                            if (rim > 88) rim = 88;
                            px = (u8)rim;
                        } else if (r > 23.0f) {
                            /* Recessed smooth circular disc bed */
                            int bed = 24 - (int)(dx * 0.025f + dy * 0.03f);
                            /* Subtle concentric molded plastic ring inside well */
                            if (fabsf(r - 36.0f) < 1.3f) bed += 8;
                            if (bed < 12) bed = 12;
                            px = (u8)bed;
                        } else if (r > 20.5f) {
                            /* Outer collar ring around the 12-tooth starburst rosette */
                            px = 52;
                        } else if (r > 7.5f) {
                            /* 4. Authentic 12-tooth starburst CD spindle rosette (Photos #1, #2, #3!) */
                            float ang = atan2f(dy, dx);
                            if (ang < 0.0f) ang += 6.2831853f;
                            float sector = (ang / 6.2831853f) * 12.0f;
                            float frac = sector - floorf(sector);
                            if (frac < 0.44f) {
                                /* Raised flexible plastic prong tooth */
                                float edge = (frac < 0.14f) ? 1.0f : ((frac > 0.32f) ? 0.55f : 0.85f);
                                int tooth = 76 + (int)(edge * 58.0f) + (int)((r - 7.5f) * 1.4f);
                                if (tooth > 165) tooth = 165;
                                px = (u8)tooth;
                            } else {
                                /* Open dark cutaway slot between prongs */
                                px = 11;
                            }
                        } else if (r > 5.0f) {
                            /* Bright inner ring around spindle center hole */
                            px = 148;
                        } else {
                            /* Center hollow hole showing clear back / dark center */
                            px = 18;
                        }
                    }
                    gPs1TrayIdx[y * 256 + x] = px;
                }
            }

            /* Embossed vertical "PLAYSTATION" molded relief in the matte-charcoal left hinge bar (Sketchfab ref!) */
            {
                const char *emboss = "PLAYSTATION";
                int curY = 198; /* Reads bottom-to-top just like authentic PlayStation PAL Jewel Case */
                for (int ci = 0; emboss[ci]; ci++) {
                    const u8 *gl = kcSpineGlyph5x7(emboss[ci]);
                    for (int gx = 0; gx < 5; gx++) {
                        for (int gy = 0; gy < 7; gy++) {
                            if (gl[gx] & (1 << gy)) {
                                /* Rotate 90 deg CCW (reads bottom-to-top), 2x scale centered at x=19 */
                                int px0 = 12 + gy * 2;
                                int py0 = curY - gx * 2;
                                for (int dy = 0; dy < 2; dy++) {
                                    for (int dx = 0; dx < 2; dx++) {
                                        int ex = px0 + dx, ey = py0 + dy;
                                        if (ex >= 6 && ex < 31 && ey >= 16 && ey < 240) {
                                            /* Engraved shadow + subtle catchlight rim */
                                            gPs1TrayIdx[ey * 256 + ex] = 28;
                                            if (ex + 1 < 31) gPs1TrayIdx[ey * 256 + (ex + 1)] = 66;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    curY -= 13;
                }
            }
        }
    }
    memset(&gPs1TrayTex, 0, sizeof(gPs1TrayTex));
    if (gPs1TrayIdx && gPs1TrayClut) {
        gPs1TrayTex.Width = 256;
        gPs1TrayTex.Height = 256;
        gPs1TrayTex.PSM = GS_PSM_T8;
        gPs1TrayTex.ClutPSM = GS_PSM_CT32;
        gPs1TrayTex.ClutStorageMode = GS_CLUT_STORAGE_CSM1;
        gPs1TrayTex.Mem = (u32 *)gPs1TrayIdx;
        gPs1TrayTex.Clut = gPs1TrayClut;
        gPs1TrayTex.Filter = GS_FILTER_LINEAR;
        gPs1TrayTex.Delayed = 1;
        rmInvalidateTexture(&gPs1TrayTex);
    }
    gStaticTexReady = 1;
}

static void showToast(const char *msg, int frames)
{
    strncpy(gToast, msg, sizeof(gToast) - 1);
    gToast[sizeof(gToast) - 1] = '\0';
    gToastTimer = frames;
}

static void freeKcTex(KcTex *t)
{
    if (t && t->loaded && t->tex.Mem) {
        rmUnloadTexture(&t->tex);
        free(t->tex.Mem);
        t->tex.Mem = NULL;
    }
    if (t) memset(t, 0, sizeof(*t));
}

static int kcIsSmbPath(const char *p)
{
    return (p && strncmp(p, "smb", 3) == 0);
}

static int fileExists(const char *p)
{
    if (!p || !*p) return 0;
    if (kcIsSmbPath(p)) {
        int fd = fileXioOpen(p, O_RDONLY, 0);
        if (fd < 0) {
            const char *colon = strchr(p, ':');
            if (colon && colon[1] != '\\' && colon[1] != '/') {
                char alt[256];
                snprintf(alt, sizeof(alt), "%.*s\\%s", (int)(colon - p + 1), p, colon + 1);
                fd = fileXioOpen(alt, O_RDONLY, 0);
            }
        }
        if (fd >= 0) { fileXioClose(fd); return 1; }
        return 0;
    }
    int fd = open(p, O_RDONLY, 0);
    if (fd >= 0) { close(fd); return 1; }
    return 0;
}

static const char *kcPathSep(const char *pfx)
{
    return (pfx && strncmp(pfx, "smb", 3) == 0) ? "\\" : "/";
}

static int gPdfBookmarksLoaded = 0;

static void kcBookmarkPath(char *out, size_t outSz)
{
    const char *dir = configGetDir();
    if (!dir || !*dir) dir = "mc0:OPL";
    size_t len = strlen(dir);
    const char *sep = (len > 0 && (dir[len - 1] == '/' || dir[len - 1] == '\\' || dir[len - 1] == ':')) ? "" : "/";
    snprintf(out, outSz, "%s%spdf_bookmarks.cfg", dir, sep);
}

static void kcLoadBookmarks(void)
{
    if (gPdfBookmarksLoaded) return;
    gPdfBookmarksLoaded = 1;
    char path[160];
    kcBookmarkPath(path, sizeof(path));
    config_set_t *cfg = configAlloc(0, NULL, path);
    if (!cfg) return;
    if (configRead(cfg)) {
        int slot = 0;
        for (struct config_value_t *v = cfg->head; v && slot < KC_MAX_PDF_BOOKMARKS; v = v->next) {
            if (!v->key[0] || v->key[0] == '#') continue;
            int pg = atoi(v->val);
            if (pg >= 0) {
                snprintf(gPdfBookmarks[slot].gameId, sizeof(gPdfBookmarks[slot].gameId), "%s", v->key);
                gPdfBookmarks[slot].page = pg;
                slot++;
            }
        }
        gPdfBookmarkNext = slot;
    }
    configFree(cfg);
}

static void kcPersistBookmarks(void)
{
    char path[160];
    kcBookmarkPath(path, sizeof(path));
    config_set_t *cfg = configAlloc(0, NULL, path);
    if (!cfg) return;
    for (int i = 0; i < KC_MAX_PDF_BOOKMARKS; i++) {
        if (gPdfBookmarks[i].gameId[0] && gPdfBookmarks[i].page > 0)
            configSetInt(cfg, gPdfBookmarks[i].gameId, gPdfBookmarks[i].page);
    }
    configWrite(cfg);
    configFree(cfg);
}

static int kcGetBookmark(const char *gameId)
{
    if (!gameId || !*gameId) return 0;
    kcLoadBookmarks();
    for (int i = 0; i < KC_MAX_PDF_BOOKMARKS; i++) {
        if (gPdfBookmarks[i].gameId[0] && strcmp(gPdfBookmarks[i].gameId, gameId) == 0)
            return gPdfBookmarks[i].page;
    }
    return 0;
}

static void kcSaveBookmark(const char *gameId, int page)
{
    if (!gameId || !*gameId || page < 0) return;
    kcLoadBookmarks();
    for (int i = 0; i < KC_MAX_PDF_BOOKMARKS; i++) {
        if (gPdfBookmarks[i].gameId[0] && strcmp(gPdfBookmarks[i].gameId, gameId) == 0) {
            if (gPdfBookmarks[i].page != page) {
                gPdfBookmarks[i].page = page;
                kcPersistBookmarks();
            }
            return;
        }
    }
    int slot = gPdfBookmarkNext % KC_MAX_PDF_BOOKMARKS;
    gPdfBookmarkNext++;
    snprintf(gPdfBookmarks[slot].gameId, sizeof(gPdfBookmarks[slot].gameId), "%s", gameId);
    gPdfBookmarks[slot].page = page;
    kcPersistBookmarks();
}

static int findArtFile(const char *suffix, char *outPath, int outSz)
{
    if (!gGameId[0]) return 0;
    static const char *exts[2] = { "png", "jpg" };
    if (gPrefix[0]) {
        const char *sep = kcPathSep(gPrefix);
        for (int e = 0; e < 2; e++) {
            snprintf(outPath, outSz, "%sART%s%s_%s.%s", gPrefix, sep, gGameId, suffix, exts[e]);
            if (fileExists(outPath)) return 1;
        }
        outPath[0] = '\0';
        return 0;
    }
    for (int e = 0; e < 2; e++) {
        snprintf(outPath, outSz, "mass0:/ART/%s_%s.%s", gGameId, suffix, exts[e]);
        if (fileExists(outPath)) return 1;
    }
    for (int e = 0; e < 2; e++) {
        snprintf(outPath, outSz, "smb0:\\ART\\%s_%s.%s", gGameId, suffix, exts[e]);
        if (fileExists(outPath)) return 1;
    }
    outPath[0] = '\0';
    return 0;
}

static int findManualFile(char *outPath, int outSz)
{
    if (!gGameId[0]) return 0;
    if (gPrefix[0]) {
        const char *sep = kcPathSep(gPrefix);
        snprintf(outPath, outSz, "%sART%s%s_MANUAL.pdf", gPrefix, sep, gGameId);
        if (fileExists(outPath)) return 1;
        outPath[0] = '\0';
        return 0;
    }
    snprintf(outPath, outSz, "mass0:/ART/%s_MANUAL.pdf", gGameId);
    if (fileExists(outPath)) return 1;
    snprintf(outPath, outSz, "smb0:\\ART\\%s_MANUAL.pdf", gGameId);
    if (fileExists(outPath)) return 1;
    outPath[0] = '\0';
    return 0;
}

static u8 *kcReadWholeFile(const char *path, int maxBytes, int *outSize)
{
    if (!path || !*path) return NULL;
    if (kcIsSmbPath(path)) {
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd < 0) {
            const char *colon = strchr(path, ':');
            if (colon && colon[1] != '\\' && colon[1] != '/') {
                char alt[256];
                snprintf(alt, sizeof(alt), "%.*s\\%s", (int)(colon - path + 1), path, colon + 1);
                fd = fileXioOpen(alt, O_RDONLY, 0);
            }
        }
        if (fd < 0) return NULL;
        int sz = fileXioLseek(fd, 0, SEEK_END);
        if (sz <= 0 || sz > maxBytes || fileXioLseek(fd, 0, SEEK_SET) < 0) {
            fileXioClose(fd);
            return NULL;
        }
        u8 *buf = (u8 *)malloc((size_t)sz);
        if (!buf) { fileXioClose(fd); return NULL; }
        int gotTotal = 0;
        while (gotTotal < sz) {
            int chunk = sz - gotTotal;
            if (chunk > 32768) chunk = 32768;
            int n = fileXioRead(fd, buf + gotTotal, chunk);
            if (n <= 0) { free(buf); fileXioClose(fd); return NULL; }
            gotTotal += n;
        }
        fileXioClose(fd);
        *outSize = sz;
        return buf;
    }
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0) return NULL;
    int sz = lseek(fd, 0, SEEK_END);
    if (sz <= 0 || sz > maxBytes || lseek(fd, 0, SEEK_SET) < 0) {
        close(fd);
        return NULL;
    }
    u8 *buf = (u8 *)malloc((size_t)sz);
    if (!buf) { close(fd); return NULL; }
    int gotTotal = 0;
    while (gotTotal < sz) {
        int chunk = sz - gotTotal;
        if (chunk > 32768) chunk = 32768;
        int n = read(fd, buf + gotTotal, chunk);
        if (n <= 0) { free(buf); close(fd); return NULL; }
        gotTotal += n;
    }
    close(fd);
    *outSize = sz;
    return buf;
}

typedef struct { const u8 *data; int size; int pos; } KcPngMem;
static void kcPngReadMem(png_structp png, png_bytep out, png_size_t len)
{
    KcPngMem *m = (KcPngMem *)png_get_io_ptr(png);
    if (!m || m->pos + (int)len > m->size) png_error(png, "EOF");
    memcpy(out, m->data + m->pos, len);
    m->pos += (int)len;
}

/* Native libpng loader from single 32KB-chunked RAM buffer -> RGBA8888 */
static int loadPngRgba(const char *path, u8 **outRgba, int *outW, int *outH)
{
    int fsize = 0;
    u8 *fbuf = kcReadWholeFile(path, 2 * 1024 * 1024, &fsize);
    if (!fbuf) return 0;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { free(fbuf); return 0; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); free(fbuf); return 0; }
    u8 *rgba = NULL;
    png_bytep *rows = NULL;
    if (setjmp(png_jmpbuf(png))) {
        if (rows) free(rows);
        if (rgba) free(rgba);
        png_destroy_read_struct(&png, &info, NULL);
        free(fbuf);
        return 0;
    }
    KcPngMem mem = { fbuf, fsize, 0 };
    png_set_read_fn(png, &mem, kcPngReadMem);
    png_read_info(png, info);
    int w = (int)png_get_image_width(png, info);
    int h = (int)png_get_image_height(png, info);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        png_destroy_read_struct(&png, &info, NULL);
        free(fbuf);
        return 0;
    }
    png_byte ct = png_get_color_type(png, info);
    png_byte bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    png_read_update_info(png, info);

    rgba = (u8 *)malloc((size_t)w * (size_t)h * 4);
    rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        if (rgba) free(rgba);
        if (rows) free(rows);
        png_destroy_read_struct(&png, &info, NULL);
        free(fbuf);
        return 0;
    }
    for (int y = 0; y < h; y++) rows[y] = rgba + (size_t)y * (size_t)w * 4;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    free(fbuf);
    *outRgba = rgba; *outW = w; *outH = h;
    return 1;
}

typedef struct { struct jpeg_error_mgr pub; jmp_buf jb; } ImgJpgErr;
static void imgJpgErrExit(j_common_ptr c) { longjmp(((ImgJpgErr *)c->err)->jb, 1); }

static int loadJpgRgb(const char *path, u8 **outRgb, int *outW, int *outH)
{
    int fsize = 0;
    u8 *fbuf = kcReadWholeFile(path, 2 * 1024 * 1024, &fsize);
    if (!fbuf) return 0;

    struct jpeg_decompress_struct cinfo;
    ImgJpgErr jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = imgJpgErrExit;
    u8 *rgb = NULL;
    if (setjmp(jerr.jb)) {
        if (rgb) free(rgb);
        jpeg_destroy_decompress(&cinfo);
        free(fbuf);
        return 0;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, fbuf, (unsigned long)fsize);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        free(fbuf);
        return 0;
    }
    cinfo.scale_num = 1;
    cinfo.scale_denom = 1;
    if (cinfo.image_width > 1024 || cinfo.image_height > 1024) cinfo.scale_denom = 4;
    else if (cinfo.image_width > 512 || cinfo.image_height > 512) cinfo.scale_denom = 2;

    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;
    cinfo.do_block_smoothing = FALSE;
    jpeg_start_decompress(&cinfo);
    int w = (int)cinfo.output_width, h = (int)cinfo.output_height;
    rgb = (u8 *)malloc((size_t)w * (size_t)h * 3);
    if (!rgb) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        free(fbuf);
        return 0;
    }
    while ((int)cinfo.output_scanline < h) {
        JSAMPROW row = rgb + (size_t)cinfo.output_scanline * (size_t)w * 3;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(fbuf);
    *outRgb = rgb; *outW = w; *outH = h;
    return 1;
}

/* High-quality POT loader: CT24 (full 24-bit RGB, zero banding, zero alpha blend!) for opaque art, CT32 for alpha disc */
static int loadKcTexPot(KcTex *dst, const char *path, int dstW, int dstH, int opaque24)
{
    freeKcTex(dst);
    if (!path || !path[0]) return 0;
    size_t len = strlen(path);
    int isPng = (len > 4 && strcasecmp(path + len - 4, ".png") == 0);
    u8 *src = NULL;
    int sw = 0, sh = 0, bpp = isPng ? 4 : 3;
    int ok = isPng ? loadPngRgba(path, &src, &sw, &sh) : loadJpgRgb(path, &src, &sw, &sh);
    if (!ok || !src || sw <= 0 || sh <= 0) {
        if (src) free(src);
        return 0;
    }

    /* Fast fixed-point 2x2 bilinear resampling (anti-aliased, eliminates jagged 3D edges!) */
    if (opaque24) {
        u8 *buf = (u8 *)memalign(128, (size_t)dstW * (size_t)dstH * 3);
        if (!buf) { free(src); return 0; }
        int stepX = (sw > 1 && dstW > 1) ? (((sw - 1) << 12) / (dstW - 1)) : 0;
        int stepY = (sh > 1 && dstH > 1) ? (((sh - 1) << 12) / (dstH - 1)) : 0;
        for (int y = 0; y < dstH; y++) {
            int fy = y * stepY;
            int y0 = fy >> 12;
            int y1 = (y0 + 1 < sh) ? (y0 + 1) : y0;
            int wy = (fy >> 4) & 0xFF;
            int iwy = 256 - wy;
            const u8 *r0 = src + (size_t)y0 * (size_t)sw * (size_t)bpp;
            const u8 *r1 = src + (size_t)y1 * (size_t)sw * (size_t)bpp;
            u8 *out = buf + (size_t)y * (size_t)dstW * 3;
            for (int x = 0; x < dstW; x++) {
                int fx = x * stepX;
                int x0 = fx >> 12;
                int x1 = (x0 + 1 < sw) ? (x0 + 1) : x0;
                int wx = (fx >> 4) & 0xFF;
                int iwx = 256 - wx;
                const u8 *p00 = r0 + (size_t)x0 * (size_t)bpp;
                const u8 *p10 = r0 + (size_t)x1 * (size_t)bpp;
                const u8 *p01 = r1 + (size_t)x0 * (size_t)bpp;
                const u8 *p11 = r1 + (size_t)x1 * (size_t)bpp;
                int w00 = iwx * iwy, w10 = wx * iwy, w01 = iwx * wy, w11 = wx * wy;
                out[x * 3 + 0] = (u8)((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 32768) >> 16);
                out[x * 3 + 1] = (u8)((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 32768) >> 16);
                out[x * 3 + 2] = (u8)((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 32768) >> 16);
            }
        }
        dst->tex.PSM = GS_PSM_CT24;
        dst->tex.Mem = (u32 *)buf;
    } else {
        u32 *buf = (u32 *)memalign(128, (size_t)dstW * (size_t)dstH * 4);
        if (!buf) { free(src); return 0; }
        int stepX = (sw > 1 && dstW > 1) ? (((sw - 1) << 12) / (dstW - 1)) : 0;
        int stepY = (sh > 1 && dstH > 1) ? (((sh - 1) << 12) / (dstH - 1)) : 0;
        for (int y = 0; y < dstH; y++) {
            int fy = y * stepY;
            int y0 = fy >> 12;
            int y1 = (y0 + 1 < sh) ? (y0 + 1) : y0;
            int wy = (fy >> 4) & 0xFF;
            int iwy = 256 - wy;
            const u8 *r0 = src + (size_t)y0 * (size_t)sw * (size_t)bpp;
            const u8 *r1 = src + (size_t)y1 * (size_t)sw * (size_t)bpp;
            u32 *out = buf + (size_t)y * (size_t)dstW;
            for (int x = 0; x < dstW; x++) {
                int fx = x * stepX;
                int x0 = fx >> 12;
                int x1 = (x0 + 1 < sw) ? (x0 + 1) : x0;
                int wx = (fx >> 4) & 0xFF;
                int iwx = 256 - wx;
                const u8 *p00 = r0 + (size_t)x0 * (size_t)bpp;
                const u8 *p10 = r0 + (size_t)x1 * (size_t)bpp;
                const u8 *p01 = r1 + (size_t)x0 * (size_t)bpp;
                const u8 *p11 = r1 + (size_t)x1 * (size_t)bpp;
                int w00 = iwx * iwy, w10 = wx * iwy, w01 = iwx * wy, w11 = wx * wy;
                u32 rr = (u32)((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 32768) >> 16);
                u32 gg = (u32)((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 32768) >> 16);
                u32 bb = (u32)((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 32768) >> 16);
                u32 aa = 0x80U;
                if (bpp == 4) {
                    u32 a255 = (u32)((p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 32768) >> 16);
                    aa = (a255 * 128U + 127U) / 255U;
                }
                out[x] = rr | (gg << 8) | (bb << 16) | (aa << 24);
            }
        }
        dst->tex.PSM = GS_PSM_CT32;
        dst->tex.Mem = buf;
    }
    free(src);

    dst->tex.Width = dstW;
    dst->tex.Height = dstH;
    dst->tex.Filter = GS_FILTER_LINEAR;
    dst->tex.Delayed = 1;
    rmInvalidateTexture(&dst->tex);
    dst->origW = sw;
    dst->origH = sh;
    dst->loaded = 1;
    return 1;
}

/* Compact 5x7 uppercase glyph bitmap for procedural 3D PS2/PS1 spine labels when _LAB is absent */
static const u8 *kcSpineGlyph5x7(char ch)
{
    static const u8 digits[10][5] = {
        {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46},
        {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
        {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, {0x36,0x49,0x49,0x49,0x36},
        {0x06,0x49,0x49,0x29,0x1E}
    };
    static const u8 letters[26][5] = {
        {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
        {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
        {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00},
        {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
        {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
        {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
        {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F},
        {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
        {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}
    };
    static const u8 dash[5]  = {0x08,0x08,0x08,0x08,0x08};
    static const u8 under[5] = {0x40,0x40,0x40,0x40,0x40};
    static const u8 dot[5]   = {0x00,0x60,0x60,0x00,0x00};
    static const u8 colon[5] = {0x00,0x36,0x36,0x00,0x00};
    static const u8 amp[5]   = {0x36,0x49,0x55,0x22,0x50};
    static const u8 blank[5] = {0x00,0x00,0x00,0x00,0x00};

    unsigned char uc = (unsigned char)toupper((unsigned char)ch);
    if (uc >= '0' && uc <= '9') return digits[uc - '0'];
    if (uc >= 'A' && uc <= 'Z') return letters[uc - 'A'];
    if (uc == '-') return dash;
    if (uc == '_') return under;
    if (uc == '.') return dot;
    if (uc == ':') return colon;
    if (uc == '&') return amp;
    return blank;
}

static void kcPutSpinePx(u8 *buf, int x, int y, u8 r, u8 g, u8 b)
{
    if ((unsigned)x >= 32U || (unsigned)y >= 256U) return;
    u8 *p = buf + (y * 32 + x) * 3;
    p[0] = r; p[1] = g; p[2] = b;
}

/* Draw horizontal 5x7 text (for top "PS2"/"PS1" header cap) */
static void kcDrawSpineHoriz(u8 *buf, int x0, int y0, const char *s, u8 r, u8 g, u8 b)
{
    for (int i = 0; s[i]; i++) {
        const u8 *gl = kcSpineGlyph5x7(s[i]);
        for (int gx = 0; gx < 5; gx++) {
            for (int gy = 0; gy < 7; gy++) {
                if (gl[gx] & (1 << gy))
                    kcPutSpinePx(buf, x0 + i * 6 + gx, y0 + gy, r, g, b);
            }
        }
    }
}

/* Draw 90-degree clockwise rotated text top-to-bottom along the 32x256 spine */
static void kcDrawSpineVert(u8 *buf, int centerX, int yStart, int yMax, const char *s, int scale, u8 r, u8 g, u8 b)
{
    int curY = yStart;
    for (int i = 0; s[i]; i++) {
        unsigned char uc = (unsigned char)s[i];
        if (uc >= 0x80) continue; /* skip multi-byte UTF-8 continuation cleanly */
        if (uc == ' ') {
            curY += 4 * scale;
            if (curY >= yMax) break;
            continue;
        }
        const u8 *gl = kcSpineGlyph5x7((char)uc);
        if (curY + 5 * scale >= yMax) break;
        int xLeft = centerX - (7 * scale) / 2;
        for (int gx = 0; gx < 5; gx++) {
            for (int gy = 0; gy < 7; gy++) {
                if (gl[gx] & (1 << gy)) {
                    int px0 = xLeft + (6 - gy) * scale;
                    int py0 = curY + gx * scale;
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++)
                            kcPutSpinePx(buf, px0 + sx, py0 + sy, r, g, b);
                }
            }
        }
        curY += 6 * scale;
    }
}

static void buildProceduralSpine(KcTex *dst)
{
    freeKcTex(dst);
    u8 *buf = (u8 *)memalign(128, 32 * 256 * 3);
    if (!buf) return;

    u64 acc = modernUIAccentColor(0);
    u8 ar = (u8)(acc & 255), ag = (u8)((acc >> 8) & 255), ab = (u8)((acc >> 16) & 255);

    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 32; x++) {
            int shade = (x < 3 || x > 28) ? 10 : 17;
            u8 r = (u8)shade, g = (u8)(shade + 2), b = (u8)(shade + 6);
            /* Authentic top PS2 / PS1 header block (y = 0..36) */
            if (y < 34) {
                r = 12; g = 13; b = 17;
            } else if (y >= 34 && y < 38) {
                r = ar; g = ag; b = ab;
            } else if (y >= 224 && y < 226) {
                r = (u8)(ar / 2); g = (u8)(ag / 2); b = (u8)(ab / 2);
            } else if (y >= 226) {
                r = 232; g = 235; b = 240; /* Crisp white bottom serial box like real PS2 spines */
            }
            kcPutSpinePx(buf, x, y, r, g, b);
        }
    }

    kcDrawSpineHoriz(buf, 8, 13, (gPlatformKind == 1) ? "PS1" : "PS2", 242, 245, 250);
    kcDrawSpineVert(buf, 16, 48, 218, gGameTitle[0] ? gGameTitle : "PLAYSTATION", 1, 232, 236, 244);

    if (gGameId[0]) {
        char shortId[16];
        snprintf(shortId, sizeof(shortId), "%.4s", gGameId);
        kcDrawSpineHoriz(buf, 5, 234, shortId, 16, 18, 24);
        if (strlen(gGameId) >= 11) {
            char numId[16];
            snprintf(numId, sizeof(numId), "%.3s%.2s", gGameId + 5, gGameId + 9);
            kcDrawSpineHoriz(buf, 2, 244, numId, 28, 32, 42);
        }
    }

    dst->tex.Width = 32;
    dst->tex.Height = 256;
    dst->tex.PSM = GS_PSM_CT24;
    dst->tex.Filter = GS_FILTER_LINEAR;
    dst->tex.Delayed = 1;
    dst->tex.Mem = (u32 *)buf;
    rmInvalidateTexture(&dst->tex);
    dst->origW = 32;
    dst->origH = 256;
    dst->loaded = 1;
}

static void stepLazySideArt(void)
{
    /* NEVER do USB/SMB I/O during pull-out animation! */
    if (gPullAnim < 0.99f) return;
    char path[256];
    if (!gSpineTried) {
        gSpineTried = 1;
        if (!findArtFile("LAB", path, sizeof(path)) || !loadKcTexPot(&gTexSpine, path, 32, 256, 1)) {
            buildProceduralSpine(&gTexSpine);
        }
        return;
    }
    if (!gManualChecked) {
        gManualChecked = 1;
        gHasManual = findManualFile(path, sizeof(path));
        return;
    }
    /* Load disc art (_ICO) on-demand when opening the case or launching */
    if (!gDiscTried && !gSharedDisc && (gIsOpen || gLaunchSeq)) {
        gDiscTried = 1;
        if (findArtFile("ICO", path, sizeof(path))) loadKcTexPot(&gTexDisc, path, 256, 256, 0);
        return;
    }
    /* Load crisp 256x256 CT24 back cover ONLY when rotating toward the back */
    if (!gBackTried && fabsf(gYaw) > 0.65f) {
        gBackTried = 1;
        if (findArtFile("COV2", path, sizeof(path))) loadKcTexPot(&gTexBack, path, 256, 256, 1);
    }
}

/* --- Precomputed per-frame 3D rotation cache (eliminates >600 sinf/cosf calls per frame!) --- */
static float gCosY, gSinY, gCosP, gSinP, gCosH, gSinH;
static float gProjCx, gProjCy, gProjScaleF;

static inline Vec3 rotYP(Vec3 v)
{
    float x1 = v.x * gCosY + v.z * gSinY;
    float z1 = -v.x * gSinY + v.z * gCosY;
    return (Vec3){ x1, v.y * gCosP - z1 * gSinP, v.y * gSinP + z1 * gCosP };
}
static inline ProjPt projectFast(Vec3 v)
{
    float z = 5.4f - v.z;
    if (z < 0.8f) z = 0.8f;
    float f = gProjScaleF / z;
    return (ProjPt){ gProjCx + v.x * f, gProjCy - v.y * f, v.z };
}
static inline Vec3 bilerp3(Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3, float s, float t)
{
    float it = 1.0f - t, is = 1.0f - s;
    float w0 = is * it, w1 = s * it, w2 = s * t, w3 = is * t;
    return (Vec3){
        v0.x * w0 + v1.x * w1 + v2.x * w2 + v3.x * w3,
        v0.y * w0 + v1.y * w1 + v2.y * w2 + v3.y * w3,
        v0.z * w0 + v1.z * w1 + v2.z * w2 + v3.z * w3
    };
}
static inline Vec3 rotateAroundYFast(Vec3 v, float px, float pz)
{
    float dx = v.x - px, dz = v.z - pz;
    return (Vec3){ px + dx * gCosH - dz * gSinH, v.y, pz + dx * gSinH + dz * gCosH };
}
static inline Vec3 lidDualHingeFast(Vec3 v, float rx, float rz, float D)
{
    Vec3 p1 = rotateAroundYFast(v, rx, rz + D);
    return rotateAroundYFast(p1, rx, rz);
}

static float pushFace(Face3D *list, int *cnt, int maxCnt,
                      Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3,
                      u64 col, GSTEXTURE *tex, float u0, float tv0, float u1, float tv1,
                      int dblSided, int useOvZ, float ovZ, int opaqueTex)
{
    if (*cnt >= maxCnt) return -999.0f;
    Vec3 a = rotYP(v0), b = rotYP(v1), c = rotYP(v2), d = rotYP(v3);
    ProjPt p0 = projectFast(a), p1 = projectFast(b), p2 = projectFast(c), p3 = projectFast(d);
    float cross = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
    if (!dblSided && cross <= 0.0f) return -999.0f;

    Face3D *f = &list[(*cnt)++];
    f->p[0] = p0; f->p[1] = p1; f->p[2] = p2; f->p[3] = p3;
    float avgZ = (a.z + b.z + c.z + d.z) * 0.25f;
    f->sortZ = useOvZ ? ovZ : avgZ;
    f->color = col;
    f->tex = tex;
    f->u0 = u0; f->v0 = tv0; f->u1 = u1; f->v1 = tv1;
    f->opaqueTex = (u8)opaqueTex;
    return avgZ;
}

/* Shared-vertex grid subdivision: transforms (cols+1)*(rows+1) points ONCE instead of 4*cols*rows! */
static void pushSubdivTexUV(Face3D *list, int *cnt, int maxCnt,
                            Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3,
                            u64 col, GSTEXTURE *tex,
                            float tu0, float tv0, float tu1, float tv1,
                            int cols, int rows, float ovZ)
{
    if (!tex || !tex->Mem) return;
    ProjPt grid[4][4];
    float us[4], vs[4];
    for (int c = 0; c <= cols; c++) us[c] = tu0 + (tu1 - tu0) * ((float)c / (float)cols);
    for (int r = 0; r <= rows; r++) {
        float t = (float)r / (float)rows;
        vs[r] = tv0 + (tv1 - tv0) * t;
        for (int c = 0; c <= cols; c++) {
            float s = (float)c / (float)cols;
            grid[r][c] = projectFast(rotYP(bilerp3(v0, v1, v2, v3, s, t)));
        }
    }
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            if (*cnt >= maxCnt) return;
            Face3D *f = &list[(*cnt)++];
            f->p[0] = grid[r][c];
            f->p[1] = grid[r][c + 1];
            f->p[2] = grid[r + 1][c + 1];
            f->p[3] = grid[r + 1][c];
            f->sortZ = ovZ;
            f->color = col;
            f->tex = tex;
            f->u0 = us[c]; f->v0 = vs[r];
            f->u1 = us[c + 1]; f->v1 = vs[r + 1];
            f->opaqueTex = 1;
        }
    }
}

/* Authentic 1:1 Original Sony PlayStation 1 Jewel Case (Sketchfab PAL/Original 1:1 proportions):
 * - Substantial thick crystal-clear polystyrene shell (W=1.54, H=1.44, D=0.22)
 * - Left matte-charcoal embossed "PlayStation" hinge bar + bright vertical crystal divider rib
 * - Spine art visible behind clear crystal acrylic on BOTH left AND right side walls!
 * - Clear crystal-acrylic front door pivoting on single left hinge with 4 sleek clear retainer tabs
 * - Molded dark-charcoal inner CD tray with finger cutouts & 12-tooth starburst spindle */
static void renderPs1JewelCase3D(float cx, float cy, float baseScale, float yaw, float pitch)
{
    float scale = baseScale * (gZoom > 0.1f ? gZoom : 1.0f);
    const float W = 1.54f, H = 1.44f, D = 0.22f;
    const float hw = W * 0.5f, hh = H * 0.5f, hd = D * 0.5f;
    const float barW = W * 0.118f; /* Matte charcoal left embossed PlayStation hinge bar */
    const float rimT = 0.038f;     /* Crystal-clear acrylic perimeter frame */
    const float ribW = 0.022f;     /* Bright vertical crystal acrylic rib separating bar & cover */
    float shiftX  = gOpenAnim * 0.70f;
    float openAng = gOpenAnim * 2.55f; /* Single-hinge clear lid swings open smoothly ~146 degrees */
    int isOpen = (gOpenAnim > 0.03f);

    gCosY = cosf(yaw);     gSinY = sinf(yaw);
    gCosP = cosf(pitch);   gSinP = sinf(pitch);
    gCosH = cosf(openAng); gSinH = sinf(openAng);
    gProjCx = cx; gProjCy = cy; gProjScaleF = scale * 3.8f;

    u64 colTrayDark = kcRgba(20, 22, 27, 128);
    u64 colAcrylic  = kcRgba(176, 192, 212, 46);  /* True translucent crystal glass */
    u64 colAcryEdge = kcRgba(226, 238, 252, 76);  /* Crisp clear acrylic bevel */
    u64 colAcrySpec = kcRgba(248, 252, 255, 108); /* Razor-sharp crystal catchlight */
    u64 colAcryGlass= kcRgba(198, 214, 234, 24);  /* See-through open acrylic door */
    u64 colAcryTab  = kcRgba(224, 236, 250, 74);  /* Sleek clear booklet tabs */
    u64 colWhite    = kcTexWhite();

    Face3D faces[108];
    int fCount = 0;

    float lx = -hw + shiftX;
    float rx =  hw + shiftX;
    float hingeX = lx + 0.008f;
    float hingeZ = hd;

    Vec3 bTL = { lx,  hh, -hd }, bTR = { rx,  hh, -hd };
    Vec3 bBR = { rx, -hh, -hd }, bBL = { lx, -hh, -hd };
    Vec3 mTL = { lx,  hh, hd * 0.35f }, mTR = { rx,  hh, hd * 0.35f };
    Vec3 mBR = { rx, -hh, hd * 0.35f }, mBL = { lx, -hh, hd * 0.35f };

    int subCols = (fabsf(yaw) < 0.14f && fabsf(pitch) < 0.14f && !isOpen) ? 1 : 2;
    int subRows = subCols;
    GSTEXTURE *frontTex = getFrontTex();

    /* 1. Rear of Case (clear acrylic crystal frame around all 4 sides of back tray insert!) */
    float backZ = pushFace(faces, &fCount, 108, bTR, bTL, bBL, bBR, colTrayDark, NULL, 0,0,0,0, 0, 0, 0.0f, 1);
    if (backZ > -900.0f) {
        GSTEXTURE *backArt = gTexBack.loaded ? &gTexBack.tex : (getBgTex() ? getBgTex() : frontTex);
        if (backArt && backArt->Mem) {
            u64 backTint = gTexBack.loaded ? colWhite : GS_SETREG_RGBAQ(0x3C, 0x40, 0x4A, 0x80, 0x00);
            Vec3 baTL = { lx + rimT,  hh - rimT, -hd - 0.004f };
            Vec3 baTR = { rx - rimT,  hh - rimT, -hd - 0.004f };
            Vec3 baBR = { rx - rimT, -hh + rimT, -hd - 0.004f };
            Vec3 baBL = { lx + rimT, -hh + rimT, -hd - 0.004f };
            pushSubdivTexUV(faces, &fCount, 108, baTR, baTL, baBL, baBR, backTint, backArt,
                            0.5f, 0.5f, (float)backArt->Width - 0.5f, (float)backArt->Height - 0.5f, subCols, subRows, backZ + 0.004f);
        }
        /* Translucent clear acrylic outer rear frame on all 4 edges (Sketchfab #6!) */
        Vec3 btTL = { lx, hh, -hd - 0.006f }, btTR = { rx, hh, -hd - 0.006f };
        Vec3 btBR = { rx, hh - rimT, -hd - 0.006f }, btBL = { lx, hh - rimT, -hd - 0.006f };
        pushFace(faces, &fCount, 108, btTR, btTL, btBL, btBR, colAcryEdge, NULL, 0,0,0,0, 0, 1, backZ + 0.006f, 0);
        Vec3 bbTL = { lx, -hh + rimT, -hd - 0.006f }, bbTR = { rx, -hh + rimT, -hd - 0.006f };
        Vec3 bbBR = { rx, -hh, -hd - 0.006f }, bbBL = { lx, -hh, -hd - 0.006f };
        pushFace(faces, &fCount, 108, bbTR, bbTL, bbBL, bbBR, colAcryEdge, NULL, 0,0,0,0, 0, 1, backZ + 0.006f, 0);
        Vec3 blTL = { lx, hh - rimT, -hd - 0.006f }, blTR = { lx + rimT, hh - rimT, -hd - 0.006f };
        Vec3 blBR = { lx + rimT, -hh + rimT, -hd - 0.006f }, blBL = { lx, -hh + rimT, -hd - 0.006f };
        pushFace(faces, &fCount, 108, blTR, blTL, blBL, blBR, colAcrylic, NULL, 0,0,0,0, 0, 1, backZ + 0.006f, 0);
        Vec3 brTL = { rx - rimT, hh - rimT, -hd - 0.006f }, brTR = { rx, hh - rimT, -hd - 0.006f };
        Vec3 brBR = { rx, -hh + rimT, -hd - 0.006f }, brBL = { rx - rimT, -hh + rimT, -hd - 0.006f };
        pushFace(faces, &fCount, 108, brTR, brTL, brBL, brBR, colAcrylic, NULL, 0,0,0,0, 0, 1, backZ + 0.006f, 0);
    }

    /* 2. Molded 1:1 Black PS1 CD Tray Interior (embossed left bar + recessed well + 12-tooth starburst spindle!) */
    float innerTrayZ = -999.0f;
    if (isOpen && gPs1TrayTex.Mem) {
        Vec3 tTL = { lx, hh, -hd + 0.014f }, tTR = { rx, hh, -hd + 0.014f };
        Vec3 tBR = { rx, -hh, -hd + 0.014f }, tBL = { lx, -hh, -hd + 0.014f };
        innerTrayZ = pushFace(faces, &fCount, 108, tTL, tTR, tBR, tBL, colWhite,
                              &gPs1TrayTex, 0.5f, 0.5f, 255.5f, 255.5f, 0, 0, 0.0f, 1);
    }

    /* 3. Clear Crystal-Acrylic Top & Bottom Outer Walls + DOUBLE SPINE (LEFT & RIGHT walls, Sketchfab #5, #7, #8!) */
    pushFace(faces, &fCount, 108, bTL, bTR, mTR, mTL, colAcryEdge, NULL, 0,0,0,0, isOpen, 0, 0.0f, 0);
    pushFace(faces, &fCount, 108, mBL, mBR, bBR, bBL, colAcryEdge, NULL, 0,0,0,0, isOpen, 0, 0.0f, 0);

    /* Right Spine Wall (with clear crystal acrylic border + spine artwork just like Sketchfab #8!) */
    float rSpineFrontZ = isOpen ? (hd * 0.35f) : (hd - 0.006f);
    Vec3 rsFT = { rx,  hh, rSpineFrontZ }, rsFB = { rx, -hh, rSpineFrontZ };
    Vec3 rsBT = { rx,  hh, -hd },          rsBB = { rx, -hh, -hd };
    float rSpineZ = pushFace(faces, &fCount, 108, rsFT, rsBT, rsBB, rsFB, colTrayDark, NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);
    if (rSpineZ > -900.0f) {
        if (gTexSpine.loaded) {
            Vec3 rsaFT = { rx + 0.003f,  hh - rimT, rSpineFrontZ - 0.020f };
            Vec3 rsaBT = { rx + 0.003f,  hh - rimT, -hd + 0.022f };
            Vec3 rsaBB = { rx + 0.003f, -hh + rimT, -hd + 0.022f };
            Vec3 rsaFB = { rx + 0.003f, -hh + rimT, rSpineFrontZ - 0.020f };
            pushSubdivTexUV(faces, &fCount, 108, rsaFT, rsaBT, rsaBB, rsaFB, colWhite, &gTexSpine.tex,
                            0.5f, 0.5f, (float)gTexSpine.tex.Width - 0.5f, (float)gTexSpine.tex.Height - 0.5f, 1, 2, rSpineZ + 0.004f);
        }
        /* Translucent clear acrylic glaze over right spine */
        Vec3 rgFT = { rx + 0.006f, hh, rSpineFrontZ }, rgBT = { rx + 0.006f, hh, -hd };
        Vec3 rgBB = { rx + 0.006f, -hh, -hd },         rgFB = { rx + 0.006f, -hh, rSpineFrontZ };
        pushFace(faces, &fCount, 108, rgFT, rgBT, rgBB, rgFB, colAcrylic, NULL, 0,0,0,0, 0, 1, rSpineZ + 0.007f, 0);
    }

    /* Left Spine Wall (with clear crystal acrylic border + spine artwork just like Sketchfab #5 & #7!) */
    Vec3 spBT = { lx,  hh, -hd }, spBB = { lx, -hh, -hd };
    Vec3 spFT = { lx,  hh,  hd }, spFB = { lx, -hh,  hd };
    float spineZ = pushFace(faces, &fCount, 108, spBT, spFT, spFB, spBB, colTrayDark, NULL, 0,0,0,0, 0, 0, 0.0f, 1);
    if (spineZ > -900.0f) {
        if (gTexSpine.loaded) {
            Vec3 saBT = { lx - 0.003f,  hh - rimT, -hd + 0.024f };
            Vec3 saBB = { lx - 0.003f, -hh + rimT, -hd + 0.024f };
            Vec3 saFT = { lx - 0.003f,  hh - rimT,  hd - 0.024f };
            Vec3 saFB = { lx - 0.003f, -hh + rimT,  hd - 0.024f };
            pushSubdivTexUV(faces, &fCount, 108, saBT, saFT, saFB, saBB, colWhite, &gTexSpine.tex,
                            0.5f, 0.5f, (float)gTexSpine.tex.Width - 0.5f, (float)gTexSpine.tex.Height - 0.5f, 1, 2, spineZ + 0.004f);
        }
        /* Translucent clear acrylic glaze & crystal edges over left spine */
        Vec3 lgBT = { lx - 0.006f, hh, -hd }, lgFT = { lx - 0.006f, hh, hd };
        Vec3 lgFB = { lx - 0.006f, -hh, hd }, lgBB = { lx - 0.006f, -hh, -hd };
        pushFace(faces, &fCount, 108, lgBT, lgFT, lgFB, lgBB, colAcrylic, NULL, 0,0,0,0, 0, 1, spineZ + 0.007f, 0);
    }

    /* 4. Single-Hinge Crystal-Clear Acrylic Front Lid (pivots around left hinge pins!) */
    Vec3 fTL  = rotateAroundYFast((Vec3){ lx,  hh, hd }, hingeX, hingeZ);
    Vec3 fTR  = rotateAroundYFast((Vec3){ rx,  hh, hd }, hingeX, hingeZ);
    Vec3 fBR  = rotateAroundYFast((Vec3){ rx, -hh, hd }, hingeX, hingeZ);
    Vec3 fBL  = rotateAroundYFast((Vec3){ lx, -hh, hd }, hingeX, hingeZ);
    Vec3 fmTL = rotateAroundYFast((Vec3){ lx,  hh, hd * 0.35f }, hingeX, hingeZ);
    Vec3 fmTR = rotateAroundYFast((Vec3){ rx,  hh, hd * 0.35f }, hingeX, hingeZ);
    Vec3 fmBR = rotateAroundYFast((Vec3){ rx, -hh, hd * 0.35f }, hingeX, hingeZ);
    Vec3 fmBL = rotateAroundYFast((Vec3){ lx, -hh, hd * 0.35f }, hingeX, hingeZ);

    /* Clear crystal-acrylic lid perimeter edges (top, bottom, right) */
    pushFace(faces, &fCount, 108, fTR, fmTR, fmBR, fBR, colAcryEdge, NULL, 0,0,0,0, isOpen, 0, 0.0f, 0);
    pushFace(faces, &fCount, 108, fmTL, fmTR, fTR, fTL, colAcryEdge, NULL, 0,0,0,0, isOpen, 0, 0.0f, 0);
    pushFace(faces, &fCount, 108, fBL, fBR, fmBR, fmBL, colAcryEdge, NULL, 0,0,0,0, isOpen, 0, 0.0f, 0);

    /* Outer front face of the Jewel Case lid */
    float frontZ = pushFace(faces, &fCount, 108, fTL, fTR, fBR, fBL,
                            isOpen ? colAcryGlass : colTrayDark, NULL, 0,0,0,0, 0, 0, 0.0f, isOpen ? 0 : 1);
    if (frontZ > -900.0f) {
        /* Left matte-charcoal embossed "PlayStation" hinge bar visible through clear front (Sketchfab #5 & #9!) */
        if (!isOpen && gPs1TrayTex.Mem) {
            Vec3 barTL = rotateAroundYFast((Vec3){ lx + 0.012f, hh - rimT, hd + 0.003f }, hingeX, hingeZ);
            Vec3 barTR = rotateAroundYFast((Vec3){ lx + barW,   hh - rimT, hd + 0.003f }, hingeX, hingeZ);
            Vec3 barBR = rotateAroundYFast((Vec3){ lx + barW,  -hh + rimT, hd + 0.003f }, hingeX, hingeZ);
            Vec3 barBL = rotateAroundYFast((Vec3){ lx + 0.012f,-hh + rimT, hd + 0.003f }, hingeX, hingeZ);
            pushFace(faces, &fCount, 108, barTL, barTR, barBR, barBL, colWhite,
                     &gPs1TrayTex, 4.5f, 8.0f, 33.5f, 248.0f, 0, 1, frontZ + 0.003f, 1);

            /* Iconic bright vertical crystal-acrylic dividing rib between left bar and cover art! */
            Vec3 ribTL = rotateAroundYFast((Vec3){ lx + barW,        hh - rimT, hd + 0.006f }, hingeX, hingeZ);
            Vec3 ribTR = rotateAroundYFast((Vec3){ lx + barW + ribW, hh - rimT, hd + 0.006f }, hingeX, hingeZ);
            Vec3 ribBR = rotateAroundYFast((Vec3){ lx + barW + ribW,-hh + rimT, hd + 0.006f }, hingeX, hingeZ);
            Vec3 ribBL = rotateAroundYFast((Vec3){ lx + barW,       -hh + rimT, hd + 0.006f }, hingeX, hingeZ);
            pushFace(faces, &fCount, 108, ribTL, ribTR, ribBR, ribBL, colAcrySpec, NULL, 0,0,0,0, 0, 1, frontZ + 0.006f, 0);
        }

        /* Square PS1 Cover Art framed cleanly inside the crystal-clear acrylic lid */
        if (frontTex) {
            float artL = lx + barW + ribW + 0.004f;
            float artR = rx - rimT - 0.004f;
            Vec3 faTL = rotateAroundYFast((Vec3){ artL,  hh - rimT - 0.004f, hd + 0.004f }, hingeX, hingeZ);
            Vec3 faTR = rotateAroundYFast((Vec3){ artR,  hh - rimT - 0.004f, hd + 0.004f }, hingeX, hingeZ);
            Vec3 faBR = rotateAroundYFast((Vec3){ artR, -hh + rimT + 0.004f, hd + 0.004f }, hingeX, hingeZ);
            Vec3 faBL = rotateAroundYFast((Vec3){ artL, -hh + rimT + 0.004f, hd + 0.004f }, hingeX, hingeZ);
            pushSubdivTexUV(faces, &fCount, 108, faTL, faTR, faBR, faBL, colWhite, frontTex,
                            0.5f, 0.5f, (float)frontTex->Width - 0.5f, (float)frontTex->Height - 0.5f, subCols, subRows, frontZ + 0.004f);
        }

        /* Multi-layer crystal-clear acrylic top, bottom & right front frame + razor-thin white catchlight */
        Vec3 tTL = rotateAroundYFast((Vec3){ lx, hh,        hd + 0.006f }, hingeX, hingeZ);
        Vec3 tTR = rotateAroundYFast((Vec3){ rx, hh,        hd + 0.006f }, hingeX, hingeZ);
        Vec3 tBR = rotateAroundYFast((Vec3){ rx, hh - rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 tBL = rotateAroundYFast((Vec3){ lx, hh - rimT, hd + 0.006f }, hingeX, hingeZ);
        pushFace(faces, &fCount, 108, tTL, tTR, tBR, tBL, colAcrylic, NULL, 0,0,0,0, 0, 1, frontZ + 0.006f, 0);
        Vec3 tsBR = rotateAroundYFast((Vec3){ rx, hh - 0.010f, hd + 0.007f }, hingeX, hingeZ);
        Vec3 tsBL = rotateAroundYFast((Vec3){ lx, hh - 0.010f, hd + 0.007f }, hingeX, hingeZ);
        pushFace(faces, &fCount, 108, tTL, tTR, tsBR, tsBL, colAcrySpec, NULL, 0,0,0,0, 0, 1, frontZ + 0.007f, 0);

        Vec3 b2TL = rotateAroundYFast((Vec3){ lx, -hh + rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 b2TR = rotateAroundYFast((Vec3){ rx, -hh + rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 b2BR = rotateAroundYFast((Vec3){ rx, -hh,        hd + 0.006f }, hingeX, hingeZ);
        Vec3 b2BL = rotateAroundYFast((Vec3){ lx, -hh,        hd + 0.006f }, hingeX, hingeZ);
        pushFace(faces, &fCount, 108, b2TL, b2TR, b2BR, b2BL, colAcrylic, NULL, 0,0,0,0, 0, 1, frontZ + 0.006f, 0);
        Vec3 bsTL = rotateAroundYFast((Vec3){ lx, -hh + 0.010f, hd + 0.007f }, hingeX, hingeZ);
        Vec3 bsTR = rotateAroundYFast((Vec3){ rx, -hh + 0.010f, hd + 0.007f }, hingeX, hingeZ);
        pushFace(faces, &fCount, 108, bsTL, bsTR, b2BR, b2BL, colAcrySpec, NULL, 0,0,0,0, 0, 1, frontZ + 0.007f, 0);

        Vec3 rTL = rotateAroundYFast((Vec3){ rx - rimT,  hh - rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 rTR = rotateAroundYFast((Vec3){ rx,         hh - rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 rBR = rotateAroundYFast((Vec3){ rx,        -hh + rimT, hd + 0.006f }, hingeX, hingeZ);
        Vec3 rBL = rotateAroundYFast((Vec3){ rx - rimT, -hh + rimT, hd + 0.006f }, hingeX, hingeZ);
        pushFace(faces, &fCount, 108, rTL, rTR, rBR, rBL, colAcryEdge, NULL, 0,0,0,0, 0, 1, frontZ + 0.006f, 0);
    }

    /* 5. Inside of the Open Clear Crystal-Acrylic Front Door + Booklet behind 4 Sleek Clear Retainer Tabs */
    if (isOpen) {
        float inLidZ = pushFace(faces, &fCount, 108, fTR, fTL, fBL, fBR, colAcryGlass, NULL, 0,0,0,0, 0, 0, 0.0f, 0);
        if (inLidZ > -900.0f && gOpenAnim > 0.16f) {
            Vec3 itTL = rotateAroundYFast((Vec3){ lx, hh,        hd - 0.004f }, hingeX, hingeZ);
            Vec3 itTR = rotateAroundYFast((Vec3){ rx, hh,        hd - 0.004f }, hingeX, hingeZ);
            Vec3 itBR = rotateAroundYFast((Vec3){ rx, hh - rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 itBL = rotateAroundYFast((Vec3){ lx, hh - rimT, hd - 0.004f }, hingeX, hingeZ);
            pushFace(faces, &fCount, 108, itTR, itTL, itBL, itBR, colAcryEdge, NULL, 0,0,0,0, 0, 1, inLidZ + 0.002f, 0);

            Vec3 ibTL = rotateAroundYFast((Vec3){ lx, -hh + rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 ibTR = rotateAroundYFast((Vec3){ rx, -hh + rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 ibBR = rotateAroundYFast((Vec3){ rx, -hh,        hd - 0.004f }, hingeX, hingeZ);
            Vec3 ibBL = rotateAroundYFast((Vec3){ lx, -hh,        hd - 0.004f }, hingeX, hingeZ);
            pushFace(faces, &fCount, 108, ibTR, ibTL, ibBL, ibBR, colAcryEdge, NULL, 0,0,0,0, 0, 1, inLidZ + 0.002f, 0);

            Vec3 irTL = rotateAroundYFast((Vec3){ rx - rimT,  hh - rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 irTR = rotateAroundYFast((Vec3){ rx,         hh - rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 irBR = rotateAroundYFast((Vec3){ rx,        -hh + rimT, hd - 0.004f }, hingeX, hingeZ);
            Vec3 irBL = rotateAroundYFast((Vec3){ rx - rimT, -hh + rimT, hd - 0.004f }, hingeX, hingeZ);
            pushFace(faces, &fCount, 108, irTR, irTL, irBL, irBR, colAcryEdge, NULL, 0,0,0,0, 0, 1, inLidZ + 0.002f, 0);

            /* Square manual booklet visible inside the clear acrylic door */
            Vec3 mnTL = rotateAroundYFast((Vec3){ lx + barW + ribW,  hh - rimT - 0.015f, hd - 0.010f }, hingeX, hingeZ);
            Vec3 mnTR = rotateAroundYFast((Vec3){ rx - rimT - 0.02f, hh - rimT - 0.015f, hd - 0.010f }, hingeX, hingeZ);
            Vec3 mnBR = rotateAroundYFast((Vec3){ rx - rimT - 0.02f,-hh + rimT + 0.015f, hd - 0.010f }, hingeX, hingeZ);
            Vec3 mnBL = rotateAroundYFast((Vec3){ lx + barW + ribW, -hh + rimT + 0.015f, hd - 0.010f }, hingeX, hingeZ);
            if (frontTex)
                pushSubdivTexUV(faces, &fCount, 108, mnTR, mnTL, mnBL, mnBR, GS_SETREG_RGBAQ(0x72, 0x74, 0x78, 0x80, 0x00), frontTex,
                                0.5f, 0.5f, (float)frontTex->Width - 0.5f, (float)frontTex->Height - 0.5f, 2, 2, inLidZ + 0.004f);

            /* 4 Sleek molded clear acrylic retainer nibs along top & bottom inner rails */
            float tabXs[2] = { lx + barW + 0.26f, rx - 0.26f };
            float tabYs[2] = { hh - rimT - 0.022f, -hh + rimT + 0.022f };
            for (int ti = 0; ti < 2; ti++) {
                for (int tj = 0; tj < 2; tj++) {
                    float tx = tabXs[ti], ty = tabYs[tj];
                    Vec3 cTL = rotateAroundYFast((Vec3){ tx - 0.065f, ty + 0.016f, hd - 0.015f }, hingeX, hingeZ);
                    Vec3 cTR = rotateAroundYFast((Vec3){ tx + 0.065f, ty + 0.016f, hd - 0.015f }, hingeX, hingeZ);
                    Vec3 cBR = rotateAroundYFast((Vec3){ tx + 0.065f, ty - 0.016f, hd - 0.015f }, hingeX, hingeZ);
                    Vec3 cBL = rotateAroundYFast((Vec3){ tx - 0.065f, ty - 0.016f, hd - 0.015f }, hingeX, hingeZ);
                    pushFace(faces, &fCount, 108, cTR, cTL, cBL, cBR, colAcryTab, NULL, 0,0,0,0, 0, 1, inLidZ + 0.008f, 0);
                }
            }
        }
    }

    /* 6. Optical PS1 CD centered DEAD-ON the 12-tooth starburst spindle! */
    if (gOpenAnim > 0.16f && (innerTrayZ > -900.0f || gDiscPop > 0.05f)) {
        GSTEXTURE *dTex = getDiscTex();
        float discR = 0.57f;
        /* Well center in texture is x=143/256 => world offset +0.090 from box center */
        float cx3 = shiftX + 0.090f + gDiscPop * 0.18f;
        float cy3 = 0.0f + gDiscPop * 0.22f;
        float cz3 = -hd + 0.042f + gDiscPop * 0.64f;
        float ang = (gDiscPop > 0.05f) ? gDiscSpin : 0.0f;
        float cs = cosf(ang), sn = sinf(ang);
        Vec3 lc[4] = { {-discR, discR, 0}, {discR, discR, 0}, {discR, -discR, 0}, {-discR, -discR, 0} };
        Vec3 wv[4];
        for (int k = 0; k < 4; k++) {
            wv[k] = (Vec3){ cx3 + lc[k].x * cs - lc[k].y * sn, cy3 + lc[k].x * sn + lc[k].y * cs, cz3 };
        }
        int useSeatedZ = (gDiscPop <= 0.05f && innerTrayZ > -900.0f);
        u64 discTint = (dTex == &gBakedDiscTex) ? GS_SETREG_RGBAQ(0x38, 0x3A, 0x44, 0x80, 0x00) : colWhite;
        pushFace(faces, &fCount, 108, wv[0], wv[1], wv[2], wv[3],
                 discTint, dTex, 0.5f, 0.5f, (float)dTex->Width - 0.5f, (float)dTex->Height - 0.5f,
                 0, useSeatedZ, innerTrayZ + 0.010f, 0);
    }

    /* Fast insertion sort back-to-front */
    for (int i = 1; i < fCount; i++) {
        Face3D key = faces[i];
        int j = i - 1;
        while (j >= 0 && faces[j].sortZ > key.sortZ) {
            faces[j + 1] = faces[j];
            j--;
        }
        faces[j + 1] = key;
    }

    for (int i = 0; i < fCount; i++) {
        Face3D *f = &faces[i];
        if (f->tex) {
            if (f->opaqueTex)
                rmDrawTexQuad3DOpaque(f->tex, f->u0, f->v0, f->u1, f->v1,
                                      f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                                      f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
            else
                rmDrawTexQuad3D(f->tex, f->u0, f->v0, f->u1, f->v1,
                                f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                                f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
        } else {
            rmDrawColorQuad3D(f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                              f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
        }
    }
}

static void renderCase3D(float cx, float cy, float baseScale, float yaw, float pitch)
{
    if (gPlatformKind == 1) {
        renderPs1JewelCase3D(cx, cy, baseScale, yaw, pitch);
        return;
    }
    float scale = baseScale * (gZoom > 0.1f ? gZoom : 1.0f);
    const float W = 1.35f, H = 1.90f, D = 0.18f;
    const float hw = W * 0.5f, hh = H * 0.5f, hd = D * 0.5f;
    float shiftX  = gOpenAnim * 0.64f;
    float halfAng = gOpenAnim * 1.32f;
    int isOpen = (gOpenAnim > 0.03f);

    /* Precompute ALL trig once per frame! */
    gCosY = cosf(yaw);     gSinY = sinf(yaw);
    gCosP = cosf(pitch);   gSinP = sinf(pitch);
    gCosH = cosf(halfAng); gSinH = sinf(halfAng);
    gProjCx = cx; gProjCy = cy; gProjScaleF = scale * 3.8f;

    u64 colShell = kcRgba(22, 24, 30, 128);
    u64 colRim   = kcRgba(34, 36, 44, 128);
    u64 colDark  = kcRgba(14, 16, 20, 128);
    u64 colClip  = kcRgba(26, 28, 34, 128);
    u64 colClipHi= kcRgba(52, 56, 66, 128);
    u64 colWhite = kcTexWhite();

    Face3D faces[72];
    int fCount = 0;

    float rx = -hw + shiftX, rz = -hd;

    /* A. Back tray body (z = -hd .. 0.0) */
    Vec3 bTL = { -hw + shiftX,  hh, -hd }, bTR = { hw + shiftX,  hh, -hd };
    Vec3 bBR = {  hw + shiftX, -hh, -hd }, bBL = { -hw + shiftX, -hh, -hd };
    Vec3 mTL = { -hw + shiftX,  hh, 0.0f }, mTR = { hw + shiftX,  hh, 0.0f };
    Vec3 mBR = {  hw + shiftX, -hh, 0.0f }, mBL = { -hw + shiftX, -hh, 0.0f };

    int subCols = (fabsf(yaw) < 0.14f && fabsf(pitch) < 0.14f && !isOpen) ? 1 : 2;
    int subRows = subCols;
    GSTEXTURE *frontTex = getFrontTex();

    float backZ = pushFace(faces, &fCount, 72, bTR, bTL, bBL, bBR, colShell, NULL, 0,0,0,0, 0, 0, 0.0f, 1);
    if (backZ > -900.0f) {
        GSTEXTURE *backArt = gTexBack.loaded ? &gTexBack.tex : (getBgTex() ? getBgTex() : frontTex);
        if (backArt && backArt->Mem) {
            u64 backTint = gTexBack.loaded ? colWhite : GS_SETREG_RGBAQ(0x3C, 0x40, 0x4A, 0x80, 0x00);
            Vec3 baTL = { -hw + shiftX + 0.01f,  hh - 0.035f, -hd - 0.004f };
            Vec3 baTR = {  hw + shiftX - 0.025f, hh - 0.035f, -hd - 0.004f };
            Vec3 baBR = {  hw + shiftX - 0.025f,-hh + 0.035f, -hd - 0.004f };
            Vec3 baBL = { -hw + shiftX + 0.01f, -hh + 0.035f, -hd - 0.004f };
            pushSubdivTexUV(faces, &fCount, 72, baTR, baTL, baBL, baBR, backTint, backArt,
                            0.5f, 0.5f, (float)backArt->Width - 0.5f, (float)backArt->Height - 0.5f, subCols, subRows, backZ + 0.004f);
        }
    }

    float innerTrayZ = -999.0f;
    if (isOpen) {
        innerTrayZ = pushFace(faces, &fCount, 72, bTL, bTR, bBR, bBL, colWhite,
                              &gCaseMoldTex, 132.5f, 0.5f, 255.5f, 159.5f, 0, 0, 0.0f, 1);
    }

    pushFace(faces, &fCount, 72, mTR, bTR, bBR, mBR, colRim,  NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);
    pushFace(faces, &fCount, 72, bTL, bTR, mTR, mTL, colDark, NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);
    pushFace(faces, &fCount, 72, mBL, mBR, bBR, bBL, colDark, NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);

    /* B. Articulated Center Spine */
    Vec3 spBT = rotateAroundYFast((Vec3){ rx,  hh, -hd }, rx, rz);
    Vec3 spBB = rotateAroundYFast((Vec3){ rx, -hh, -hd }, rx, rz);
    Vec3 spFT = rotateAroundYFast((Vec3){ rx,  hh,  hd }, rx, rz);
    Vec3 spFB = rotateAroundYFast((Vec3){ rx, -hh,  hd }, rx, rz);
    float spineZ = pushFace(faces, &fCount, 72, spBT, spFT, spFB, spBB, colShell, NULL, 0,0,0,0, 0, 0, 0.0f, 1);
    if (spineZ > -900.0f && gTexSpine.loaded) {
        Vec3 saBT = rotateAroundYFast((Vec3){ rx - 0.004f,  hh - 0.035f, -hd + 0.004f }, rx, rz);
        Vec3 saBB = rotateAroundYFast((Vec3){ rx - 0.004f, -hh + 0.035f, -hd + 0.004f }, rx, rz);
        Vec3 saFT = rotateAroundYFast((Vec3){ rx - 0.004f,  hh - 0.035f,  hd - 0.004f }, rx, rz);
        Vec3 saFB = rotateAroundYFast((Vec3){ rx - 0.004f, -hh + 0.035f,  hd - 0.004f }, rx, rz);
        pushSubdivTexUV(faces, &fCount, 72, saBT, saFT, saFB, saBB, colWhite, &gTexSpine.tex,
                        0.5f, 0.5f, (float)gTexSpine.tex.Width - 0.5f, (float)gTexSpine.tex.Height - 0.5f, 1, 2, spineZ + 0.004f);
    }
    if (isOpen) {
        pushFace(faces, &fCount, 72, spFT, spBT, spBB, spFB, colWhite,
                 &gCaseMoldTex, 124.0f, 0.5f, 132.0f, 159.5f, 0, 0, 0.0f, 1);
    }

    /* C. Articulated Front Lid (z = 0.0 .. +hd — ZERO GAP when closed!) */
    Vec3 fTL  = lidDualHingeFast((Vec3){ -hw + shiftX,  hh, hd },   rx, rz, D);
    Vec3 fTR  = lidDualHingeFast((Vec3){  hw + shiftX,  hh, hd },   rx, rz, D);
    Vec3 fBR  = lidDualHingeFast((Vec3){  hw + shiftX, -hh, hd },   rx, rz, D);
    Vec3 fBL  = lidDualHingeFast((Vec3){ -hw + shiftX, -hh, hd },   rx, rz, D);
    Vec3 fmTL = lidDualHingeFast((Vec3){ -hw + shiftX,  hh, 0.0f }, rx, rz, D);
    Vec3 fmTR = lidDualHingeFast((Vec3){  hw + shiftX,  hh, 0.0f }, rx, rz, D);
    Vec3 fmBR = lidDualHingeFast((Vec3){  hw + shiftX, -hh, 0.0f }, rx, rz, D);
    Vec3 fmBL = lidDualHingeFast((Vec3){ -hw + shiftX, -hh, 0.0f }, rx, rz, D);

    pushFace(faces, &fCount, 72, fTR, fmTR, fmBR, fBR, colRim,  NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);
    pushFace(faces, &fCount, 72, fmTL, fmTR, fTR, fTL, colDark, NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);
    pushFace(faces, &fCount, 72, fBL, fBR, fmBR, fmBL, colDark, NULL, 0,0,0,0, isOpen, 0, 0.0f, 1);

    float frontZ = pushFace(faces, &fCount, 72, fTL, fTR, fBR, fBL, colShell, NULL, 0,0,0,0, 0, 0, 0.0f, 1);
    if (frontZ > -900.0f && frontTex) {
        Vec3 faTL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.01f,  hh - 0.035f, hd + 0.004f }, rx, rz, D);
        Vec3 faTR = lidDualHingeFast((Vec3){  hw + shiftX - 0.025f, hh - 0.035f, hd + 0.004f }, rx, rz, D);
        Vec3 faBR = lidDualHingeFast((Vec3){  hw + shiftX - 0.025f,-hh + 0.035f, hd + 0.004f }, rx, rz, D);
        Vec3 faBL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.01f, -hh + 0.035f, hd + 0.004f }, rx, rz, D);
        pushSubdivTexUV(faces, &fCount, 72, faTL, faTR, faBR, faBL, colWhite, frontTex,
                        0.5f, 0.5f, (float)frontTex->Width - 0.5f, (float)frontTex->Height - 0.5f, subCols, subRows, frontZ + 0.004f);
    }

    /* Authentic 1:1 Inside Front Lid + Manual tucked UNDER the 2 molded black plastic clips */
    if (isOpen) {
        float inLidZ = pushFace(faces, &fCount, 72, fTR, fTL, fBL, fBR, colWhite,
                                &gCaseMoldTex, 0.5f, 0.5f, 123.5f, 159.5f, 0, 0, 0.0f, 1);
        if (inLidZ > -900.0f && gOpenAnim > 0.16f) {
            Vec3 mnTL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.10f,  hh - 0.12f, hd - 0.016f }, rx, rz, D);
            Vec3 mnTR = lidDualHingeFast((Vec3){  hw + shiftX - 0.09f,  hh - 0.12f, hd - 0.016f }, rx, rz, D);
            Vec3 mnBR = lidDualHingeFast((Vec3){  hw + shiftX - 0.09f, -hh + 0.12f, hd - 0.016f }, rx, rz, D);
            Vec3 mnBL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.10f, -hh + 0.12f, hd - 0.016f }, rx, rz, D);
            if (frontTex)
                pushSubdivTexUV(faces, &fCount, 72, mnTR, mnTL, mnBL, mnBR, colWhite, frontTex,
                                0.5f, 0.5f, (float)frontTex->Width - 0.5f, (float)frontTex->Height - 0.5f, 2, 2, inLidZ + 0.004f);
            else
                pushFace(faces, &fCount, 72, mnTR, mnTL, mnBL, mnBR, kcRgba(238, 234, 224, 128), NULL, 0,0,0,0, 0, 1, inLidZ + 0.004f, 1);

            float clipYs[2] = { hh - 0.15f, -hh + 0.15f };
            for (int ci = 0; ci < 2; ci++) {
                float cyc = clipYs[ci];
                Vec3 cTL = lidDualHingeFast((Vec3){  hw + shiftX - 0.34f, cyc + 0.045f, hd - 0.024f }, rx, rz, D);
                Vec3 cTR = lidDualHingeFast((Vec3){  hw + shiftX - 0.04f, cyc + 0.045f, hd - 0.024f }, rx, rz, D);
                Vec3 cBR = lidDualHingeFast((Vec3){  hw + shiftX - 0.04f, cyc - 0.045f, hd - 0.024f }, rx, rz, D);
                Vec3 cBL = lidDualHingeFast((Vec3){  hw + shiftX - 0.34f, cyc - 0.045f, hd - 0.024f }, rx, rz, D);
                pushFace(faces, &fCount, 72, cTR, cTL, cBL, cBR, colClip, NULL, 0,0,0,0, 0, 1, inLidZ + 0.008f, 1);
                /* Subtle molded highlight ridge on clip */
                Vec3 hTL = lidDualHingeFast((Vec3){  hw + shiftX - 0.33f, cyc + 0.045f, hd - 0.026f }, rx, rz, D);
                Vec3 hTR = lidDualHingeFast((Vec3){  hw + shiftX - 0.05f, cyc + 0.045f, hd - 0.026f }, rx, rz, D);
                Vec3 hBR = lidDualHingeFast((Vec3){  hw + shiftX - 0.05f, cyc + 0.030f, hd - 0.026f }, rx, rz, D);
                Vec3 hBL = lidDualHingeFast((Vec3){  hw + shiftX - 0.33f, cyc + 0.030f, hd - 0.026f }, rx, rz, D);
                pushFace(faces, &fCount, 72, hTR, hTL, hBL, hBR, colClipHi, NULL, 0,0,0,0, 0, 1, inLidZ + 0.009f, 1);
            }
        }
    }

    /* D. Optical PS2 DVD Disc — perfectly straight & circular (aspect-compensated) and backface-culled */
    if (gOpenAnim > 0.16f && (innerTrayZ > -900.0f || gDiscPop > 0.05f)) {
        GSTEXTURE *dTex = getDiscTex();
        float discR = 0.56f;
        float cx3 = shiftX + gDiscPop * 0.14f;
        float cy3 = -0.275f + gDiscPop * 0.30f;
        float cz3 = -hd + 0.045f + gDiscPop * 0.68f;
        /* Keep disc perfectly upright when seated; rotate smoothly only when popped out */
        float ang = (gDiscPop > 0.05f) ? gDiscSpin : 0.0f;
        float cs = cosf(ang), sn = sinf(ang);
        Vec3 lc[4] = { {-discR, discR, 0}, {discR, discR, 0}, {discR, -discR, 0}, {-discR, -discR, 0} };
        Vec3 wv[4];
        for (int k = 0; k < 4; k++) {
            wv[k] = (Vec3){ cx3 + lc[k].x * cs - lc[k].y * sn, cy3 + lc[k].x * sn + lc[k].y * cs, cz3 };
        }
        int useSeatedZ = (gDiscPop <= 0.05f && innerTrayZ > -900.0f);
        pushFace(faces, &fCount, 72, wv[0], wv[1], wv[2], wv[3],
                 colWhite, dTex, 0.5f, 0.5f, (float)dTex->Width - 0.5f, (float)dTex->Height - 0.5f,
                 0, useSeatedZ, innerTrayZ + 0.010f, 0);
    }

    /* Fast insertion sort (nearly sorted -> ~O(N)) */
    for (int i = 1; i < fCount; i++) {
        Face3D key = faces[i];
        int j = i - 1;
        while (j >= 0 && faces[j].sortZ > key.sortZ) {
            faces[j + 1] = faces[j];
            j--;
        }
        faces[j + 1] = key;
    }

    for (int i = 0; i < fCount; i++) {
        Face3D *f = &faces[i];
        if (f->tex) {
            if (f->opaqueTex)
                rmDrawTexQuad3DOpaque(f->tex, f->u0, f->v0, f->u1, f->v1,
                                      f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                                      f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
            else
                rmDrawTexQuad3D(f->tex, f->u0, f->v0, f->u1, f->v1,
                                f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                                f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
        } else {
            rmDrawColorQuad3D(f->p[0].x, f->p[0].y, f->p[1].x, f->p[1].y,
                              f->p[2].x, f->p[2].y, f->p[3].x, f->p[3].y, f->color);
        }
    }
}

static void drawIconLabel(unsigned int iconId, int x, int y, const char *lbl, u64 col)
{
    GSTEXTURE *ic = modernUIIcon(iconId);
    int tx = x;
    if (ic && ic->Mem) {
        rmDrawPixmap(ic, x, y + 1, ALIGN_NONE, 16, 16, SCALING_NONE, gDefaultCol);
        tx += 20;
    }
    modernUILabel(gUiFont, tx, y, 120, lbl, col);
}

static void drawDiscSprite(GSTEXTURE *dTex, float cx, float cy, float r, float spin)
{
    if (!dTex || !dTex->Mem) return;
    float cs = cosf(spin), sn = sinf(spin);
    float rxScale = (float)rmWideScale(1000) / 1000.0f;
    float lx[4] = { -r, r, r, -r }, ly[4] = { -r, -r, r, r };
    float px[4], py[4];
    for (int k = 0; k < 4; k++) {
        px[k] = cx + (lx[k] * cs - ly[k] * sn) * rxScale;
        py[k] = cy + (lx[k] * sn + ly[k] * cs);
    }
    rmDrawTexQuad3D(dTex, 0.5f, 0.5f, (float)dTex->Width - 0.5f, (float)dTex->Height - 0.5f,
                    px[0], py[0], px[1], py[1], px[2], py[2], px[3], py[3], kcTexWhite());
}

static void populateGameMetadataFromMenuItem(struct menu_item *mItem)
{
    gGameId[0] = '\0';
    gGameTitle[0] = '\0';
    gPrefix[0] = '\0';
    gPlatformKind = 0;

    if (!mItem || !mItem->current)
        return;

    item_list_t *list = mItem->userdata;
    submenu_list_t *cur = mItem->current;
    const char *ttl = submenuItemGetText(&cur->item);
    if (ttl)
        snprintf(gGameTitle, sizeof(gGameTitle), "%s", ttl);
    if (list) {
        if (list->mode == POPS_MODE) gPlatformKind = 1;
        else if (list->mode == APP_MODE) gPlatformKind = 2;
        if (list->itemGetStartup) {
            const char *sid = list->itemGetStartup(list, cur->item.id);
            if (sid) snprintf(gGameId, sizeof(gGameId), "%s", sid);
        }
        if (list->mode == POPS_MODE) {
            const char *ppfx = popsGetItemPrefix(cur->item.id);
            if (ppfx) snprintf(gPrefix, sizeof(gPrefix), "%s", ppfx);
        } else if (list->itemGetPrefix) {
            char *pfx = list->itemGetPrefix(list);
            if (pfx) snprintf(gPrefix, sizeof(gPrefix), "%s", pfx);
        }
    }
}

static void loadActiveBoxArt(menu_list_t *selectedMenu)
{
    kcPdfClose(&gPdf);
    freeKcTex(&gTexFront);
    freeKcTex(&gTexBack);
    freeKcTex(&gTexSpine);
    freeKcTex(&gTexDisc);
    freeKcTex(&gTexBg);
    gSharedCov = NULL;
    gSharedBg = NULL;
    gSharedDisc = NULL;

    if (selectedMenu && selectedMenu->item)
        populateGameMetadataFromMenuItem(selectedMenu->item);

    modernUIGetSelectedArt(selectedMenu, &gSharedCov, &gSharedBg, &gSharedDisc);
    if (!gSharedCov) {
        char path[256];
        if (findArtFile("COV", path, sizeof(path))) loadKcTexPot(&gTexFront, path, gPlatformKind == 1 ? 256 : 128, 256, 1);
    }
    gSpineTried = 0;
    gBackTried = 0;
    gDiscTried = 0;
    gManualChecked = 0;
    gHasManual = 0;
    gPdfLoadingPending = 0;
}

void keepcaseBox3DOpen(menu_list_t *selectedMenu)
{
    keepcaseBox3DClose();
    initStaticBakedTextures();
    if (gUiFont < 0) {
        gUiFont = fntLoadFile(NULL, 15);
        if (gUiFont < 0) gUiFont = FNT_DEFAULT;
    }

    gBoxMenu = selectedMenu;
    loadActiveBoxArt(selectedMenu);

    gMode = KC_MODE_BOX;
    gActionIdx = 0; /* Jogar focused first on the left */
    gLaunchSeq = 0;
    gLaunchingOverlay = 0;
    gLaunchTimer = 0.0f;
    gInsertAnim = 0.0f;
    gPullAnim = 0.0f;
    gClosing = 0;
    gYaw = 0.0f; gTargetYaw = 0.44f;
    gPitch = 0.0f; gTargetPitch = 0.06f;
    gZoom = 1.0f; gTargetZoom = 1.0f;
    gOpenAnim = 0.0f; gIsOpen = 0;
    gDiscPop = 0.0f; gDiscOut = 0; gDiscSpin = 0.0f;
    gAutoRot = 0;
    gToastTimer = 0;
}

void keepcaseBox3DBeginDirectLaunchItem(struct menu_item *curMenu)
{
    if (gLaunchingOverlay)
        return;
    initStaticBakedTextures();
    if (gUiFont < 0) {
        gUiFont = fntLoadFile(NULL, 15);
        if (gUiFont < 0) gUiFont = FNT_DEFAULT;
    }
    freeKcTex(&gTexFront);
    freeKcTex(&gTexDisc);
    freeKcTex(&gTexBg);
    gSharedCov = NULL;
    gSharedBg = NULL;
    gSharedDisc = NULL;

    populateGameMetadataFromMenuItem(curMenu);
    menu_list_t tmpNode = { curMenu, NULL, NULL };
    modernUIGetSelectedArt(&tmpNode, &gSharedCov, &gSharedBg, &gSharedDisc);
    char path[256];
    if (!gSharedCov && findArtFile("COV", path, sizeof(path)))
        loadKcTexPot(&gTexFront, path, 128, 256, 1);
    if (!gSharedDisc && findArtFile("ICO", path, sizeof(path)))
        loadKcTexPot(&gTexDisc, path, 256, 256, 0);
    gLaunchingOverlay = 1;
}

void keepcaseBox3DEndDirectLaunch(void)
{
    if (gLaunchingOverlay) {
        gLaunchingOverlay = 0;
        keepcaseBox3DClose();
    }
}

void keepcaseBox3DClose(void)
{
    kcPdfClose(&gPdf);
    freeKcTex(&gTexFront);
    freeKcTex(&gTexBack);
    freeKcTex(&gTexSpine);
    freeKcTex(&gTexDisc);
    freeKcTex(&gTexBg);
    gSharedCov = NULL;
    gSharedBg = NULL;
    gSharedDisc = NULL;
    gBoxMenu = NULL;
    gSpineTried = 1;
    gBackTried = 1;
    gDiscTried = 1;
    gManualChecked = 1;
    gHasManual = 0;
    gPdfLoadingPending = 0;
}

int keepcaseBox3DIsLaunching(void)
{
    return gLaunchingOverlay;
}

/* Polished Ouroboros Launch Card: Hero BG + Cover + Disc + Accent Progress Bar + Centered Title */
void keepcaseBox3DRenderLoading(void)
{
    u64 inkW = kcRgba(124, 125, 127, 128);
    u64 inkM = kcRgba(92, 98, 112, 128);
    u64 inkAcc = modernUIAccentColor(2);
    u64 colAcc = modernUIAccentColor(0);

    gDiscSpin += 0.14f;
    gClock += 1.0f / 60.0f;

    /* Single-pass darkened opaque BG (zero alpha blend, zero overdraw!) */
    GSTEXTURE *bgTex = getBgTex();
    if (bgTex) {
        rmDrawTexQuad3DOpaque(bgTex, 0.5f, 0.5f, (float)bgTex->Width - 0.5f, (float)bgTex->Height - 0.5f,
                              0.0f, 0.0f, 640.0f, 0.0f, 640.0f, 480.0f, 0.0f, 480.0f, GS_SETREG_RGBAQ(0x28, 0x2A, 0x30, 0x80, 0x00));
    } else {
        rmDrawRect(0, 0, 640, 480, kcRgba(5, 6, 8, 128));
    }

    /* Centered Ouroboros Launch Card (464x192, rounded OLED panel) */
    int cx = 88, cy = 144, cw = 464, ch = 192;
    modernUIPanel(cx, cy, cw, ch);

    /* Top PS2 Optical Drive Slot Strip with active Ouroboros Accent */
    modernUIRoundedRect(cx + 20, cy + 14, cw - 40, 6, 3, kcRgba(3, 4, 6, 128));
    modernUIRoundedRect(cx + 20, cy + 12, cw - 40, 2, 1, colAcc);

    /* Left: Spinning Disc peeking behind Crisp Cover Art */
    GSTEXTURE *dTex = getDiscTex();
    drawDiscSprite(dTex, (float)(cx + 102), (float)(cy + 98), 44.0f, gDiscSpin);
    GSTEXTURE *fTex = getFrontTex();
    if (fTex) {
        rmDrawRect(cx + 24, cy + 36, 78, 110, kcRgba(12, 13, 18, 128));
        rmDrawTexQuad3D(fTex, 0.5f, 0.5f, (float)fTex->Width - 0.5f, (float)fTex->Height - 0.5f,
                        (float)(cx + 26), (float)(cy + 38), (float)(cx + 100), (float)(cy + 38),
                        (float)(cx + 100), (float)(cy + 144), (float)(cx + 26), (float)(cy + 144), kcTexWhite());
    }

    /* Right: Editorial Title, ID, Status & Animated Progress Bar */
    int tx = cx + 162;
    int tw = cw - 182;
    int pt = kcIsPt();
    const char *platHdr = (gPlatformKind == 1)
        ? (pt ? "PLAYSTATION 1  ·  INICIANDO" : "PLAYSTATION 1  ·  LAUNCHING")
        : (gPlatformKind == 2)
            ? (pt ? "APLICATIVO  ·  INICIANDO" : "APPLICATION  ·  LAUNCHING")
            : (pt ? "PLAYSTATION 2  ·  INICIANDO" : "PLAYSTATION 2  ·  LAUNCHING");
    modernUILabel(gUiFont, tx, cy + 44, tw, platHdr, inkAcc);
    modernUILabel(gUiFont, tx, cy + 70, tw, gGameTitle[0] ? gGameTitle : "PlayStation 2", inkW);
    if (gGameId[0]) {
        modernUILabel(gUiFont, tx, cy + 94, tw, gGameId, inkM);
    }

    /* Animated Ouroboros Loading Track (rounded!) */
    int barX = tx, barY = cy + 126, barW = tw, barH = 6;
    modernUIRoundedRect(barX, barY, barW, barH, 3, kcRgba(24, 28, 36, 128));
    float phase = 0.5f + 0.5f * sinf(gClock * 4.5f);
    int segW = barW / 3;
    int segX = barX + (int)(phase * (float)(barW - segW));
    modernUIRoundedRect(segX, barY, segW, barH, 3, colAcc);

    modernUILabel(gUiFont, tx, cy + 142, tw, pt ? "Carregando jogo..." : "Loading game...", inkM);
}

static void launchNativeOplGame(void)
{
    menu_list_t *m = gBoxMenu;
    gLaunchingOverlay = 1;
    /* Keep gTexFront/gTexDisc/gTexBg alive while OPL runs guiRenderTextScreen! */
    guiSwitchScreen(GUI_SCREEN_MAIN);
    if (m && m->item) {
        if (gSelectButton == KEY_CIRCLE && m->item->execCircle)
            m->item->execCircle(m->item);
        else if (m->item->execCross)
            m->item->execCross(m->item);
    }
    gLaunchingOverlay = 0;
    keepcaseBox3DClose();
}

void keepcaseBox3DHandleInput(void)
{
    int btnOk   = gSelectButton;
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    const float dt = 1.0f / 60.0f;
    gClock += dt;
    if (gToastTimer > 0) gToastTimer--;

    if (gMode == KC_MODE_LAUNCHING) {
        gInsertAnim += 1.0f / 44.0f;
        gDiscSpin += dt * 7.5f;
        if (gInsertAnim >= 1.0f) {
            launchNativeOplGame();
        }
        return;
    }

    if (gMode == KC_MODE_MANUAL) {
        if (getKeyOn(btnBack)) {
            kcSaveBookmark(gGameId, gPdf.currentPage);
            kcPdfClose(&gPdf);
            gMode = KC_MODE_BOX;
            sfxPlay(SFX_CANCEL);
            return;
        }
        int unzoomed = (gPdf.targetZoom <= 1.05f);
        int prevPg = getKeyOn(KEY_L1) || (unzoomed && getKey(KEY_LEFT));
        int nextPg = getKeyOn(KEY_R1) || (unzoomed && getKey(KEY_RIGHT));
        int jumpBack = unzoomed && getKeyOn(KEY_UP);
        int jumpFwd  = unzoomed && getKeyOn(KEY_DOWN);
        int jumpCover = getKeyOn(KEY_TRIANGLE);

        int targetPg = -1;
        if (prevPg && gPdf.currentPage > 0) targetPg = gPdf.currentPage - 1;
        else if (nextPg && gPdf.currentPage + 1 < gPdf.pageCount) targetPg = gPdf.currentPage + 1;
        else if (jumpBack && gPdf.currentPage > 0) targetPg = (gPdf.currentPage >= 5) ? (gPdf.currentPage - 5) : 0;
        else if (jumpFwd && gPdf.currentPage + 1 < gPdf.pageCount) {
            targetPg = gPdf.currentPage + 5;
            if (targetPg >= gPdf.pageCount) targetPg = gPdf.pageCount - 1;
        } else if (jumpCover && gPdf.currentPage != 0) targetPg = 0;

        if (targetPg >= 0 && targetPg != gPdf.currentPage) {
            kcPdfLoadPage(&gPdf, targetPg);
            kcSaveBookmark(gGameId, gPdf.currentPage);
            gPdf.panX = 0.0f; gPdf.panY = 0.0f;
            sfxPlay(SFX_CURSOR);
        }
        if (getKeyPressed(KEY_R2)) { gPdf.targetZoom += 0.035f; }
        if (getKeyPressed(KEY_L2)) { gPdf.targetZoom -= 0.035f; }
        if (getKeyOn(KEY_SQUARE)) {
            gPdf.targetZoom = 1.0f;
            gPdf.panX = 0.0f; gPdf.panY = 0.0f;
            sfxPlay(SFX_CURSOR);
        }
        if (gPdf.targetZoom < 1.0f) gPdf.targetZoom = 1.0f;
        if (gPdf.targetZoom > 3.0f) gPdf.targetZoom = 3.0f;
        gPdf.zoom += (gPdf.targetZoom - gPdf.zoom) * 0.20f;

        if (gPdf.zoom > 1.02f) {
            float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
            padGetAnalogs(&lx, &ly, &rx, &ry);
            float spd = 6.0f * gPdf.zoom;
            if (getKeyPressed(KEY_LEFT))  gPdf.panX -= spd;
            if (getKeyPressed(KEY_RIGHT)) gPdf.panX += spd;
            if (getKeyPressed(KEY_UP))    gPdf.panY -= spd;
            if (getKeyPressed(KEY_DOWN))  gPdf.panY += spd;
            gPdf.panX += (lx + rx) * spd * 1.15f;
            gPdf.panY += (ly + ry) * spd * 1.15f;
            float maxX = 160.0f * (gPdf.zoom - 1.0f);
            float maxY = 180.0f * (gPdf.zoom - 1.0f);
            if (gPdf.panX < -maxX) gPdf.panX = -maxX;
            if (gPdf.panX >  maxX) gPdf.panX =  maxX;
            if (gPdf.panY < -maxY) gPdf.panY = -maxY;
            if (gPdf.panY >  maxY) gPdf.panY =  maxY;
        } else {
            gPdf.panX *= 0.8f;
            gPdf.panY *= 0.8f;
        }
        return;
    }

    /* 1-frame deferred PDF open so "Opening PDF manual..." renders cleanly before USB/SMB I/O */
    if (gPdfLoadingPending) {
        gPdfLoadingPending = 0;
        char pdfPath[256];
        int savedPg = kcGetBookmark(gGameId);
        if (findManualFile(pdfPath, sizeof(pdfPath)) && kcPdfOpen(&gPdf, pdfPath)) {
            if (savedPg >= gPdf.pageCount) savedPg = 0;
            if (kcPdfLoadPage(&gPdf, savedPg)) {
                gMode = KC_MODE_MANUAL;
                sfxPlay(SFX_CONFIRM);
                return;
            }
        }
        showToast(gPdf.statusMsg[0] ? gPdf.statusMsg : (kcIsPt() ? "Manual _MANUAL.pdf não encontrado em ART/" : "Manual _MANUAL.pdf not found in ART/"), 150);
        sfxPlay(SFX_CANCEL);
        return;
    }

    /* Keep shared Cover/BG pointers fresh & demandedFrame alive every frame so switching games
     * in 3D mode immediately updates _BG/_COV without texcache canceling the async request! */
    if (gBoxMenu && !gClosing) {
        GSTEXTURE *freshCov = NULL, *freshBg = NULL, *freshDisc = NULL;
        modernUIGetSelectedArt(gBoxMenu, &freshCov, &freshBg, &freshDisc);
        gSharedCov = freshCov;
        gSharedBg  = freshBg;
        if (freshDisc) gSharedDisc = freshDisc;
    }

    /* Lazy-load spine/back ONLY after pull-out settles (zero I/O during animation!) */
    stepLazySideArt();

    /* Smooth pull-off-shelf / put-back-on-shelf animation */
    if (gClosing) {
        gPullAnim -= 0.09f;
        gIsOpen = 0; gDiscOut = 0;
        gTargetYaw = 0.0f; gTargetPitch = 0.0f; gTargetZoom = 1.0f;
        gYaw   += (0.0f - gYaw) * 0.24f;
        gPitch += (0.0f - gPitch) * 0.24f;
        gZoom  += (1.0f - gZoom) * 0.24f;
        gOpenAnim *= 0.78f;
        gDiscPop  *= 0.78f;
        if (gPullAnim <= 0.0f) {
            gPullAnim = 0.0f;
            gClosing = 0;
            keepcaseBox3DClose();
            guiSwitchScreen(GUI_SCREEN_MAIN);
        }
        return;
    } else if (gPullAnim < 1.0f) {
        gPullAnim += 0.075f;
        if (gPullAnim > 1.0f) gPullAnim = 1.0f;
    }

    if (gLaunchSeq) {
        float prevT = gLaunchTimer;
        gLaunchTimer += dt;
        if (prevT < 0.40f && gLaunchTimer >= 0.40f) {
            gDiscOut = 1;
            sfxPlay(SFX_TRANSITION);
        }
        if (gLaunchTimer >= 1.05f) {
            gLaunchSeq = 0;
            gInsertAnim = 0.0f;
            gMode = KC_MODE_LAUNCHING;
            sfxPlay(SFX_CONFIRM);
        }
    } else if (getKeyOn(btnBack)) {
        gClosing = 1;
        gAutoRot = 0;
        sfxPlay(SFX_CANCEL);
        return;
    } else {
        float lx = 0.0f, ly = 0.0f, rx = 0.0f, ry = 0.0f;
        padGetAnalogs(&lx, &ly, &rx, &ry);
        int leftStickActive = (fabsf(lx) > 0.22f || fabsf(ly) > 0.22f);

        if (!leftStickActive) {
            if (getKey(KEY_LEFT))  { gActionIdx = (gActionIdx + 3) % 4; sfxPlay(SFX_CURSOR); }
            if (getKey(KEY_RIGHT)) { gActionIdx = (gActionIdx + 1) % 4; sfxPlay(SFX_CURSOR); }
            /* D-Pad Up/Down flips directly through games on the shelf without leaving 3D mode! */
            int stepGame = getKey(KEY_UP) ? -1 : (getKey(KEY_DOWN) ? 1 : 0);
            if (stepGame && gBoxMenu && gBoxMenu->item && gBoxMenu->item->current) {
                submenu_list_t *cur = gBoxMenu->item->current;
                submenu_list_t *nxt = NULL;
                if (stepGame < 0) {
                    if (cur->prev) nxt = cur->prev;
                    else { nxt = cur; while (nxt->next) nxt = nxt->next; }
                } else {
                    if (cur->next) nxt = cur->next;
                    else nxt = gBoxMenu->item->submenu;
                }
                if (nxt && nxt != cur) {
                    gBoxMenu->item->current = nxt;
                    gBoxMenu->item->pagestart = nxt;
                    gIsOpen = 0; gDiscOut = 0; gOpenAnim = 0.0f; gDiscPop = 0.0f;
                    loadActiveBoxArt(gBoxMenu);
                    gYaw = (stepGame > 0) ? 0.22f : 0.62f;
                    gTargetYaw = 0.44f;
                    gTargetPitch = 0.06f;
                    sfxPlay(SFX_CURSOR);
                }
            }
        }
        if (getKeyOn(KEY_L1)) {
            gAutoRot = 0;
            gTargetYaw -= M_PI * 0.5f;
            sfxPlay(SFX_CURSOR);
        }
        if (getKeyOn(KEY_R1)) {
            gAutoRot = 0;
            gTargetYaw += M_PI * 0.5f;
            sfxPlay(SFX_CURSOR);
        }
        if (getKeyOn(KEY_SQUARE)) { gAutoRot = !gAutoRot; sfxPlay(SFX_CURSOR); }
        if (getKeyOn(KEY_TRIANGLE)) {
            gTargetYaw = gIsOpen ? 0.0f : 0.44f;
            gTargetPitch = gIsOpen ? 0.0f : 0.06f;
            gTargetZoom = 1.0f;
            sfxPlay(SFX_CURSOR);
        }
        if (getKeyOn(btnOk)) {
            if (gActionIdx == 0) {
                gLaunchSeq = 1;
                gLaunchTimer = 0.0f;
                gAutoRot = 0;
                gIsOpen = 1;
                gTargetYaw = 0.0f;
                gTargetPitch = 0.0f;
                gTargetZoom = 1.0f;
                sfxPlay(SFX_CONFIRM);
            } else if (gActionIdx == 1) {
                gIsOpen = !gIsOpen;
                if (!gIsOpen) gDiscOut = 0;
                gTargetYaw = gIsOpen ? 0.0f : 0.44f;
                gTargetPitch = gIsOpen ? 0.0f : 0.06f;
                sfxPlay(SFX_TRANSITION);
            } else if (gActionIdx == 2) {
                if (!gIsOpen) gIsOpen = 1;
                gDiscOut = !gDiscOut;
                sfxPlay(SFX_TRANSITION);
            } else if (gActionIdx == 3) {
                gPdfLoadingPending = 1;
                sfxPlay(SFX_CURSOR);
            }
        }

        float rotXIn = rx + lx;
        float rotYIn = ry + ly;
        if (fabsf(rotXIn) > 0.01f || fabsf(rotYIn) > 0.01f) {
            gAutoRot = 0;
            gTargetYaw   += rotXIn * 3.8f * dt;
            gTargetPitch += rotYIn * 2.4f * dt;
        } else if (gAutoRot) {
            gTargetYaw += 0.85f * dt;
        }

        if (getKeyPressed(KEY_R2)) gTargetZoom += 1.15f * dt;
        if (getKeyPressed(KEY_L2)) gTargetZoom -= 1.15f * dt;
        if (gTargetPitch > 0.78f) gTargetPitch = 0.78f;
        if (gTargetPitch < -0.78f) gTargetPitch = -0.78f;
        if (gTargetZoom < 0.65f) gTargetZoom = 0.65f;
        if (gTargetZoom > 1.85f) gTargetZoom = 1.85f;
    }

    gYaw   += (gTargetYaw - gYaw) * 0.16f;
    gPitch += (gTargetPitch - gPitch) * 0.16f;
    gZoom  += (gTargetZoom - gZoom) * 0.18f;
    gOpenAnim += ((gIsOpen ? 1.0f : 0.0f) - gOpenAnim) * 0.14f;
    gDiscPop  += (((gIsOpen && gDiscOut) ? 1.0f : 0.0f) - gDiscPop) * 0.15f;
    gDiscSpin += dt * (gDiscOut ? 2.4f : 0.0f);
}

void keepcaseBox3DRender(void)
{
    u64 inkW = kcRgba(124, 125, 127, 128);
    u64 inkM = kcRgba(96, 102, 114, 128);
    unsigned int backIcon = (gSelectButton == KEY_CIRCLE) ? CROSS_ICON : CIRCLE_ICON;
    int pt = kcIsPt();

    if (gMode == KC_MODE_MANUAL) {
        rmDrawRect(0, 0, 640, 480, kcRgba(8, 9, 13, 128));
        if (gPdf.pageLoaded && gPdf.pageTex.Mem) {
            float vpTop = 48.0f, vpBot = 434.0f, vpH = vpBot - vpTop;
            float aspect = (gPdf.origH > 0) ? ((float)gPdf.origW / (float)gPdf.origH) : 0.72f;
            float baseH = vpH - 12.0f;
            float baseW = baseH * aspect;
            if (baseW > 604.0f) { baseW = 604.0f; baseH = baseW / aspect; }
            float dw = baseW * gPdf.zoom, dh = baseH * gPdf.zoom;
            float dx = 320.0f - dw * 0.5f - gPdf.panX;
            float dy = (vpTop + vpH * 0.5f) - dh * 0.5f - gPdf.panY;
            rmDrawTexQuad3D(&gPdf.pageTex, 0.5f, 0.5f, (float)gPdf.pageTex.Width - 0.5f, (float)gPdf.pageTex.Height - 0.5f,
                            dx, dy, dx + dw, dy, dx + dw, dy + dh, dx, dy + dh, kcTexWhite());
        }
        rmDrawRect(0, 0, 640, 44, kcRgba(10, 11, 14, 126));
        rmDrawRect(0, 44, 640, 1, kcRgba(38, 44, 56, 128));
        char hdr[160];
        snprintf(hdr, sizeof(hdr), "%s  ·  %s", pt ? "Manual PDF" : "PDF Manual", gGameTitle[0] ? gGameTitle : gGameId);
        modernUILabel(gUiFont, 18, 13, 405, hdr, inkW);

        char pg[64];
        snprintf(pg, sizeof(pg), "%s %d/%d  ·  %d%%", pt ? "Pag" : "Page", gPdf.currentPage + 1, gPdf.pageCount, (int)(gPdf.zoom * 100.0f + 0.5f));
        modernUILabel(gUiFont, 468, 13, 160, pg, modernUIAccentColor(2));

        rmDrawRect(0, 438, 640, 42, kcRgba(10, 11, 14, 126));
        rmDrawRect(0, 438, 640, 1, kcRgba(38, 44, 56, 128));
        modernUILabel(gUiFont, 16, 451, 316,
                      (gPdf.zoom > 1.05f)
                          ? (pt ? "L1/R1 Pág  ·  L2/R2 Zoom  ·  D-Pad Mover" : "L1/R1 Page  ·  L2/R2 Zoom  ·  D-Pad Pan")
                          : (pt ? "L1/R1 Pág  ·  Cima/Baixo ±5  ·  L2/R2 Zoom" : "L1/R1 Page  ·  Up/Down ±5  ·  L2/R2 Zoom"),
                      inkM);
        drawIconLabel(TRIANGLE_ICON, 336, 450, pt ? "Capa" : "Cover", inkW);
        drawIconLabel(SQUARE_ICON,   424, 450, "100%", inkW);
        drawIconLabel(backIcon,      514, 450, pt ? "Voltar" : "Back", inkW);
        return;
    }

    if (gMode == KC_MODE_LAUNCHING) {
        /* 1-pass darkened opaque BG (zero alpha blend, zero overdraw!) */
        GSTEXTURE *bgTex = getBgTex();
        if (bgTex) {
            rmDrawTexQuad3DOpaque(bgTex, 0.5f, 0.5f, (float)bgTex->Width - 0.5f, (float)bgTex->Height - 0.5f,
                                  0.0f, 0.0f, 640.0f, 0.0f, 640.0f, 480.0f, 0.0f, 480.0f, GS_SETREG_RGBAQ(0x28, 0x2A, 0x30, 0x80, 0x00));
        } else {
            rmDrawRect(0, 0, 640, 480, kcRgba(5, 6, 8, 128));
        }

        if (gInsertAnim < 0.60f) {
            float slideUp = gInsertAnim * gInsertAnim * 380.0f;
            renderCase3D(320.0f, 222.0f - slideUp, 190.0f, gYaw, gPitch);
        }

        GSTEXTURE *dTex = getDiscTex();
        float discY = 228.0f + gInsertAnim * gInsertAnim * 185.0f;
        drawDiscSprite(dTex, 320.0f, discY, 70.0f, gDiscSpin);

        /* Matching Ouroboros OLED Launch Bezel (rounded panel!) */
        modernUIPanel(110, 356, 420, 108);
        modernUIRoundedRect(140, 372, 360, 6, 3, kcRgba(3, 4, 6, 128));
        modernUIRoundedRect(140, 370, 360, 2, 1, modernUIAccentColor(0));
        modernUILabel(gUiFont, 212, 392, 220, pt ? "Inserindo disco..." : "Inserting disc...", inkW);
        modernUILabel(gUiFont, 140, 418, 360, gGameTitle[0] ? gGameTitle : gGameId, inkM);
        return;
    }

    /* Ease-out cubic pull-from-shelf factor */
    float inv = 1.0f - gPullAnim;
    float ease = 1.0f - inv * inv * inv;
    GSTEXTURE *bgTex = getBgTex();

    /* Single-pass darkened opaque BG when settled (zero alpha blend, 4x less fillrate!) */
    if (gPullAnim < 0.99f) {
        menuRenderMain();
        rmDrawRect(0, 0, 640, 480, kcRgba(5, 6, 9, (int)(ease * 96.0f)));
    } else if (bgTex) {
        rmDrawTexQuad3DOpaque(bgTex, 0.5f, 0.5f, (float)bgTex->Width - 0.5f, (float)bgTex->Height - 0.5f,
                              0.0f, 0.0f, 640.0f, 0.0f, 640.0f, 480.0f, 0.0f, 480.0f, GS_SETREG_RGBAQ(0x28, 0x2A, 0x30, 0x80, 0x00));
    } else {
        rmDrawRect(0, 0, 640, 480, kcRgba(5, 6, 8, 128));
    }

    float startCx = 104.0f + (float)rmWideScale(gPlatformKind == 1 ? 216 : 204) * 0.5f;
    float startCy = 255.0f;
    float curCx = startCx + (320.0f - startCx) * ease;
    float curCy = startCy + (222.0f - startCy) * ease;
    float curScale = 210.0f + (190.0f - 210.0f) * ease;

    renderCase3D(curCx, curCy, curScale, gYaw * ease, gPitch * ease);

    if (!gLaunchSeq && !gClosing && ease > 0.55f) {
        rmDrawRect(0, 0, 640, 44, kcRgba(10, 11, 14, 128));
        rmDrawRect(0, 44, 640, 1, kcRgba(38, 44, 56, 128));

        char zInfo[96];
        snprintf(zInfo, sizeof(zInfo), "%s  ·  %s",
                 pt ? "Analógico: Girar  ·  L2/R2: Zoom" : "Analog: Rotate  ·  L2/R2: Zoom",
                 gGameTitle[0] ? gGameTitle : "");
        modernUILabel(gUiFont, 18, 13, 318, zInfo, inkW);

        drawIconLabel(SQUARE_ICON,   346, 12, "Auto",   inkW);
        drawIconLabel(TRIANGLE_ICON, 434, 12, "Reset",  inkW);
        drawIconLabel(backIcon,      530, 12, pt ? "Voltar" : "Back", inkW);

        const char *labels[4] = {
            pt ? "Jogar" : "Play",
            gIsOpen ? (pt ? "Fechar caixa" : "Close Case") : (pt ? "Abrir caixa" : "Open Case"),
            gDiscOut ? (pt ? "Guardar disco" : "Store Disc") : (pt ? "Tirar disco" : "Eject Disc"),
            pt ? "Ler manual PDF" : "PDF Manual"
        };
        const int widths[4] = { 96, 134, 138, 144 };
        int dockW = 96 + 134 + 138 + 144 + 30;
        int dockX = (640 - dockW) / 2;
        int dockY = 418;
        /* Rounded Ouroboros OLED Dock + Rounded Action Buttons */
        modernUIPanel(dockX - 8, dockY - 6, dockW + 16, 46);

        int bx = dockX;
        for (int i = 0; i < 4; i++) {
            int foc = (gActionIdx == i);
            if (i == 0) {
                modernUIRoundedRect(bx, dockY, widths[i], 34, 7, foc ? modernUIAccentColor(0) : modernUIAccentColor(1));
                if (foc) modernUIRoundedRect(bx + 12, dockY + 30, widths[i] - 24, 3, 1, kcRgba(255, 255, 255, 128));
                modernUILabel(gUiFont, bx + 22, dockY + 9, widths[i] - 24, labels[i], inkW);
            } else {
                modernUIRow(bx, dockY, widths[i], 34, foc, 0);
                u64 lblCol = foc ? inkW : inkM;
                if (i == 3 && gManualChecked && !gHasManual)
                    lblCol = foc ? kcRgba(92, 96, 106, 128) : kcRgba(56, 60, 70, 128);
                int textPad = 14;
                if (i == 3 && gManualChecked && gHasManual) {
                    modernUIRoundedRect(bx + 10, dockY + 14, 6, 6, 3, modernUIAccentColor(0));
                    textPad = 21;
                }
                modernUILabel(gUiFont, bx + textPad, dockY + 9, widths[i] - textPad - 4, labels[i], lblCol);
            }
            bx += widths[i] + 10;
        }
    }

    if (gPdfLoadingPending) {
        modernUIPanel(160, 206, 320, 68);
        modernUIRoundedRect(160, 214, 3, 52, 1, modernUIAccentColor(0));
        modernUILabel(gUiFont, 184, 230, 276, pt ? "Abrindo manual PDF..." : "Opening PDF manual...", inkW);
    } else if (gToastTimer > 0) {
        modernUIPanel(90, 52, 460, 32);
        modernUILabel(gUiFont, 108, 60, 424, gToast, modernUIAccentColor(2));
    }
}
