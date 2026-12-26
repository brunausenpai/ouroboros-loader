#include "include/opl.h"
#include "include/renderman.h"
#include "include/keepcase_pdf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <setjmp.h>
#include <jpeglib.h>
#include <zlib.h>

#define KC_PDF_TEX_W 512
#define KC_PDF_TEX_H 512

static inline u16 kcRgbToCt16(u8 r, u8 g, u8 b)
{
    return (u16)(((r >> 3) & 0x1F) | (((g >> 3) & 0x1F) << 5) | (((b >> 3) & 0x1F) << 10) | 0x8000);
}

static int parseIntAfterKey(const char *buf, int len, const char *key)
{
    size_t klen = strlen(key);
    for (int i = 0; i + (int)klen < len; i++) {
        if (memcmp(buf + i, key, klen) == 0) {
            int p = i + (int)klen;
            while (p < len && (buf[p] == ' ' || buf[p] == '\t' || buf[p] == '\r' || buf[p] == '\n'))
                p++;
            if (p < len && buf[p] >= '0' && buf[p] <= '9') {
                int val = 0;
                while (p < len && buf[p] >= '0' && buf[p] <= '9') {
                    val = val * 10 + (buf[p] - '0');
                    p++;
                }
                return val;
            }
        }
    }
    return 0;
}

static int hasSubstr(const char *buf, int len, const char *needle)
{
    size_t nlen = strlen(needle);
    if (nlen == 0 || (int)nlen > len) return 0;
    for (int i = 0; i <= len - (int)nlen; i++) {
        if (memcmp(buf + i, needle, nlen) == 0)
            return 1;
    }
    return 0;
}

static long findEndstream(FILE *f, long startOffset, long maxScan)
{
    if (fseek(f, startOffset, SEEK_SET) != 0)
        return -1;
    unsigned char buf[4096];
    long scanned = 0;
    const char *tag = "endstream";
    int match = 0;
    while (scanned < maxScan) {
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n == 0) break;
        for (size_t i = 0; i < n; i++) {
            if (buf[i] == (unsigned char)tag[match]) {
                match++;
                if (match == 9)
                    return startOffset + scanned + (long)i - 8;
            } else {
                match = (buf[i] == (unsigned char)tag[0]) ? 1 : 0;
            }
        }
        scanned += (long)n;
    }
    return -1;
}

int kcPdfOpen(KcPdfManual *pdf, const char *path)
{
    memset(pdf, 0, sizeof(*pdf));
    pdf->zoom = 1.0f;
    pdf->targetZoom = 1.0f;

    if (!path || !path[0]) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "Manual PDF nao encontrado em ART/");
        return 0;
    }

    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "Falha ao abrir _MANUAL.pdf");
        return 0;
    }

    strncpy(pdf->path, path, sizeof(pdf->path) - 1);

    const int CHUNK = 16384;
    const int OVERLAP = 640;
    unsigned char *buf = (unsigned char *)malloc(CHUNK + OVERLAP + 1);
    if (!buf) {
        fclose(f);
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "Memoria insuficiente para PDF");
        return 0;
    }

    long filePos = 0;
    int carry = 0;
    while (pdf->pageCount < KC_PDF_MAX_PAGES) {
        size_t nread = fread(buf + carry, 1, CHUNK, f);
        int total = carry + (int)nread;
        if (total <= 16)
            break;

        int searchEnd = (nread == (size_t)CHUNK) ? (total - 16) : total;
        for (int i = 0; i < searchEnd - 6; i++) {
            if (buf[i] == 's' && memcmp(buf + i, "stream", 6) == 0) {
                if (i >= 3 && memcmp(buf + i - 3, "end", 3) == 0)
                    continue;
                int after = i + 6;
                if (after >= total) continue;
                if (buf[after] == '\r' && after + 1 < total && buf[after + 1] == '\n') after += 2;
                else if (buf[after] == '\n') after += 1;
                else continue;

                int dStart = i - 560;
                if (dStart < 0) dStart = 0;
                const char *dict = (const char *)(buf + dStart);
                int dLen = i - dStart;
                for (int k = dLen - 2; k >= 0; k--) {
                    if (dict[k] == '<' && dict[k + 1] == '<') {
                        dict += k;
                        dLen -= k;
                        break;
                    }
                }

                if (!hasSubstr(dict, dLen, "/Image") || hasSubstr(dict, dLen, "/ImageMask true"))
                    continue;

                int w = parseIntAfterKey(dict, dLen, "/Width");
                int h = parseIntAfterKey(dict, dLen, "/Height");
                if (w < 120 || h < 120)
                    continue;

                KcPdfFilter flt = KC_PDF_FILTER_UNKNOWN;
                if (hasSubstr(dict, dLen, "DCTDecode")) flt = KC_PDF_FILTER_DCT;
                else if (hasSubstr(dict, dLen, "FlateDecode")) flt = KC_PDF_FILTER_FLATE;
                if (flt == KC_PDF_FILTER_UNKNOWN)
                    continue;

                int comps = 3;
                if (hasSubstr(dict, dLen, "DeviceGray")) comps = 1;
                else if (hasSubstr(dict, dLen, "DeviceCMYK")) comps = 4;

                long streamAbs = filePos - carry + after;
                int declaredLen = parseIntAfterKey(dict, dLen, "/Length");
                unsigned int sLen = 0;
                if (declaredLen > 32 && declaredLen < 4 * 1024 * 1024) {
                    sLen = (unsigned int)declaredLen;
                } else {
                    long curPos = ftell(f);
                    long endPos = findEndstream(f, streamAbs, 2 * 1024 * 1024);
                    fseek(f, curPos, SEEK_SET);
                    if (endPos > streamAbs)
                        sLen = (unsigned int)(endPos - streamAbs);
                }

                if (sLen > 32) {
                    KcPdfPageInfo *pg = &pdf->pages[pdf->pageCount++];
                    pg->streamOffset = streamAbs;
                    pg->streamLen = sLen;
                    pg->width = w;
                    pg->height = h;
                    pg->components = comps;
                    pg->filter = flt;
                    if (pdf->pageCount >= KC_PDF_MAX_PAGES)
                        break;
                }
            }
        }

        if (nread < (size_t)CHUNK)
            break;
        filePos += (long)nread;
        carry = OVERLAP;
        memmove(buf, buf + total - OVERLAP, OVERLAP);
    }

    free(buf);
    fclose(f);

    if (pdf->pageCount == 0) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "PDF sem paginas JPEG/Flate suportadas");
        return 0;
    }
    snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%d paginas", pdf->pageCount);
    return 1;
}

