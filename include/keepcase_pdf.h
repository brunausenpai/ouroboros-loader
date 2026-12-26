#ifndef KEEPCASE_PDF_H
#define KEEPCASE_PDF_H

#include <gsKit.h>

#define KC_PDF_MAX_PAGES 128

typedef enum {
    KC_PDF_FILTER_UNKNOWN = 0,
    KC_PDF_FILTER_DCT,
    KC_PDF_FILTER_FLATE
} KcPdfFilter;

typedef struct {
    long streamOffset;
    unsigned int streamLen;
    int width;
    int height;
    int components;
    KcPdfFilter filter;
} KcPdfPageInfo;

typedef struct {
    char path[256];
    KcPdfPageInfo pages[KC_PDF_MAX_PAGES];
    int pageCount;
    int currentPage;
    float zoom;
    float targetZoom;
    float panX;
    float panY;
    GSTEXTURE pageTex;
    int pageLoaded;
    int origW;
    int origH;
    char statusMsg[96];
} KcPdfManual;

int  kcPdfOpen(KcPdfManual *pdf, const char *path);
int  kcPdfLoadPage(KcPdfManual *pdf, int pageIdx);
void kcPdfClose(KcPdfManual *pdf);

#endif
