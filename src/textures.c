#include "include/opl.h"
#include "include/textures.h"
#include "include/util.h"
#include "include/ioman.h"
#include <png.h>
#include <jpeglib.h>
#include <setjmp.h>
#include <errno.h>

extern void *load0_png;
extern void *load1_png;
extern void *load2_png;
extern void *load3_png;
extern void *load4_png;
extern void *load5_png;
extern void *load6_png;
extern void *load7_png;
extern void *usb_png; // Leave BDM Icon as usb.png to maintain theme compat
extern void *usb_bd_png;
extern void *ilk_bd_png;
extern void *m4s_bd_png;
extern void *hdd_bd_png;
extern void *hdd_png;
extern void *eth_png;
extern void *app_png;
extern void *Index_0_png;
extern void *Index_1_png;
extern void *Index_2_png;
extern void *Index_3_png;
extern void *Index_4_png;

extern void *left_png;
extern void *right_png;
extern void *cross_png;
extern void *triangle_png;
extern void *circle_png;
extern void *square_png;
extern void *select_png;
extern void *start_png;
/* currently unused.
extern void *up_png;
extern void *down_png;
extern void *L1_png;
extern void *L2_png;
extern void *L3_png;
extern void *R1_png;
extern void *R2_png;
extern void *R3_png; */

extern void *background_png;
extern void *info_png;
extern void *cover_png;
extern void *disc_png;
extern void *screen_png;

extern void *ELF_png;
extern void *HDL_png;
extern void *ISO_png;
extern void *ZSO_png;
extern void *UL_png;
extern void *APPS_png;
extern void *CD_png;
extern void *DVD_png;
extern void *Aspect_s_png;
extern void *Aspect_w_png;
extern void *Aspect_w1_png;
extern void *Aspect_w2_png;
extern void *Device_1_png;
extern void *Device_2_png;
extern void *Device_3_png;
extern void *Device_4_png;
extern void *Device_5_png;
extern void *Device_6_png;
extern void *Device_all_png;
extern void *Rating_0_png;
extern void *Rating_1_png;
extern void *Rating_2_png;
extern void *Rating_3_png;
extern void *Rating_4_png;
extern void *Rating_5_png;
extern void *Scan_240p_png;
extern void *Scan_240p1_png;
extern void *Scan_480i_png;
extern void *Scan_480p_png;
extern void *Scan_480p1_png;
extern void *Scan_480p2_png;
extern void *Scan_480p3_png;
extern void *Scan_480p4_png;
extern void *Scan_480p5_png;
extern void *Scan_576i_png;
extern void *Scan_576p_png;
extern void *Scan_720p_png;
extern void *Scan_1080i_png;
extern void *Scan_1080i2_png;
extern void *Scan_1080p_png;
extern void *Vmode_multi_png;
extern void *Vmode_ntsc_png;
extern void *Vmode_pal_png;

extern void *logo_png;
extern void *case_png;
extern void *apps_case_png;

// Not related to screen size, just to limit at some point
static int maxSize = 720 * 512 * 4;
static int readStage, readExpected, readReceived;
void texGetReadDiagnostics(int *stage, int *expected, int *received)
{
    *stage = readStage; *expected = readExpected; *received = readReceived;
}

typedef struct
{
    int id;
    char *name;
    void **texture;
} texture_t;

typedef struct
{
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
} png_clut_t;

typedef struct
{
    png_colorp palette;
    int numPalette;
    int numTrans;
    png_bytep trans;
} png_texture_t;

static png_texture_t pngTexture;

