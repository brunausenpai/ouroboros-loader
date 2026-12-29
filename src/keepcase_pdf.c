#include "include/opl.h"
#include "include/lang.h"
#include "include/renderman.h"
#include "include/keepcase_pdf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <setjmp.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <jpeglib.h>
#include <zlib.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>

#define KC_PDF_TEX_W 512
#define KC_PDF_TEX_H 512

static int kcPdfIsSmb(const char *path)
{
    return (path && strncmp(path, "smb", 3) == 0);
}

static int kcPdfFdOpen(const char *path, int isSmb)
{
    if (isSmb) {
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd < 0) {
            const char *colon = strchr(path, ':');
            if (colon && colon[1] != '\\' && colon[1] != '/') {
                char alt[256];
                snprintf(alt, sizeof(alt), "%.*s\\%s", (int)(colon - path + 1), path, colon + 1);
                fd = fileXioOpen(alt, O_RDONLY, 0);
            }
        }
        return fd;
    }
    return open(path, O_RDONLY, 0);
}

static long kcPdfFdSeek(int fd, long off, int whence, int isSmb)
{
    return isSmb ? (long)fileXioLseek(fd, (int)off, whence) : (long)lseek(fd, off, whence);
}

static int kcPdfFdRead(int fd, void *buf, int len, int isSmb)
{
    return isSmb ? fileXioRead(fd, buf, len) : (int)read(fd, buf, (size_t)len);
}

static void kcPdfFdClose(int fd, int isSmb)
{
    if (fd >= 0) {
        if (isSmb) fileXioClose(fd);
        else close(fd);
    }
}

static int pdfIsPt(void)
{
    const char *l = lngGetValue();
    return (l && (strstr(l, "Portug") || strstr(l, "portug") || strstr(l, "PT")));
}