typedef struct {
    struct jpeg_error_mgr pub;
    jmp_buf setjmp_buf;
} KcJpegErr;

static void kcJpegErrorExit(j_common_ptr cinfo)
{
    KcJpegErr *err = (KcJpegErr *)cinfo->err;
    longjmp(err->setjmp_buf, 1);
}

static int decodeJpegToCt16(const unsigned char *data, unsigned int len,
                            u16 *dst16, int *outOrigW, int *outOrigH)
{
    struct jpeg_decompress_struct cinfo;
    KcJpegErr jerr;
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = kcJpegErrorExit;
    if (setjmp(jerr.setjmp_buf)) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, (unsigned char *)data, len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }

    *outOrigW = (int)cinfo.image_width;
    *outOrigH = (int)cinfo.image_height;

    int maxDim = (int)(cinfo.image_width > cinfo.image_height ? cinfo.image_width : cinfo.image_height);
    cinfo.scale_num = 1;
    if (maxDim >= 2400) cinfo.scale_denom = 4;
    else if (maxDim >= 1100) cinfo.scale_denom = 2;
    else cinfo.scale_denom = 1;

    if (cinfo.jpeg_color_space != JCS_CMYK && cinfo.jpeg_color_space != JCS_YCCK)
        cinfo.out_color_space = JCS_RGB;

    jpeg_start_decompress(&cinfo);
    int decW = (int)cinfo.output_width;
    int decH = (int)cinfo.output_height;
    int comps = (int)cinfo.output_components;

    unsigned char *rowBuf = (unsigned char *)malloc((size_t)decW * (size_t)comps);
    if (!rowBuf) {
        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        return 0;
    }

    int nextDstY = 0;
    while ((int)cinfo.output_scanline < decH) {
        int curSrcY = (int)cinfo.output_scanline;
        JSAMPROW ptr = rowBuf;
        jpeg_read_scanlines(&cinfo, &ptr, 1);

        while (nextDstY < KC_PDF_TEX_H) {
            int wantSrcY = (nextDstY * decH) / KC_PDF_TEX_H;
            if (wantSrcY > curSrcY)
                break;
            u16 *outRow = dst16 + (size_t)nextDstY * KC_PDF_TEX_W;
            for (int x = 0; x < KC_PDF_TEX_W; x++) {
                int sx = (x * decW) / KC_PDF_TEX_W;
                const unsigned char *p = rowBuf + (size_t)sx * (size_t)comps;
                u8 r, g, b;
                if (comps == 1) {
                    r = g = b = p[0];
                } else if (comps == 4) {
                    u32 k = p[3];
                    r = (u8)((p[0] * k) / 255);
                    g = (u8)((p[1] * k) / 255);
                    b = (u8)((p[2] * k) / 255);
                } else {
                    r = p[0]; g = p[1]; b = p[2];
                }
                outRow[x] = kcRgbToCt16(r, g, b);
            }
            nextDstY++;
        }
    }

    free(rowBuf);
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    return 1;
}