static texture_t internalDefault[TEXTURES_COUNT] = {
    {LOAD0_ICON, "load0", &load0_png},
    {LOAD1_ICON, "load1", &load1_png},
    {LOAD2_ICON, "load2", &load2_png},
    {LOAD3_ICON, "load3", &load3_png},
    {LOAD4_ICON, "load4", &load4_png},
    {LOAD5_ICON, "load5", &load5_png},
    {LOAD6_ICON, "load6", &load6_png},
    {LOAD7_ICON, "load7", &load7_png},
    {BDM_ICON, "usb", &usb_png},
    {USB_ICON, "usb_bd", &usb_bd_png},
    {ILINK_ICON, "ilk_bd", &ilk_bd_png},
    {MX4SIO_ICON, "m4s_bd", &m4s_bd_png},
    {HDD_BD_ICON, "hdd_bd", &hdd_bd_png},
    {HDD_ICON, "hdd", &hdd_png},
    {ETH_ICON, "eth", &eth_png},
    {APP_ICON, "app", &app_png},
    {INDEX_0, "Index_0", &Index_0_png},
    {INDEX_1, "Index_1", &Index_1_png},
    {INDEX_2, "Index_2", &Index_2_png},
    {INDEX_3, "Index_3", &Index_3_png},
    {INDEX_4, "Index_4", &Index_4_png},
    {LEFT_ICON, "left", &left_png},
    {RIGHT_ICON, "right", &right_png},
    {CROSS_ICON, "cross", &cross_png},
    {TRIANGLE_ICON, "triangle", &triangle_png},
    {CIRCLE_ICON, "circle", &circle_png},
    {SQUARE_ICON, "square", &square_png},
    {SELECT_ICON, "select", &select_png},
    {START_ICON, "start", &start_png},
    /* currently unused.
    {UP_ICON, "up", &up_png},
    {DOWN_ICON, "down", &down_png},
    {L1_ICON, "L1", &L1_png},
    {L2_ICON, "L2", &L2_png},
    {L3_ICON, "L3", &L3_png},
    {R1_ICON, "R1", &R1_png},
    {R2_ICON, "R2", &R2_png},
    {R3_ICON, "R3", &R3_png}, */
    {MAIN_BG, "background", &background_png},
    {INFO_BG, "info", &info_png},
    {COVER_DEFAULT, "cover", &cover_png},
    {DISC_DEFAULT, "disc", &disc_png},
    {SCREEN_DEFAULT, "screen", &screen_png},
    {ELF_FORMAT, "ELF", &ELF_png},
    {HDL_FORMAT, "HDL", &HDL_png},
    {ISO_FORMAT, "ISO", &ISO_png},
    {ZSO_FORMAT, "ZSO", &ZSO_png},
    {UL_FORMAT, "UL", &UL_png},
    {APP_MEDIA, "APP", &APPS_png},
    {CD_MEDIA, "CD", &CD_png},
    {DVD_MEDIA, "DVD", &DVD_png},
    {ASPECT_STD, "Aspect_s", &Aspect_s_png},
    {ASPECT_WIDE, "Aspect_w", &Aspect_w_png},
    {ASPECT_WIDE1, "Aspect_w1", &Aspect_w1_png},
    {ASPECT_WIDE2, "Aspect_w2", &Aspect_w2_png},
    {DEVICE_1, "Device_1", &Device_1_png},
    {DEVICE_2, "Device_2", &Device_2_png},
    {DEVICE_3, "Device_3", &Device_3_png},
    {DEVICE_4, "Device_4", &Device_4_png},
    {DEVICE_5, "Device_5", &Device_5_png},
    {DEVICE_6, "Device_6", &Device_6_png},
    {DEVICE_ALL, "Device_all", &Device_all_png},
    {RATING_0, "Rating_0", &Rating_0_png},
    {RATING_1, "Rating_1", &Rating_1_png},
    {RATING_2, "Rating_2", &Rating_2_png},
    {RATING_3, "Rating_3", &Rating_3_png},
    {RATING_4, "Rating_4", &Rating_4_png},
    {RATING_5, "Rating_5", &Rating_5_png},
    {SCAN_240P, "Scan_240p", &Scan_240p_png},
    {SCAN_240P1, "Scan_240p1", &Scan_240p1_png},
    {SCAN_480I, "Scan_480i", &Scan_480i_png},
    {SCAN_480P, "Scan_480p", &Scan_480p_png},
    {SCAN_480P1, "Scan_480p1", &Scan_480p1_png},
    {SCAN_480P2, "Scan_480p2", &Scan_480p2_png},
    {SCAN_480P3, "Scan_480p3", &Scan_480p3_png},
    {SCAN_480P4, "Scan_480p4", &Scan_480p4_png},
    {SCAN_480P5, "Scan_480p5", &Scan_480p5_png},
    {SCAN_576I, "Scan_576i", &Scan_576i_png},
    {SCAN_576P, "Scan_576p", &Scan_576p_png},
    {SCAN_720P, "Scan_720p", &Scan_720p_png},
    {SCAN_1080I, "Scan_1080i", &Scan_1080i_png},
    {SCAN_1080I2, "Scan_1080i2", &Scan_1080i2_png},
    {SCAN_1080P, "Scan_1080p", &Scan_1080p_png},
    {VMODE_MULTI, "Vmode_multi", &Vmode_multi_png},
    {VMODE_NTSC, "Vmode_ntsc", &Vmode_ntsc_png},
    {VMODE_PAL, "Vmode_pal", &Vmode_pal_png},
    {LOGO_PICTURE, "logo", &logo_png},
    {CASE_OVERLAY, "case", &case_png},
    {APPS_CASE_OVERLAY, "apps_case", &apps_case_png},
};

