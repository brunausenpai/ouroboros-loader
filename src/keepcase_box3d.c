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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>
#include <setjmp.h>
#include <png.h>
#include <jpeglib.h>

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

static KcViewMode gMode = KC_MODE_BOX;
static int gActionIdx = 0; /* 0=Jogar, 1=Abrir, 2=Disco, 3=Manual */
static int gLaunchSeq = 0;
static int gLaunchingOverlay = 0;
static float gLaunchTimer = 0.0f;
static float gInsertAnim = 0.0f;
static float gClock = 0.0f;
static int gSpineTried = 0;
static int gBackTried = 0;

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

static int fileExists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (f) { fclose(f); return 1; }
    return 0;
}

static int findArtFile(const char *suffix, char *outPath, int outSz)
{
    if (!gGameId[0]) return 0;
    static const char *exts[] = { "png", "jpg", "jpeg", "PNG", "JPG", "JPEG" };
    const char *roots[4];
    int nRoots = 0;
    if (gPrefix[0]) roots[nRoots++] = gPrefix;
    roots[nRoots++] = "mass0:/";
    roots[nRoots++] = "mass:/";
    roots[nRoots++] = "smb0:/";

    for (int r = 0; r < nRoots; r++) {
        for (int e = 0; e < 6; e++) {
            snprintf(outPath, outSz, "%sART/%s_%s.%s", roots[r], gGameId, suffix, exts[e]);
            if (fileExists(outPath)) return 1;
        }
    }
    outPath[0] = '\0';
    return 0;
}

static int findManualFile(char *outPath, int outSz)
{
    if (!gGameId[0]) return 0;
    static const char *exts[] = { "pdf", "PDF" };
    const char *roots[4];
    int nRoots = 0;
    if (gPrefix[0]) roots[nRoots++] = gPrefix;
    roots[nRoots++] = "mass0:/";
    roots[nRoots++] = "mass:/";
    roots[nRoots++] = "smb0:/";

    for (int r = 0; r < nRoots; r++) {
        for (int e = 0; e < 2; e++) {
            snprintf(outPath, outSz, "%sART/%s_MANUAL.%s", roots[r], gGameId, exts[e]);
            if (fileExists(outPath)) return 1;
        }
    }
    outPath[0] = '\0';
    return 0;
}

/* Native libpng loader -> RGBA8888 */
static int loadPngRgba(const char *path, u8 **outRgba, int *outW, int *outH)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return 0; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(fp); return 0; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return 0;
    }
    png_init_io(png, fp);
    png_read_info(png, info);
    int w = (int)png_get_image_width(png, info);
    int h = (int)png_get_image_height(png, info);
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

    u8 *rgba = (u8 *)malloc((size_t)w * (size_t)h * 4);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rgba || !rows) {
        if (rgba) free(rgba);
        if (rows) free(rows);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return 0;
    }
    for (int y = 0; y < h; y++) rows[y] = rgba + (size_t)y * (size_t)w * 4;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    *outRgba = rgba; *outW = w; *outH = h;
    return 1;
}

typedef struct { struct jpeg_error_mgr pub; jmp_buf jb; } ImgJpgErr;
static void imgJpgErrExit(j_common_ptr c) { longjmp(((ImgJpgErr *)c->err)->jb, 1); }

