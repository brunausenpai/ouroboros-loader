#include "include/opl.h"
#include "include/texcache.h"
#include "include/textures.h"
#include "include/ioman.h"
#include "include/gui.h"
#include "include/util.h"
#include "include/renderman.h"
#include <errno.h>
#include <stdint.h>
#include <time.h>
#ifdef PADEMU
#include "include/launcher_xbox.h"
#ifdef ULTIMATE2C
#include "include/ultimate2c.h"
#endif
#endif

typedef struct {
    char path[256];
    int result, error, width, height, psm, uid, stage, expected, received;
    unsigned queueMs, loadMs;
} art_diagnostic_t;
static art_diagnostic_t artDiagnostics[64];
static unsigned int artDiagnosticCount;

void cacheSaveDiagnostics(void)
{
    char path[64];
    FILE *f = NULL;
    int device;
    for (device = 0; device < 5 && !f; device++) {
        snprintf(path, sizeof(path), "mass%d:/OPL_ART_DIAG.TXT", device);
        f = fopen(path, "w");
    }
    if (!f) return;
    fprintf(f, "Ouroboros DEV29 hardware ART trace; last 64 completed loads\nStages: 1=probe, 2=open, 3=size/allocation, 4=read, 5=PNG, 6=success\nqueue_ms=worker wait; load_ms=read plus decode\n");
#ifdef PADEMU
    char xboxText[384];
    launcherXboxDiagnosticText(xboxText, sizeof(xboxText));
    fprintf(f, "%sCurrent/global PADEMU enabled=%d settings=%08x (per-game may override)\n",
            xboxText, gEnablePadEmu, (unsigned int)gPadEmuSettings);
#ifdef ULTIMATE2C
    ultimate2cDiagnosticText(xboxText, sizeof(xboxText));
    fprintf(f, "%s", xboxText);
#endif
#endif
    unsigned int start = artDiagnosticCount > 64 ? artDiagnosticCount - 64 : 0;
    for (unsigned int i = start; i < artDiagnosticCount; i++) {
        art_diagnostic_t *r = &artDiagnostics[i % 64];
        fprintf(f, "%s | result=%d errno=%d size=%dx%d psm=%d uid=%d stage=%d bytes=%d/%d queue_ms=%u load_ms=%u\n",
                r->path, r->result, r->error, r->width, r->height, r->psm, r->uid, r->stage, r->received, r->expected, r->queueMs, r->loadMs);
    }
    fclose(f);
}

typedef struct
{
    image_cache_t *cache;
    cache_entry_t *entry;
    item_list_t *list;
    // only for comparison if the deferred action is still valid
    int cacheUID;
    char *value;
    clock_t queuedAt;
} load_image_request_t;

// Io handled action...
static void cacheLoadImage(void *data)
{
    load_image_request_t *req = data;

    // Safeguards...
    if (!req)
        return;
    if(!req->entry || !req->cache){free(req);return;}

    item_list_t *handler = req->list;
    if (!handler) {
        if(req->entry->qr==req){req->entry->qr=NULL;req->entry->lastUsed=-1;}
        free(req);
        return;
    }

    // the cache entry was already reused!
    if (req->cacheUID != req->entry->UID) {
        free(req);
        return;
    }

    /* A queued modern-UI image that is no longer visible must not delay the
     * newly selected game's art. An already running decode is never freed.
     */
    if ((req->cache->userId == -21 || req->cache->userId == -22) &&
        guiFrameId - req->entry->demandedFrame > 2) {
        req->entry->qr = NULL;
        req->entry->UID = 0;
        req->entry->lastUsed = -1;
        free(req);
        return;
    }

    // seems okay. we can proceed
    GSTEXTURE *texture = &req->entry->texture;
    texFree(texture);

    clock_t startedAt = clock();
    errno = 0;
    int result = handler->itemGetImage(handler, req->cache->prefix, req->cache->isPrefixRelative, req->value, req->cache->suffix, texture, req->cache->userId == -22 ? GS_PSM_CT32 : GS_PSM_CT24);
    int error = errno;
    clock_t finishedAt = clock();
    art_diagnostic_t *trace = &artDiagnostics[artDiagnosticCount++ % 64];
    const char *prefix = req->cache->isPrefixRelative && handler->itemGetPrefix ? handler->itemGetPrefix(handler) : "";
    snprintf(trace->path, sizeof(trace->path), "%s%s/%s_%s.png", prefix,
             req->cache->prefix ? req->cache->prefix : "", req->value, req->cache->suffix);
    trace->result = result;trace->error = error;
    trace->queueMs = (unsigned)((double)(startedAt-req->queuedAt)*1000/CLOCKS_PER_SEC);
    trace->loadMs = (unsigned)((double)(finishedAt-startedAt)*1000/CLOCKS_PER_SEC);
    texGetReadDiagnostics(&trace->stage, &trace->expected, &trace->received);
    trace->width = texture->Width;trace->height = texture->Height;trace->psm = texture->PSM;trace->uid = req->cacheUID;
    if (result == ERR_NO_MEM) {
        /* Transient RAM shortage must NEVER permanently blacklist valid art (-2)! */
        req->entry->UID = 0;
        req->entry->lastUsed = -1;
    } else if (result < 0 || !texture->Mem)
        req->entry->lastUsed = 0;
    else
        /* Zero means failed, including when fast USB completes on frame zero. */
        req->entry->lastUsed = guiFrameId > 0 ? guiFrameId : 1;

    req->entry->qr = NULL;

    free(req);
}