int texLookupInternalTexId(const char *name)
{
    int i;
    int result = -1;

    for (i = 0; i < TEXTURES_COUNT; i++) {
        if (!strcmp(name, internalDefault[i].name)) {
            result = internalDefault[i].id;
            break;
        }
    }

    return result;
}

static int texSizeValidate(int width, int height, u8 psm)
{
    if (width > 1024 || height > 1024)
        return -1;

    if (gsKit_texture_size(width, height, (int)psm) > maxSize)
        return -1;

    return 0;
}

static void texPrepare(GSTEXTURE *texture)
{
    texture->Width = 0;                              // Must be set by loader
    texture->Height = 0;                             // Must be set by loader
    texture->PSM = GS_PSM_CT24;                      // Must be set by loader
    texture->ClutPSM = 0;                            // Default, can be set by loader
    texture->TBW = 0;                                // gsKit internal value
    texture->Mem = NULL;                             // Must be allocated by loader
    texture->Clut = NULL;                            // Default, can be set by loader
    texture->Vram = 0;                               // VRAM allocation handled by texture manager
    texture->VramClut = 0;                           // VRAM allocation handled by texture manager
    texture->Filter = GS_FILTER_LINEAR;              // Default
    texture->ClutStorageMode = GS_CLUT_STORAGE_CSM1; // Default
    // Do not load the texture to VRAM directly, only load it to EE RAM
    texture->Delayed = 1;
}

void texFree(GSTEXTURE *texture)
{
    if (texture->Mem) {
        free(texture->Mem);
        texture->Mem = NULL;
    }
    if (texture->Clut) {
        free(texture->Clut);
        texture->Clut = NULL;
    }
}

static int texEnd(png_structp pngPtr, png_infop infoPtr, void *pFileBuffer, int status)
{
    if (pFileBuffer != NULL)
        free(pFileBuffer);

    if (infoPtr != NULL)
        png_destroy_read_struct(&pngPtr, &infoPtr, (png_infopp)NULL);

    return status;
}

static void texReadMemFunction(png_structp pngPtr, png_bytep data, png_size_t length)
{
    void **PngBufferPtr = png_get_io_ptr(pngPtr);

    memcpy(data, *PngBufferPtr, length);
    *PngBufferPtr = (u8 *)(*PngBufferPtr) + length;
}

static int texReadDownscale2x(GSTEXTURE *texture, png_structp pngPtr, int srcW, int srcH, int mode)
{
    int dstW = srcW >> 1;
    int dstH = srcH >> 1;
    if (dstW <= 0 || dstH <= 0)
        return -1;
    texture->Width = dstW;
    texture->Height = dstH;

    size_t size = gsKit_texture_size_ee(dstW, dstH, texture->PSM);
    texture->Mem = memalign(128, size);
    if (!texture->Mem)
        return -1;

    int bpp = (mode == 32) ? 4 : 3;
    u8 *rowBuf = (u8 *)malloc((size_t)srcW * (size_t)bpp);
    if (!rowBuf) {
        free(texture->Mem);
        texture->Mem = NULL;
        return -1;
    }

    u8 *dst = (u8 *)texture->Mem;
    for (int y = 0; y < srcH; y++) {
        png_read_row(pngPtr, rowBuf, NULL);
        if ((y & 1) == 0 && (y >> 1) < dstH) {
            u8 *out = dst + (size_t)(y >> 1) * (size_t)dstW * (size_t)bpp;
            if (bpp == 4) {
                for (int x = 0; x < dstW; x++) {
                    const u8 *s = rowBuf + (size_t)(x << 1) * 4;
                    out[0] = s[0];
                    out[1] = s[1];
                    out[2] = s[2];
                    out[3] = (u8)(s[3] >> 1);
                    out += 4;
                }
            } else {
                for (int x = 0; x < dstW; x++) {
                    const u8 *s = rowBuf + (size_t)(x << 1) * 3;
                    out[0] = s[0];
                    out[1] = s[1];
                    out[2] = s[2];
                    out += 3;
                }
            }
        }
    }

    free(rowBuf);
    png_read_end(pngPtr, NULL);
    return 0;
}