/* Ordered Bayer 2x2 dithering eliminates 16-bit CT16 color banding at zero extra VRAM cost */
static inline u16 kcRgbToCt16Dither(u8 r, u8 g, u8 b, int x, int y)
{
    static const u8 bayer2x2[2][2] = {{0, 4}, {6, 2}};
    int d = bayer2x2[y & 1][x & 1];
    int dr = (int)r + d;
    int dg = (int)g + d;
    int db = (int)b + d;
    if (dr > 255) dr = 255;
    if (dg > 255) dg = 255;
    if (db > 255) db = 255;
    return (u16)(((dr >> 3) & 0x1F) | (((dg >> 3) & 0x1F) << 5) | (((db >> 3) & 0x1F) << 10) | 0x8000);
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

static long findEndstreamFd(int fd, long startOffset, long maxScan, int isSmb)
{
    if (kcPdfFdSeek(fd, startOffset, SEEK_SET, isSmb) < 0)
        return -1;
    unsigned char buf[8192];
    long scanned = 0;
    const char *tag = "endstream";
    int match = 0;
    while (scanned < maxScan) {
        int n = kcPdfFdRead(fd, buf, sizeof(buf), isSmb);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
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
    int pt = pdfIsPt();
    memset(pdf, 0, sizeof(*pdf));
    pdf->zoom = 1.0f;
    pdf->targetZoom = 1.0f;

    if (!path || !path[0]) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Manual PDF não encontrado em ART/" : "PDF manual not found in ART/");
        return 0;
    }

    int isSmb = kcPdfIsSmb(path);
    int fd = kcPdfFdOpen(path, isSmb);
    if (fd < 0) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Falha ao abrir _MANUAL.pdf" : "Failed to open _MANUAL.pdf");
        return 0;
    }

    strncpy(pdf->path, path, sizeof(pdf->path) - 1);

    const int CHUNK = 65536;
    const int OVERLAP = 640;
    unsigned char *buf = (unsigned char *)malloc(CHUNK + OVERLAP + 1);
    if (!buf) {
        kcPdfFdClose(fd, isSmb);
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Memória insuficiente para abrir o PDF" : "Insufficient memory for PDF");
        return 0;
    }

    long filePos = 0;
    int carry = 0;
    while (pdf->pageCount < KC_PDF_MAX_PAGES) {
        int nread = 0;
        while (nread < CHUNK) {
            int r = kcPdfFdRead(fd, buf + carry + nread, CHUNK - nread, isSmb);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            nread += r;
        }
        int total = carry + nread;
        if (total <= 16)
            break;

        int startScan = (carry > 16) ? (carry - 16) : 0;
        int searchEnd = (nread == CHUNK) ? (total - 16) : total;
        for (int i = startScan; i < searchEnd - 6; i++) {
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
                    long curPos = kcPdfFdSeek(fd, 0, SEEK_CUR, isSmb);
                    long endPos = findEndstreamFd(fd, streamAbs, 2 * 1024 * 1024, isSmb);
                    kcPdfFdSeek(fd, curPos, SEEK_SET, isSmb);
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

        if (nread < CHUNK)
            break;
        filePos += (long)nread;
        carry = OVERLAP;
        memmove(buf, buf + total - OVERLAP, OVERLAP);
    }

    free(buf);
    kcPdfFdClose(fd, isSmb);

    if (pdf->pageCount == 0) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "PDF sem páginas compatíveis (use o Ouroboros Manager)" : "Unsupported PDF format (convert with Ouroboros Manager)");
        return 0;
    }
    snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), pt ? "%d páginas" : "%d pages", pdf->pageCount);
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
    cinfo.dct_method = JDCT_IFAST;
    cinfo.do_fancy_upsampling = FALSE;
    cinfo.do_block_smoothing = FALSE;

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
                outRow[x] = kcRgbToCt16Dither(r, g, b, x, nextDstY);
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
            outRow[x] = kcRgbToCt16Dither(r, g, b, x, y);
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

    int pt = pdfIsPt();
    const KcPdfPageInfo *pg = &pdf->pages[pageIdx];
    int isSmb = kcPdfIsSmb(pdf->path);

    int fd = kcPdfFdOpen(pdf->path, isSmb);
    if (fd < 0) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Falha ao ler página do PDF" : "Failed to read PDF page");
        return 0;
    }

    unsigned char *streamBuf = (unsigned char *)malloc(pg->streamLen);
    if (!streamBuf) {
        kcPdfFdClose(fd, isSmb);
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Memória insuficiente para página" : "Insufficient memory for page");
        return 0;
    }

    int readOk = 1;
    if (kcPdfFdSeek(fd, pg->streamOffset, SEEK_SET, isSmb) < 0) {
        readOk = 0;
    } else {
        unsigned int gotTotal = 0;
        while (gotTotal < pg->streamLen) {
            int want = (int)(pg->streamLen - gotTotal);
            if (want > 32768) want = 32768;
            int got = kcPdfFdRead(fd, streamBuf + gotTotal, want, isSmb);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) { readOk = 0; break; }
            gotTotal += (unsigned int)got;
        }
    }
    kcPdfFdClose(fd, isSmb);

    if (!readOk) {
        free(streamBuf);
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                 pt ? "Erro de leitura na página" : "Page read error");
        return 0;
    }

    /* Single clean reusable 512x512 CT16 buffer (512 KB total) — avoids 1.5 MB RAM pressure & pointer swaps */
    u16 *pixels = (u16 *)pdf->pageTex.Mem;
    if (!pixels) {
        pixels = (u16 *)memalign(128, (size_t)KC_PDF_TEX_W * (size_t)KC_PDF_TEX_H * sizeof(u16));
        if (!pixels) {
            free(streamBuf);
            snprintf(pdf->statusMsg, sizeof(pdf->statusMsg), "%s",
                     pt ? "Sem memória de textura" : "Out of texture memory");
            return 0;
        }
        memset(&pdf->pageTex, 0, sizeof(pdf->pageTex));
        pdf->pageTex.Width = KC_PDF_TEX_W;
        pdf->pageTex.Height = KC_PDF_TEX_H;
        pdf->pageTex.PSM = GS_PSM_CT16;
        pdf->pageTex.Filter = GS_FILTER_LINEAR;
        pdf->pageTex.Delayed = 1;
        pdf->pageTex.Mem = (u32 *)pixels;
    }

    int origW = pg->width, origH = pg->height;
    int ok = 0;
    if (pg->filter == KC_PDF_FILTER_DCT)
        ok = decodeJpegToCt16(streamBuf, pg->streamLen, pixels, &origW, &origH);
    else if (pg->filter == KC_PDF_FILTER_FLATE)
        ok = decodeFlateToCt16(streamBuf, pg->streamLen, pg, pixels);
    free(streamBuf);

    if (!ok) {
        snprintf(pdf->statusMsg, sizeof(pdf->statusMsg),
                 pt ? "Erro ao decodificar página %d" : "Failed to decode page %d", pageIdx + 1);
        return 0;
    }

    pdf->currentPage = pageIdx;
    rmInvalidateTexture(&pdf->pageTex);
    pdf->origW = origW;
    pdf->origH = origH;
    pdf->pageLoaded = 1;
    snprintf(pdf->statusMsg, sizeof(pdf->statusMsg),
             pt ? "Pág %d / %d" : "Page %d / %d", pageIdx + 1, pdf->pageCount);
    return 1;
}

void kcPdfClose(KcPdfManual *pdf)
{
    if (!pdf) return;
    if (pdf->pageTex.Vram || pdf->pageTex.Mem) {
        rmUnloadTexture(&pdf->pageTex);
    }
    if (pdf->pageTex.Mem) {
        free(pdf->pageTex.Mem);
        pdf->pageTex.Mem = NULL;
    }
    memset(pdf, 0, sizeof(*pdf));
}