void cacheInit()
{
    ioRegisterHandler(IO_CACHE_LOAD_ART, &cacheLoadImage);
}

void cacheEnd()
{
    // nothing to do... others have to destroy the cache via cacheDestroyCache
}

static void cacheClearItem(cache_entry_t *item, int freeTxt)
{
    if (freeTxt && item->texture.Mem) {
        rmUnloadTexture(&item->texture);
        free(item->texture.Mem);
        if (item->texture.Clut)
            free(item->texture.Clut);
    }

    memset(item, 0, sizeof(cache_entry_t));
    item->texture.Mem = NULL;
    item->texture.Vram = 0;
    item->texture.Clut = NULL;
    item->texture.VramClut = 0;
    item->texture.ClutStorageMode = GS_CLUT_STORAGE_CSM1; // Default
    item->qr = NULL;
    item->lastUsed = -1;
    item->UID = 0;
}

image_cache_t *cacheInitCache(int userId, const char *prefix, int isPrefixRelative, const char *suffix, int count)
{
    if(!suffix || count<=0 || (size_t)count>SIZE_MAX/sizeof(cache_entry_t))return NULL;
    image_cache_t *cache = (image_cache_t *)calloc(1,sizeof(image_cache_t));
    if(!cache)return NULL;
    cache->userId = userId;
    cache->count = count;
    cache->prefix = NULL;
    int length;
    if (prefix) {
        length = strlen(prefix) + 1;
        cache->prefix = (char *)malloc(length * sizeof(char));
        if(!cache->prefix)goto allocation_failed;
        memcpy(cache->prefix, prefix, length);
    }
    cache->isPrefixRelative = isPrefixRelative;
    length = strlen(suffix) + 1;
    cache->suffix = (char *)malloc(length * sizeof(char));
    if(!cache->suffix)goto allocation_failed;
    memcpy(cache->suffix, suffix, length);
    cache->nextUID = 1;
    cache->content = (cache_entry_t *)malloc(count * sizeof(cache_entry_t));
    if(!cache->content)goto allocation_failed;

    int i;
    for (i = 0; i < count; ++i)
        cacheClearItem(&cache->content[i], 0);

    return cache;
allocation_failed:
    free(cache->content);free(cache->suffix);free(cache->prefix);free(cache);
    return NULL;
}

void cacheDestroyCache(image_cache_t *cache)
{
    if(!cache)return;
    int i;
    for (i = 0; i < cache->count; ++i) {
        cacheClearItem(&cache->content[i], 1);
    }

    free(cache->prefix);
    free(cache->suffix);
    free(cache->content);
    free(cache);
}

GSTEXTURE *cacheGetTexture(image_cache_t *cache, item_list_t *list, int *cacheId, int *UID, char *value)
{
    if(!cache || !cache->content || cache->count<=0 || !list || !cacheId || !UID || !value)return NULL;
    if(*cacheId < -2 || *cacheId>=cache->count)*cacheId=-1;
    if (*cacheId == -2) {
        return NULL;
    } else if (*cacheId != -1) {
        cache_entry_t *entry = &cache->content[*cacheId];
        if (entry->UID == *UID) {
            entry->demandedFrame = guiFrameId;
            if (entry->qr)
                return NULL;
            else if (entry->lastUsed == 0) {
                *cacheId = -2;
                return NULL;
            } else {
                entry->lastUsed = guiFrameId > 0 ? guiFrameId : 1;
                return &entry->texture;
            }
        }

        *cacheId = -1;
    }

    // under the cache pre-delay (to avoid filling cache while moving around)
    if (cache->userId != -21 && cache->userId != -22 && guiInactiveFrames < list->delay)
        return NULL;

    cache_entry_t *currEntry, *oldestEntry = NULL;
    int i, rtime = guiFrameId;

    for (i = 0; i < cache->count; i++) {
        currEntry = &cache->content[i];
        if ((!currEntry->qr) && (currEntry->lastUsed < rtime)) {
            oldestEntry = currEntry;
            rtime = currEntry->lastUsed;
            *cacheId = i;
        }
    }

    if (oldestEntry) {
        load_image_request_t *req = malloc(sizeof(load_image_request_t) + strlen(value) + 1);
        if(!req){*cacheId=-1;return NULL;}
        req->cache = cache;
        req->entry = oldestEntry;
        req->list = list;
        req->value = (char *)req + sizeof(load_image_request_t);
        strcpy(req->value, value);
        req->cacheUID = cache->nextUID;
        req->queuedAt = clock();

        cacheClearItem(oldestEntry, 1);
        oldestEntry->qr = req;
        oldestEntry->UID = cache->nextUID;
        oldestEntry->demandedFrame = guiFrameId;

        *UID = cache->nextUID++;

        if (ioPutRequest(IO_CACHE_LOAD_ART, req) != IO_OK) {
            oldestEntry->qr = NULL;
            oldestEntry->UID = 0;
            oldestEntry->lastUsed = -1;
            *cacheId = -1;
            free(req);
        }
    }

    return NULL;
}