static int texReadDirect(GSTEXTURE *texture, png_structp pngPtr, png_infop infoPtr, int mode)
{
    int w = texture->Width, h = texture->Height;
    size_t size = gsKit_texture_size_ee(w, h, texture->PSM);
    texture->Mem = memalign(128, size);
    if (!texture->Mem) {
        LOG("TEXTURES PngReadData: Failed to allocate %d bytes\n", size);
        return -1;
    }

    png_bytep *rowPointers = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!rowPointers) {
        free(texture->Mem);
        texture->Mem = NULL;
        return -1;
    }

    u8 *mem = (u8 *)texture->Mem;
    int stride = (mode == 32) ? (w * 4) : (mode == 24) ? (w * 3) : (mode == 8) ? w : ((w + 1) / 2);
    for (int row = 0; row < h; row++)
        rowPointers[row] = mem + (size_t)row * (size_t)stride;

    png_read_image(pngPtr, rowPointers);
    free(rowPointers);

    if (mode == 32) {
        /* Convert 8-bit PNG alpha (0..255) to PS2 GS alpha (0..128) in-place */
        u32 total = (u32)w * (u32)h;
        u8 *p = mem + 3;
        while (total--) {
            *p >>= 1;
            p += 4;
        }
    } else if (mode == 8) {
        png_clut_t *clut = (png_clut_t *)texture->Clut;
        memset(&clut[pngTexture.numPalette], 0, (256 - pngTexture.numPalette) * sizeof(clut[0]));
        for (int i = 0; i < pngTexture.numPalette; i++) {
            clut[i].red = pngTexture.palette[i].red;
            clut[i].green = pngTexture.palette[i].green;
            clut[i].blue = pngTexture.palette[i].blue;
            clut[i].alpha = (i < pngTexture.numTrans) ? (pngTexture.trans[i] >> 1) : 0x80;
        }
        for (int i = 0; i < pngTexture.numPalette; i++) {
            if ((i & 0x18) == 8) {
                png_clut_t tmp = clut[i];
                clut[i] = clut[i + 8];
                clut[i + 8] = tmp;
            }
        }
    } else if (mode == 4) {
        png_clut_t *clut = (png_clut_t *)texture->Clut;
        memset(&clut[pngTexture.numPalette], 0, (16 - pngTexture.numPalette) * sizeof(clut[0]));
        for (int i = 0; i < pngTexture.numPalette; i++) {
            clut[i].red = pngTexture.palette[i].red;
            clut[i].green = pngTexture.palette[i].green;
            clut[i].blue = pngTexture.palette[i].blue;
            clut[i].alpha = (i < pngTexture.numTrans) ? (pngTexture.trans[i] >> 1) : 0x80;
        }
        for (size_t i = 0; i < size; i++)
            mem[i] = (u8)((mem[i] << 4) | (mem[i] >> 4));
    }

    png_read_end(pngPtr, NULL);
    return 0;
}