static int loadJpgRgb(const char *path, u8 **outRgb, int *outW, int *outH)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    struct jpeg_decompress_struct cinfo;
    ImgJpgErr jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = imgJpgErrExit;
    if (setjmp(jerr.jb)) {
        jpeg_destroy_decompress(&cinfo);
        fclose(fp);
        return 0;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, fp);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        fclose(fp);
        return 0;
    }
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);
    int w = (int)cinfo.output_width, h = (int)cinfo.output_height;
    u8 *rgb = (u8 *)malloc((size_t)w * (size_t)h * 3);
    if (!rgb) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        fclose(fp);
        return 0;
    }
    while ((int)cinfo.output_scanline < h) {
        JSAMPROW row = rgb + (size_t)cinfo.output_scanline * (size_t)w * 3;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    fclose(fp);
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

    if (opaque24) {
        u8 *buf = (u8 *)memalign(128, (size_t)dstW * (size_t)dstH * 3);
        if (!buf) { free(src); return 0; }
        for (int y = 0; y < dstH; y++) {
            int sy = (y * sh) / dstH;
            const u8 *row = src + (size_t)sy * (size_t)sw * (size_t)bpp;
            u8 *out = buf + (size_t)y * (size_t)dstW * 3;
            for (int x = 0; x < dstW; x++) {
                int sx = (x * sw) / dstW;
                const u8 *p = row + (size_t)sx * (size_t)bpp;
                out[x * 3 + 0] = p[0];
                out[x * 3 + 1] = p[1];
                out[x * 3 + 2] = p[2];
            }
        }
        dst->tex.PSM = GS_PSM_CT24;
        dst->tex.Mem = (u32 *)buf;
    } else {
        u32 *buf = (u32 *)memalign(128, (size_t)dstW * (size_t)dstH * 4);
        if (!buf) { free(src); return 0; }
        for (int y = 0; y < dstH; y++) {
            int sy = (y * sh) / dstH;
            const u8 *row = src + (size_t)sy * (size_t)sw * (size_t)bpp;
            u32 *out = buf + (size_t)y * (size_t)dstW;
            for (int x = 0; x < dstW; x++) {
                int sx = (x * sw) / dstW;
                const u8 *p = row + (size_t)sx * (size_t)bpp;
                u32 a = (bpp == 4) ? (((u32)p[3] * 128U + 127U) / 255U) : 0x80U;
                out[x] = (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | (a << 24);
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

static void stepLazySideArt(void)
{
    /* NEVER do USB I/O during pull-out animation! */
    if (gPullAnim < 0.99f) return;
    char path[256];
    if (!gSpineTried) {
        gSpineTried = 1;
        if (findArtFile("LAB", path, sizeof(path))) loadKcTexPot(&gTexSpine, path, 32, 256, 1);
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

static void renderCase3D(float cx, float cy, float baseScale, float yaw, float pitch)
{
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
    u64 colSheen = kcRgba(255, 255, 255, 16);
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
    if (backZ > -900.0f && gTexBack.loaded) {
        Vec3 baTL = { -hw + shiftX + 0.01f,  hh - 0.035f, -hd - 0.004f };
        Vec3 baTR = {  hw + shiftX - 0.025f, hh - 0.035f, -hd - 0.004f };
        Vec3 baBR = {  hw + shiftX - 0.025f,-hh + 0.035f, -hd - 0.004f };
        Vec3 baBL = { -hw + shiftX + 0.01f, -hh + 0.035f, -hd - 0.004f };
        pushSubdivTexUV(faces, &fCount, 72, baTR, baTL, baBL, baBR, colWhite, &gTexBack.tex,
                        0.5f, 0.5f, (float)gTexBack.tex.Width - 0.5f, (float)gTexBack.tex.Height - 0.5f, subCols, subRows, backZ + 0.004f);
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

        if (gPullAnim >= 0.99f) {
            Vec3 gTL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.01f,  hh - 0.035f, hd + 0.008f }, rx, rz, D);
            Vec3 gTR = lidDualHingeFast((Vec3){  hw + shiftX - 0.025f, hh - 0.035f, hd + 0.008f }, rx, rz, D);
            Vec3 gBR = lidDualHingeFast((Vec3){  hw + shiftX - 0.025f, hh - 0.55f,  hd + 0.008f }, rx, rz, D);
            Vec3 gBL = lidDualHingeFast((Vec3){ -hw + shiftX + 0.01f,  hh - 0.25f,  hd + 0.008f }, rx, rz, D);
            pushFace(faces, &fCount, 72, gTL, gTR, gBR, gBL, colSheen, NULL, 0,0,0,0, 0, 1, frontZ + 0.008f, 0);
        }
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

void keepcaseBox3DOpen(menu_list_t *selectedMenu)
{
    keepcaseBox3DClose();
    initStaticBakedTextures();
    if (gUiFont < 0) {
        gUiFont = fntLoadFile(NULL, 15);
        if (gUiFont < 0) gUiFont = FNT_DEFAULT;
    }

    gBoxMenu = selectedMenu;
    gGameId[0] = '\0';
    gGameTitle[0] = '\0';
    gPrefix[0] = '\0';

    if (selectedMenu && selectedMenu->item && selectedMenu->item->current) {
        item_list_t *list = selectedMenu->item->userdata;
        submenu_list_t *cur = selectedMenu->item->current;
        const char *ttl = submenuItemGetText(&cur->item);
        if (ttl) strncpy(gGameTitle, ttl, sizeof(gGameTitle) - 1);
        if (list && list->itemGetStartup) {
            const char *sid = list->itemGetStartup(list, cur->item.id);
            if (sid) strncpy(gGameId, sid, sizeof(gGameId) - 1);
        }
        if (list && list->itemGetPrefix) {
            char *pfx = list->itemGetPrefix(list);
            if (pfx) strncpy(gPrefix, pfx, sizeof(gPrefix) - 1);
        }
    }

    /* Reuse OPL's already-decoded COV, BG, ICO textures -> ZERO USB I/O & ZERO extra VRAM! */
    modernUIGetSelectedArt(selectedMenu, &gSharedCov, &gSharedBg, &gSharedDisc);
    if (!gSharedCov) {
        char path[256];
        if (findArtFile("COV", path, sizeof(path))) loadKcTexPot(&gTexFront, path, 128, 256, 1);
    }
    gSpineTried = 0;
    gBackTried = 0;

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
    u64 inkAcc = kcRgba(118, 36, 44, 128);

    gDiscSpin += 0.14f;
    gClock += 1.0f / 60.0f;

    /* Single-pass darkened opaque BG (zero alpha blend, zero overdraw!) */
    GSTEXTURE *bgTex = getBgTex();
    if (bgTex) {
        rmDrawTexQuad3DOpaque(bgTex, 0.5f, 0.5f, (float)bgTex->Width - 0.5f, (float)bgTex->Height - 0.5f,
                              0.0f, 0.0f, 640.0f, 0.0f, 640.0f, 480.0f, 0.0f, 480.0f, GS_SETREG_RGBAQ(0x28, 0x2A, 0x30, 0x80, 0x00));
    }

    /* Centered Ouroboros Launch Card (464x192, rounded OLED panel) */
    int cx = 88, cy = 144, cw = 464, ch = 192;
    modernUIPanel(cx, cy, cw, ch);

    /* Top PS2 Optical Drive Slot Strip with Ouroboros Red Accent */
    modernUIRoundedRect(cx + 20, cy + 14, cw - 40, 6, 3, kcRgba(3, 4, 6, 128));
    modernUIRoundedRect(cx + 20, cy + 12, cw - 40, 2, 1, kcRgba(224, 42, 54, 128));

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
    modernUILabel(gUiFont, tx, cy + 44, tw, pt ? "PLAYSTATION 2  ·  INICIANDO" : "PLAYSTATION 2  ·  LAUNCHING", inkAcc);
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
    modernUIRoundedRect(segX, barY, segW, barH, 3, kcRgba(224, 42, 54, 128));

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
            kcPdfClose(&gPdf);
            gMode = KC_MODE_BOX;
            sfxPlay(SFX_CANCEL);
            return;
        }
        int prevPg = getKeyOn(KEY_L1) || (gPdf.targetZoom <= 1.05f && getKey(KEY_LEFT));
        int nextPg = getKeyOn(KEY_R1) || (gPdf.targetZoom <= 1.05f && getKey(KEY_RIGHT));
        if (prevPg && gPdf.currentPage > 0) {
            kcPdfLoadPage(&gPdf, gPdf.currentPage - 1);
            gPdf.panX = 0.0f; gPdf.panY = 0.0f;
            sfxPlay(SFX_CURSOR);
        } else if (nextPg && gPdf.currentPage + 1 < gPdf.pageCount) {
            kcPdfLoadPage(&gPdf, gPdf.currentPage + 1);
            gPdf.panX = 0.0f; gPdf.panY = 0.0f;
            sfxPlay(SFX_CURSOR);
        }
        if (getKeyPressed(KEY_R2)) gPdf.targetZoom += 0.035f;
        if (getKeyPressed(KEY_L2)) gPdf.targetZoom -= 0.035f;
        if (getKeyOn(KEY_SQUARE)) {
            gPdf.targetZoom = 1.0f;
            gPdf.panX = 0.0f; gPdf.panY = 0.0f;
            sfxPlay(SFX_CURSOR);
        }
        if (gPdf.targetZoom < 1.0f) gPdf.targetZoom = 1.0f;
        if (gPdf.targetZoom > 3.0f) gPdf.targetZoom = 3.0f;
        gPdf.zoom += (gPdf.targetZoom - gPdf.zoom) * 0.20f;

        if (gPdf.zoom > 1.02f) {
            float spd = 6.0f * gPdf.zoom;
            if (getKeyPressed(KEY_LEFT))  gPdf.panX -= spd;
            if (getKeyPressed(KEY_RIGHT)) gPdf.panX += spd;
            if (getKeyPressed(KEY_UP))    gPdf.panY -= spd;
            if (getKeyPressed(KEY_DOWN))  gPdf.panY += spd;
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
                char pdfPath[256];
                if (findManualFile(pdfPath, sizeof(pdfPath)) && kcPdfOpen(&gPdf, pdfPath) && kcPdfLoadPage(&gPdf, 0)) {
                    gMode = KC_MODE_MANUAL;
                    sfxPlay(SFX_CONFIRM);
                } else {
                    showToast(gPdf.statusMsg[0] ? gPdf.statusMsg : (kcIsPt() ? "Manual _MANUAL.pdf nao encontrado em ART/" : "Manual _MANUAL.pdf not found in ART/"), 150);
                    sfxPlay(SFX_CANCEL);
                }
            }
        }

        float rotXIn = rx + lx;
        float rotYIn = ry + ly;
        if (fabsf(rotXIn) > 0.01f || fabsf(rotYIn) > 0.01f) {
            gAutoRot = 0;
            gTargetYaw   += rotXIn * 3.2f * dt;
            gTargetPitch += rotYIn * 2.0f * dt;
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
        modernUILabel(gUiFont, 468, 13, 160, pg, kcRgba(118, 60, 64, 128));

        rmDrawRect(0, 438, 640, 42, kcRgba(10, 11, 14, 126));
        rmDrawRect(0, 438, 640, 1, kcRgba(38, 44, 56, 128));
        modernUILabel(gUiFont, 18, 451, 340, pt ? "L1/R1 Pagina   ·   L2/R2 Zoom   ·   D-Pad Mover" : "L1/R1 Page   ·   L2/R2 Zoom   ·   D-Pad Pan", inkM);
        drawIconLabel(SQUARE_ICON, 392, 450, "100%", inkW);
        drawIconLabel(backIcon,    498, 450, pt ? "Voltar" : "Back", inkW);
        return;
    }

    if (gMode == KC_MODE_LAUNCHING) {
        /* 1-pass darkened opaque BG (zero alpha blend, zero overdraw!) */
        GSTEXTURE *bgTex = getBgTex();
        if (bgTex) {
            rmDrawTexQuad3DOpaque(bgTex, 0.5f, 0.5f, (float)bgTex->Width - 0.5f, (float)bgTex->Height - 0.5f,
                                  0.0f, 0.0f, 640.0f, 0.0f, 640.0f, 480.0f, 0.0f, 480.0f, GS_SETREG_RGBAQ(0x28, 0x2A, 0x30, 0x80, 0x00));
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
        modernUIRoundedRect(140, 370, 360, 2, 1, kcRgba(224, 42, 54, 128));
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
    }

    float startCx = 104.0f + (float)rmWideScale(204) * 0.5f;
    float startCy = 255.0f;
    float curCx = startCx + (320.0f - startCx) * ease;
    float curCy = startCy + (222.0f - startCy) * ease;
    float curScale = 210.0f + (190.0f - 210.0f) * ease;

    renderCase3D(curCx, curCy, curScale, gYaw * ease, gPitch * ease);

    if (!gLaunchSeq && !gClosing && ease > 0.55f) {
        rmDrawRect(0, 0, 640, 44, kcRgba(10, 11, 14, 128));
        rmDrawRect(0, 44, 640, 1, kcRgba(38, 44, 56, 128));

        char zInfo[64];
        snprintf(zInfo, sizeof(zInfo), "%s  ·  L2/R2: Zoom %d%%", pt ? "Analogico: Girar" : "Analog: Rotate", (int)(gZoom * 100.0f + 0.5f));
        modernUILabel(gUiFont, 18, 13, 305, zInfo, inkW);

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
                modernUIRoundedRect(bx, dockY, widths[i], 34, 7, foc ? kcRgba(224, 42, 54, 128) : kcRgba(130, 28, 36, 128));
                if (foc) modernUIRoundedRect(bx + 12, dockY + 30, widths[i] - 24, 3, 1, kcRgba(255, 255, 255, 128));
                modernUILabel(gUiFont, bx + 22, dockY + 9, widths[i] - 24, labels[i], inkW);
            } else {
                modernUIRow(bx, dockY, widths[i], 34, foc, 0);
                modernUILabel(gUiFont, bx + 14, dockY + 9, widths[i] - 18, labels[i], foc ? inkW : inkM);
            }
            bx += widths[i] + 10;
        }
    }

    if (gToastTimer > 0) {
        modernUIPanel(90, 52, 460, 32);
        modernUILabel(gUiFont, 108, 60, 424, gToast, kcRgba(224, 42, 54, 128));
    }
}