static int decodeFlateToCt16(const unsigned char *data, unsigned int len,
                             const KcPdfPageInfo *pg, u16 *dst16)
{
    int w = pg->width, h = pg->height;
    int comps = (pg->components == 1 || pg->components == 4) ? pg->components : 3;
    unsigned long rawSize = (unsigned long)w * (unsigned long)h * (unsigned long)comps;
    if (rawSize == 0 || rawSize > 8 * 1024 * 1024)
        return 0;

    unsigned char *raw = (unsigned char *)malloc(rawSize);
    if (!raw) return 0;

    unsigned long destLen = rawSize;
    if (uncompress(raw, &destLen, data, len) != Z_OK) {
        free(raw);
        return 0;
    }

    for (int y = 0; y < KC_PDF_TEX_H; y++) {
        int sy = (y * h) / KC_PDF_TEX_H;
        const unsigned char *row = raw + (size_t)sy * (size_t)w * (size_t)comps;
        u16 *outRow = dst16 + (size_t)y * KC_PDF_TEX_W;
        for (int x = 0; x < KC_PDF_TEX_W; x++) {
            int sx = (x * w) / KC_PDF_TEX_W;
            const unsigned char *p = row + (size_t)sx * (size_t)comps;
            u8 r = p[0];
            u8 g = (comps >= 3) ? p[1] : p[0];
            u8 b = (comps >= 3) ? p[2] : p[0];
            outRow[x] = kcRgbToCt16(r, g, b);
        }
    }
    free(raw);
    return 1;
}

int kcPdfLoadPage(KcPdfManual *pdf, int pageIdx)
{
    if (!pdf || pdf->pageCount <= 0)
        return 0;
    if (pageIdx < 0) pageIdx = 0;
    if (pageIdx >= pdf->pageCount) pageIdx = pdf->pageCount - 1;
    pdf->currentPage = pageIdx;

    const KcPdfPageInfo *pg = &pdf->pages[pageIdx];
    FILE *f = fopen(pdf->path, "rb");
    if (!f) return 0;

    unsigned char *streamBuf = (unsigned char *)malloc(pg->streamLen);
    if (!streamBuf) { fclose(f); return 0; }
    if (fseek(f, pg->streamOffset, SEEK_SET) != 0 ||
        fread(streamBuf, 1, pg->streamLen, f) != pg->streamLen) {
        free(streamBuf);
        fclose(f);
        return 0;
    }
    fclose(f);

    u16 *dst16 = (u16 *)pdf->pageTex.Mem;
    if (!dst16) {
        dst16 = (u16 *)memalign(128, (size_t)KC_PDF_TEX_W * (size_t)KC_PDF_TEX_H * sizeof(u16));
        if (!dst16) { free(streamBuf); return 0; }
    }

    int origW = pg->width, origH = pg->height;
    int ok = 0;
    if (pg->filter == KC_PDF_FILTER_DCT)
        ok = decodeJpegToCt16(streamBuf, pg->streamLen, dst16, &origW, &origH);
    else if (pg->filter == KC_PDF_FILTER_FLATE)
        ok = decodeFlateToCt16(streamBuf, pg->streamLen, pg, dst16);
    free(streamBuf);

    if (!ok) {
        if (!pdf->pageTex.Mem) free(dst16);
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "Erro ao decodificar pagina %d", pageIdx + 1);
        return 0;
    }

    pdf->pageTex.Width = KC_PDF_TEX_W;
    pdf->pageTex.Height = KC_PDF_TEX_H;
    pdf->pageTex.PSM = GS_PSM_CT16;
    pdf->pageTex.Filter = GS_FILTER_LINEAR;
    pdf->pageTex.Delayed = 1;
    pdf->pageTex.Mem = (u32 *)dst16;
    rmInvalidateTexture(&pdf->pageTex);
    pdf->origW = origW;
    pdf->origH = origH;
    pdf->pageLoaded = 1;
    snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "Pag %d / %d", pageIdx + 1, pdf->pageCount);
    return 1;
}

void kcPdfClose(KcPdfManual *pdf)
{
    if (!pdf) return;
    if (pdf->pageTex.Mem) {
        rmUnloadTexture(&pdf->pageTex);
        free(pdf->pageTex.Mem);
        pdf->pageTex.Mem = NULL;
    }
    memset(pdf, 0, sizeof(*pdf));
}