static int texLoadAll(GSTEXTURE *texture, const char *filePath, int texId)
{
    texPrepare(texture);
    png_structp pngPtr = NULL;
    png_infop infoPtr = NULL;
    png_voidp readData = NULL;
    png_rw_ptr readFunction = NULL;
    void *PngFileBufferPtr;
    void *pFileBuffer = NULL;

    if (filePath) {
        readStage = 2;
        int fd = open(filePath, O_RDONLY, 0);
        if (fd < 0)
            return ERR_BAD_FILE;

        int fileSize = lseek(fd, 0, SEEK_END);
        readStage = 3;
        readExpected = fileSize;
        if (fileSize <= 0 || lseek(fd, 0, SEEK_SET) < 0) {
            close(fd);
            return ERR_BAD_FILE;
        }

        pFileBuffer = malloc(fileSize);
        if (pFileBuffer == NULL) {
            close(fd);
            return ERR_NO_MEM;
        }

        readStage = 4;
        readReceived = 0;
        int interrupted = 0;
        while (readReceived < fileSize) {
            int amount = fileSize - readReceived;
            if (amount > 65536) amount = 65536;
            int got = read(fd, (u8 *)pFileBuffer + readReceived, amount);
            if (got < 0 && errno == EINTR && interrupted++ < 4) continue;
            if (got <= 0) {
                LOG("texLoadAll: incomplete file %s (%d/%d bytes)\n", filePath, readReceived, fileSize);
                free(pFileBuffer);
                close(fd);
                return ERR_BAD_FILE;
            }
            readReceived += got;
            interrupted = 0;
        }

        close(fd);

        PngFileBufferPtr = pFileBuffer;
        readData = &PngFileBufferPtr;
        readFunction = &texReadMemFunction;
    } else {
        if (texId == -1 || !internalDefault[texId].texture)
            return ERR_BAD_FILE;

        PngFileBufferPtr = internalDefault[texId].texture;
        readData = &PngFileBufferPtr;
        readFunction = &texReadMemFunction;
    }

    readStage = 5;
    pngPtr = png_create_read_struct(PNG_LIBPNG_VER_STRING, (png_voidp)NULL, NULL, NULL);
    if (!pngPtr)
        return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_READ_STRUCT);

    infoPtr = png_create_info_struct(pngPtr);
    if (!infoPtr)
        return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_INFO_STRUCT);

    if (setjmp(png_jmpbuf(pngPtr)))
        return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_SET_JMP);

    png_set_read_fn(pngPtr, readData, readFunction);

    unsigned int sigRead = 0;
    png_set_sig_bytes(pngPtr, sigRead);
    png_read_info(pngPtr, infoPtr);

    png_uint_32 pngWidth, pngHeight;
    int bitDepth, colorType, interlaceType;
    png_get_IHDR(pngPtr, infoPtr, &pngWidth, &pngHeight, &bitDepth, &colorType, &interlaceType, NULL, NULL);
    texture->Width = pngWidth;
    texture->Height = pngHeight;

    if (bitDepth == 16)
        png_set_strip_16(pngPtr);

    if (colorType == PNG_COLOR_TYPE_GRAY || bitDepth < 4) {
        png_set_expand(pngPtr);
        if (png_get_valid(pngPtr, infoPtr, PNG_INFO_tRNS))
            png_set_tRNS_to_alpha(pngPtr);
    }

    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(pngPtr);

    png_set_interlace_handling(pngPtr);
    png_read_update_info(pngPtr, infoPtr);
    bitDepth = png_get_bit_depth(pngPtr, infoPtr);

    int readMode = 0;
    switch (png_get_color_type(pngPtr, infoPtr)) {
        case PNG_COLOR_TYPE_RGB_ALPHA:
            texture->PSM = GS_PSM_CT32;
            readMode = 32;
            break;
        case PNG_COLOR_TYPE_RGB:
            texture->PSM = GS_PSM_CT24;
            readMode = 24;
            break;
        case PNG_COLOR_TYPE_PALETTE:
            pngTexture.palette = NULL;
            pngTexture.numPalette = 0;
            pngTexture.trans = NULL;
            pngTexture.numTrans = 0;

            png_get_PLTE(pngPtr, infoPtr, &pngTexture.palette, &pngTexture.numPalette);
            png_get_tRNS(pngPtr, infoPtr, &pngTexture.trans, &pngTexture.numTrans, NULL);
            texture->ClutPSM = GS_PSM_CT32;

            if (bitDepth == 4) {
                texture->PSM = GS_PSM_T4;
                texture->Clut = memalign(128, gsKit_texture_size_ee(8, 2, GS_PSM_CT32));
                memset(texture->Clut, 0, gsKit_texture_size_ee(8, 2, GS_PSM_CT32));
                readMode = 4;
            } else if (bitDepth == 8) {
                texture->PSM = GS_PSM_T8;
                texture->Clut = memalign(128, gsKit_texture_size_ee(16, 16, GS_PSM_CT32));
                memset(texture->Clut, 0, gsKit_texture_size_ee(16, 16, GS_PSM_CT32));
                readMode = 8;
            } else
                return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_BAD_DEPTH);
            break;
        default:
            return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_BAD_DEPTH);
    }

    int isCovArt = (filePath && (strstr(filePath, "_COV.") != NULL || strstr(filePath, "_ICO.") != NULL));
    int isBgArt  = (filePath && strstr(filePath, "_BG.") != NULL);
    int wantDown2x = (interlaceType == PNG_INTERLACE_NONE && (readMode == 24 || readMode == 32) &&
                      ((isBgArt && (texture->Width > 400 || texture->Height > 300)) ||
                       (isCovArt && (texture->Width > 280 || texture->Height > 380))));

    if (wantDown2x) {
        if (texSizeValidate(texture->Width >> 1, texture->Height >> 1, texture->PSM) < 0) {
            texFree(texture);
            return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_BAD_DIMENSION);
        }
        if (texReadDownscale2x(texture, pngPtr, texture->Width, texture->Height, readMode) < 0) {
            texFree(texture);
            return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_NO_MEM);
        }
    } else {
        if (texSizeValidate(texture->Width, texture->Height, texture->PSM) < 0) {
            texFree(texture);
            return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_BAD_DIMENSION);
        }

        if (texReadDirect(texture, pngPtr, infoPtr, readMode) < 0) {
            texFree(texture);
            return texEnd(pngPtr, infoPtr, pFileBuffer, ERR_NO_MEM);
        }
    }

    readStage = 6;
    return texEnd(pngPtr, infoPtr, pFileBuffer, 0);
}

static int texLoad(GSTEXTURE *texture, const char *filePath)
{
    return texLoadAll(texture, filePath, -1);
}

int texLoadInternal(GSTEXTURE *texture, int texId)
{
    return texLoadAll(texture, NULL, texId);
}

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf jb;
} tex_jpg_err_t;

static void texJpgErrExit(j_common_ptr cinfo)
{
    longjmp(((tex_jpg_err_t *)cinfo->err)->jb, 1);
}

static int texLoadJpg(GSTEXTURE *texture, const char *filePath)
{
    int fd = open(filePath, O_RDONLY, 0);
    if (fd < 0)
        return ERR_BAD_FILE;

    readStage = 2;
    int fileSize = lseek(fd, 0, SEEK_END);
    readStage = 3;
    readExpected = fileSize;
    if (fileSize <= 0 || fileSize > (2 * 1024 * 1024) || lseek(fd, 0, SEEK_SET) < 0) {
        close(fd);
        return ERR_BAD_FILE;
    }

    u8 *fileBuf = (u8 *)malloc((size_t)fileSize);
    if (!fileBuf) {
        close(fd);
        return ERR_NO_MEM;
    }

    readStage = 4;
    readReceived = 0;
    int interrupted = 0;
    while (readReceived < fileSize) {
        int amount = fileSize - readReceived;
        if (amount > 65536) amount = 65536;
        int got = read(fd, fileBuf + readReceived, amount);
        if (got < 0 && errno == EINTR && interrupted++ < 4) continue;
        if (got <= 0) {
            free(fileBuf);
            close(fd);
            return ERR_BAD_FILE;
        }
        readReceived += got;
        interrupted = 0;
    }
    close(fd);

    struct jpeg_decompress_struct cinfo;
    tex_jpg_err_t jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = texJpgErrExit;

    if (setjmp(jerr.jb)) {
        jpeg_destroy_decompress(&cinfo);
        free(fileBuf);
        texFree(texture);
        return ERR_BAD_FILE;
    }

    readStage = 5;
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, fileBuf, (unsigned long)fileSize);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        free(fileBuf);
        return ERR_BAD_FILE;
    }

    /* Hardware-fast IDCT downscale:
     * - _BG.jpg is darkened behind the UI with bilinear filtering -> target <= 320x240 (4x faster decode, 4x less RAM/VRAM!)
     * - _COV.jpg / others -> target <= 320x480 so oversized HD covers decode 4x faster on 294MHz EE! */
    int isBg = (filePath && strstr(filePath, "_BG.") != NULL);
    int isCov = (filePath && (strstr(filePath, "_COV.") != NULL || strstr(filePath, "_ICO.") != NULL));
    cinfo.scale_num = 1;
    cinfo.scale_denom = 1;
    if (isBg) {
        if (cinfo.image_width > 1280 || cinfo.image_height > 960)
            cinfo.scale_denom = 8;
        else if (cinfo.image_width > 640 || cinfo.image_height > 480)
            cinfo.scale_denom = 4;
        else if (cinfo.image_width > 320 || cinfo.image_height > 240)
            cinfo.scale_denom = 2;
    } else if (isCov) {
        if (cinfo.image_width > 720 || cinfo.image_height > 960)
            cinfo.scale_denom = 4;
        else if (cinfo.image_width > 260 || cinfo.image_height > 360)
            cinfo.scale_denom = 2;
    } else {
        if (cinfo.image_width > 1024 || cinfo.image_height > 1024)
            cinfo.scale_denom = 4;
        else if (cinfo.image_width > 360 || cinfo.image_height > 480)
            cinfo.scale_denom = 2;
    }

    cinfo.out_color_space = JCS_RGB;
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;
    cinfo.do_block_smoothing = FALSE;
    jpeg_start_decompress(&cinfo);

    int w = (int)cinfo.output_width;
    int h = (int)cinfo.output_height;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        free(fileBuf);
        return ERR_BAD_DIMENSION;
    }

    texPrepare(texture);
    texture->Width = w;
    texture->Height = h;
    texture->PSM = GS_PSM_CT24;

    if (texSizeValidate(texture->Width, texture->Height, texture->PSM) < 0) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        free(fileBuf);
        texFree(texture);
        return ERR_BAD_DIMENSION;
    }

    size_t texSize = gsKit_texture_size_ee(w, h, GS_PSM_CT24);
    texture->Mem = memalign(128, texSize);
    if (!texture->Mem) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        free(fileBuf);
        return ERR_NO_MEM;
    }

    u8 *dst = (u8 *)texture->Mem;
    int rowStride = w * 3;
    while ((int)cinfo.output_scanline < h) {
        JSAMPROW rowPtr = dst + (size_t)cinfo.output_scanline * (size_t)rowStride;
        jpeg_read_scanlines(&cinfo, &rowPtr, 1);
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(fileBuf);

    readStage = 6;
    return 0;
}

int texDiscoverLoad(GSTEXTURE *texture, const char *path, int texId)
{
    static int preferJpgBg = 1; /* Most _BG art is JPG; auto-adapts on first hit */
    static int preferJpgOther = 0;
    char filePath[256];
    readStage = 1; readExpected = -1; readReceived = 0;

    LOG("texDiscoverLoad(%s)\n", path);

    int isBg = (texId == -1 && path && strstr(path, "_BG") != NULL);
    int tryJpgFirst = (texId == -1) ? (isBg ? preferJpgBg : preferJpgOther) : 0;

    for (int pass = 0; pass < 2; pass++) {
        int doJpg = (pass == 0) ? tryJpgFirst : !tryJpgFirst;
        const char *ext = doJpg ? "jpg" : "png";
        if (texId != -1)
            snprintf(filePath, sizeof(filePath), "%s%s.%s", path, internalDefault[texId].name, ext);
        else
            snprintf(filePath, sizeof(filePath), "%s.%s", path, ext);

        int res = doJpg ? texLoadJpg(texture, filePath) : texLoad(texture, filePath);
        if (res >= 0) {
            if (texId == -1) {
                if (isBg) preferJpgBg = doJpg;
                else preferJpgOther = doJpg;
            }
            return 0;
        }
        if (res == ERR_NO_MEM)
            return ERR_NO_MEM;
    }

    return ERR_BAD_FILE;
}
