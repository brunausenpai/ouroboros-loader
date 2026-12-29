#include "include/opl.h"
#include "include/lang.h"
#include "include/util.h"
#include "include/iosupport.h"
#include "include/system.h"
#include "include/supportbase.h"
#include "include/ioman.h"
#include "modules/iopcore/common/cdvd_config.h"
#include "include/cheatman.h"
#include "include/pggsm.h"
#include "include/cheatman.h"
#include "include/ps2cnf.h"
#include "include/gui.h"
#include "include/guigame.h"
#include "include/usb_players.h"

#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h> // fileXioMount("iso:", ***), fileXioUmount("iso:")
#include <io_common.h>   // FIO_MT_RDONLY
#include <ps2sdkapi.h>   // lseek64

#include "../modules/isofs/zso.h"
#include "../modules/isofs/lz4.h"

/// internal linked list used to populate the list from directory listing
struct game_list_t
{
    base_game_info_t gameinfo;
    struct game_list_t *next;
};

struct game_cache_list
{
    unsigned int count;
    base_game_info_t *games;
};

int sbIsSameSize(const char *prefix, int prevSize)
{
    int size = -1;
    char path[256];
    snprintf(path, sizeof(path), "%sul.cfg", prefix);

    int fd = openFile(path, O_RDONLY);
    if (fd >= 0) {
        size = getFileSize(fd);
        close(fd);
    }

    return size == prevSize;
}

int sbCreateSemaphore(void)
{
    ee_sema_t sema;

    sema.option = sema.attr = 0;
    sema.init_count = 1;
    sema.max_count = 1;
    return CreateSema(&sema);
}

// 0 = Not ISO disc image, GAME_FORMAT_OLD_ISO = legacy ISO disc image (filename follows old naming requirement), GAME_FORMAT_ISO = plain ISO image.
int isValidIsoName(char *name, int *pNameLen)
{
    // Old ISO image naming format: SCUS_XXX.XX.ABCDEFGHIJKLMNOP.iso

    // Minimum is 17 char, GameID (11) + "." (1) + filename (1 min.) + ".iso" (4)
    int size = strlen(name);
    if (size < 5)
        return 0;
    if (strcasecmp(&name[size - 4], ".iso") == 0 || strcasecmp(&name[size - 4], ".zso") == 0) {
        if ((size >= 17) && (name[4] == '_') && (name[8] == '.') && (name[11] == '.')) {
            *pNameLen = size - 16;
            return GAME_FORMAT_OLD_ISO;
        } else if (size >= 5) {
            *pNameLen = size - 4;
            return GAME_FORMAT_ISO;
        }
    }

    return 0;
}

/* Direct ISO9660 SYSTEM.CNF parser via fileXioOpen/Read (zero isofs.irx mount needed!).
 * Works reliably over smb0: where fileXioMount("iso:") or fopen("iso:/SYSTEM.CNF;1") can fail. */
static int sbParseBoot2Buffer(const char *cnf, int len, char *startup, int maxLen)
{
    const char *p = cnf;
    const char *end = cnf + len;
    while (p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            p++;
        if (p + 5 <= end && strncasecmp(p, "BOOT2", 5) == 0) {
            p += 5;
            while (p < end && (*p == ' ' || *p == '\t'))
                p++;
            if (p < end && *p == '=') {
                p++;
                while (p < end && (*p == ' ' || *p == '\t'))
                    p++;
                /* Skip device prefix like cdrom0:\ */
                const char *colon = p;
                while (colon < end && *colon != ':' && *colon != '\r' && *colon != '\n')
                    colon++;
                if (colon < end && *colon == ':') {
                    p = colon + 1;
                    while (p < end && (*p == '\\' || *p == '/'))
                        p++;
                }
                int n = 0;
                while (p < end && *p != ';' && *p != '\r' && *p != '\n' && *p != ' ' && *p != '\t' && n < maxLen) {
                    startup[n++] = *p++;
                }
                startup[n] = '\0';
                return (n > 0) ? 0 : -1;
            }
        }
        while (p < end && *p != '\n')
            p++;
    }
    return -1;
}

static int sbOpenIsoDirect(const char *isoPath, int isSmb)
{
    int fd = fileXioOpen(isoPath, FIO_O_RDONLY, 0);
    if (fd >= 0 || !isSmb)
        return fd;

    const char *colon = strchr(isoPath, ':');
    if (colon) {
        char alt[256];
        if (colon[1] == '\\')
            snprintf(alt, sizeof(alt), "%.*s%s", (int)(colon - isoPath + 1), isoPath, colon + 2);
        else
            snprintf(alt, sizeof(alt), "%.*s\\%s", (int)(colon - isoPath + 1), isoPath, colon + 1);
        fd = fileXioOpen(alt, FIO_O_RDONLY, 0);
        if (fd >= 0)
            return fd;

        /* Also try forward slashes */
        snprintf(alt, sizeof(alt), "%s", isoPath);
        for (char *c = alt; *c; c++)
            if (*c == '\\')
                *c = '/';
        fd = fileXioOpen(alt, FIO_O_RDONLY, 0);
    }
    return fd;
}

/* Safe seek helper: uses proven 32-bit fileXioLseek for offsets < 2 GB (100% smbman compatible),
 * falling back to fileXioLseek64 only for offsets >= 2 GB. */
static int sbSeekDirect(int fd, s64 off)
{
    if (off >= 0 && off <= 0x7FFFFFFFLL)
        return (fileXioLseek(fd, (int)off, FIO_SEEK_SET) == (int)off) ? 0 : -1;
    return (fileXioLseek64(fd, off, FIO_SEEK_SET) == off) ? 0 : -1;
}

/* Read one 2048-byte ISO9660 sector directly via fileXio (supports BOTH raw .ISO and LZ4-compressed .ZSO!) */
static int sbReadSectorDirect(int fd, int isZso, const ZISO_header *hdr, u32 lba, unsigned char *sec, unsigned char *zbuf)
{
    if (!isZso) {
        s64 off = (s64)lba * 2048;
        if (sbSeekDirect(fd, off) != 0)
            return -1;
        return (fileXioRead(fd, sec, 2048) == 2048) ? 0 : -1;
    }

    u32 idxOff = sizeof(ZISO_header) + lba * 4;
    u32 idx[2];
    if (sbSeekDirect(fd, (s64)idxOff) != 0)
        return -1;
    if (fileXioRead(fd, idx, sizeof(idx)) != (int)sizeof(idx))
        return -1;

    int isRaw = (idx[0] & 0x80000000u) != 0;
    u32 blkStart = idx[0] & 0x7FFFFFFFu;
    u32 blkEnd = idx[1] & 0x7FFFFFFFu;
    if (blkEnd <= blkStart)
        return -1;

    s64 rawOff = (s64)blkStart << hdr->align;
    u32 rawLen = (blkEnd - blkStart) << hdr->align;
    if (rawLen > 4096)
        rawLen = 4096;

    if (sbSeekDirect(fd, rawOff) != 0)
        return -1;
    if (fileXioRead(fd, zbuf, (int)rawLen) != (int)rawLen)
        return -1;

    if (isRaw) {
        memcpy(sec, zbuf, rawLen < 2048 ? rawLen : 2048);
        if (rawLen < 2048)
            memset(sec + rawLen, 0, 2048 - rawLen);
    } else {
        LZ4_decompress_fast((const char *)zbuf, (char *)sec, 2048);
    }
    return 0;
}

static int sbProbeIsoStartupDirect(const char *isoPath, int isSmb, char *startup, int maxLen)
{
    int fd = sbOpenIsoDirect(isoPath, isSmb);
    if (fd < 0)
        return -1;

    unsigned char *sec = (unsigned char *)malloc(2048);
    unsigned char *zbuf = (unsigned char *)malloc(4096);
    if (!sec || !zbuf) {
        free(sec);
        free(zbuf);
        fileXioClose(fd);
        return -1;
    }

    /* Auto-detect LZ4-compressed .ZSO vs raw .ISO */
    ZISO_header zhdr;
    int isZso = 0;
    memset(&zhdr, 0, sizeof(zhdr));
    if (fileXioRead(fd, &zhdr, sizeof(zhdr)) == (int)sizeof(zhdr) && zhdr.magic == ZSO_MAGIC)
        isZso = 1;

    int ret = -1;
    /* Read Primary Volume Descriptor at sector 16 */
    if (sbReadSectorDirect(fd, isZso, &zhdr, 16, sec, zbuf) == 0 &&
        sec[0] == 1 && memcmp(sec + 1, "CD001", 5) == 0) {
        u32 rootLBA = (u32)sec[0x9C + 2] | ((u32)sec[0x9C + 3] << 8) |
                      ((u32)sec[0x9C + 4] << 16) | ((u32)sec[0x9C + 5] << 24);
        u32 rootLen = (u32)sec[0x9C + 10] | ((u32)sec[0x9C + 11] << 8) |
                      ((u32)sec[0x9C + 12] << 16) | ((u32)sec[0x9C + 13] << 24);
        if (rootLen > 16384)
            rootLen = 16384;
        u32 numSectors = (rootLen + 2047) / 2048;
        u32 sysLBA = 0, sysSize = 0;

        for (u32 s = 0; s < numSectors && !sysLBA; s++) {
            if (sbReadSectorDirect(fd, isZso, &zhdr, rootLBA + s, sec, zbuf) != 0)
                break;
            int pos = 0;
            while (pos < 2048) {
                int recLen = sec[pos];
                if (recLen == 0)
                    break;
                if (pos + recLen > 2048 || recLen < 34)
                    break;
                int nameLen = sec[pos + 32];
                if (nameLen >= 10 && pos + 33 + nameLen <= 2048 &&
                    strncasecmp((const char *)(sec + pos + 33), "SYSTEM.CNF", 10) == 0) {
                    sysLBA = (u32)sec[pos + 2] | ((u32)sec[pos + 3] << 8) |
                             ((u32)sec[pos + 4] << 16) | ((u32)sec[pos + 5] << 24);
                    sysSize = (u32)sec[pos + 10] | ((u32)sec[pos + 11] << 8) |
                              ((u32)sec[pos + 12] << 16) | ((u32)sec[pos + 13] << 24);
                    break;
                }
                pos += recLen;
            }
        }

        if (sysLBA > 0 && sysSize > 0) {
            if (sysSize > 1023)
                sysSize = 1023;
            if (sbReadSectorDirect(fd, isZso, &zhdr, sysLBA, sec, zbuf) == 0) {
                sec[sysSize] = '\0';
                ret = sbParseBoot2Buffer((const char *)sec, (int)sysSize, startup, maxLen);
            }
        }
    }

    free(sec);
    free(zbuf);
    fileXioClose(fd);
    return ret;
}

static int GetStartupExecName(const char *path, char *filename, int maxlength)
{
    char ps2disc_boot[CNF_PATH_LEN_MAX] = "";
    const char *key;
    int ret;

    if ((ret = ps2cnfGetBootFile(path, ps2disc_boot)) == 0) {
        int length = 0;
        const char *start;

        /* Skip the device name part of the path ("cdrom0:\"). */
        key = ps2disc_boot;

        for (; *key != ':'; key++) {
            if (*key == '\0') {
                LOG("GetStartupExecName: missing ':' (%s).\n", ps2disc_boot);
                return -1;
            }
        }

        ++key;
        while (*key == '\\') {
            key++;
        }

        start = key;

        while ((*key != ';') && (*key != '\0')) {
            length++;
            key++;
        }

        if (length > maxlength) {
            length = maxlength;
        }

        if (length == 0) {
            LOG("GetStartupExecName: serial len 0 ':' (%s).\n", ps2disc_boot);
            return -1;
        }

        strncpy(filename, start, length);
        filename[length] = '\0';
        LOG("GetStartupExecName: serial len %d %s \n", length, filename);

        return 0;
    } else {
        LOG("GetStartupExecName: Could not get BOOT2 parameter.\n");
        return ret;
    }
}

static void freeISOGameListCache(struct game_cache_list *cache);

static void sbBuildSmbFallbackCachePath(const char *path, char *out, size_t outSz)
{
    size_t len = path ? strlen(path) : 0;
    int isCd = (len >= 2 && (strcasecmp(path + len - 2, "CD") == 0));
    snprintf(out, outSz, "mc0:/OPL/%s", isCd ? "smb_cd.bin" : "smb_dvd.bin");
}

static int sbReadCacheRaw(const char *filename, int useFileXio, struct game_cache_list *cache)
{
    base_game_info_t *games;
    int size = -1, count = 0;

    if (useFileXio) {
        int fd = fileXioOpen(filename, O_RDONLY, 0);
        if (fd < 0)
            return ENOENT;
        size = fileXioLseek(fd, 0, SEEK_END);
        fileXioLseek(fd, 0, SEEK_SET);
        count = (size > 0 && (size % (int)sizeof(base_game_info_t)) == 0) ? (size / (int)sizeof(base_game_info_t)) : 0;
        if (count <= 0) {
            fileXioClose(fd);
            return -1;
        }
        games = memalign(64, (size_t)count * sizeof(base_game_info_t));
        if (!games) {
            fileXioClose(fd);
            return ENOMEM;
        }
        int got = fileXioRead(fd, games, size);
        fileXioClose(fd);
        if (got != size) {
            free(games);
            return EIO;
        }
        cache->count = count;
        cache->games = games;
        return 0;
    }

    FILE *file = fopen(filename, "rb");
    if (file == NULL)
        return ENOENT;

    fseek(file, 0, SEEK_END);
    size = ftell(file);
    rewind(file);

    count = size / sizeof(base_game_info_t);
    if (count > 0 && size % sizeof(base_game_info_t) == 0) {
        games = memalign(64, count * sizeof(base_game_info_t));
        if (games != NULL) {
            if (fread(games, sizeof(base_game_info_t), count, file) == count) {
                LOG("loadISOGameListCache: %d games loaded.\n", count);
                cache->count = count;
                cache->games = games;
                fclose(file);
                return 0;
            }
            free(games);
            fclose(file);
            return EIO;
        }
        fclose(file);
        return ENOMEM;
    }
    fclose(file);
    return -1;
}

static int loadISOGameListCache(const char *path, struct game_cache_list *cache)
{
    char filename[256];
    int isSmb = (strncmp(path, "smb", 3) == 0);
    char sep = isSmb ? '\\' : '/';

    freeISOGameListCache(cache);

    snprintf(filename, sizeof(filename), "%s%cgames.bin", path, sep);
    int res = sbReadCacheRaw(filename, isSmb, cache);
    if (res != 0 && isSmb) {
        /* Fallback local cache on MC1 when SMB share is read-only */
        char mcCache[64];
        sbBuildSmbFallbackCachePath(path, mcCache, sizeof(mcCache));
        res = sbReadCacheRaw(mcCache, 0, cache);
    }
    return res;
}

static void freeISOGameListCache(struct game_cache_list *cache)
{
    if (cache->games != NULL) {
        free(cache->games);
        cache->games = NULL;
        cache->count = 0;
    }
}

static int updateISOGameList(const char *path, const struct game_cache_list *cache, const struct game_list_t *head, int count)
{
    char filename[256];
    FILE *file;
    const struct game_list_t *game;
    int result, i, j, modified;
    base_game_info_t *list;

    modified = 0;
    if (cache != NULL) {
        if ((head != NULL) && (count > 0)) {
            game = head;

            for (i = 0; i < count; i++) {
                for (j = 0; j < cache->count; j++) {
                    if (strncmp(cache->games[j].name, game->gameinfo.name, ISO_GAME_NAME_MAX + 1) == 0 &&
                        strncmp(cache->games[j].extension, game->gameinfo.extension, ISO_GAME_EXTENSION_MAX + 1) == 0 &&
                        strncmp(cache->games[j].startup, game->gameinfo.startup, GAME_STARTUP_MAX + 1) == 0)
                        break;
                }

                if (j == cache->count) {
                    LOG("updateISOGameList: game added.\n");
                    modified = 1;
                    break;
                }

                game = game->next;
            }

            if ((!modified) && (count != cache->count)) {
                LOG("updateISOGameList: game removed.\n");
                modified = 1;
            }
        } else {
            modified = 0;
        }
    } else {
        modified = ((head != NULL) && (count > 0)) ? 1 : 0;
    }

    if (!modified)
        return 0;
    LOG("updateISOGameList: caching new game list.\n");

    result = 0;
    int isSmb = (strncmp(path, "smb", 3) == 0);
    char sep = isSmb ? '\\' : '/';
    snprintf(filename, sizeof(filename), "%s%cgames.bin", path, sep);
    if ((head != NULL) && (count > 0)) {
        list = (base_game_info_t *)memalign(64, sizeof(base_game_info_t) * count);

        if (list != NULL) {
            // Convert the linked list into a flat array, for writing performance.
            game = head;
            for (i = 0; (i < count) && (game != NULL); i++, game = game->next) {
                // copy one game, advance
                memcpy(&list[i], &game->gameinfo, sizeof(base_game_info_t));
            }

            if (isSmb) {
                int totalBytes = (int)(sizeof(base_game_info_t) * (size_t)count);
                int fd = fileXioOpen(filename, O_WRONLY | O_CREAT | O_TRUNC, 0666);
                if (fd >= 0) {
                    int wrote = fileXioWrite(fd, list, totalBytes);
                    fileXioClose(fd);
                    result = (wrote == totalBytes) ? 0 : EIO;
                    if (result != 0)
                        fileXioRemove(filename);
                } else {
                    result = EIO;
                }
                if (result != 0) {
                    /* SMB share is read-only -> persist lightweight cache in mc0:/OPL/ for instant next boot! */
                    char mcCache[64];
                    sbBuildSmbFallbackCachePath(path, mcCache, sizeof(mcCache));
                    mkdir("mc0:/OPL", 0777);
                    file = fopen(mcCache, "wb");
                    if (file != NULL) {
                        result = fwrite(list, sizeof(base_game_info_t), count, file) == count ? 0 : EIO;
                        fclose(file);
                        if (result != 0)
                            remove(mcCache);
                    }
                }
            } else {
                file = fopen(filename, "wb");
                if (file != NULL) {
                    result = fwrite(list, sizeof(base_game_info_t), count, file) == count ? 0 : EIO;

                    fclose(file);

                    if (result != 0)
                        remove(filename);
                } else
                    result = EIO;
            }

            free(list);
        } else
            result = ENOMEM;
    } else {
        // Last game deleted.
        if (isSmb) {
            fileXioRemove(filename);
            char mcCache[64];
            sbBuildSmbFallbackCachePath(path, mcCache, sizeof(mcCache));
            remove(mcCache);
        } else {
            remove(filename);
        }
    }

    return result;
}

// Queries for the game entry, based on filename. Only the new filename format is supported (filename.ext).
static int cachedStartupIsSerial(const base_game_info_t *game)
{
    const char *s = game->startup;
    /* The Launcher stored deferred filename prefixes here, e.g. "Bloody Roar".
     * Never treat those as boot filenames or ART IDs. Re-read SYSTEM.CNF using
     * the native ISO path instead. Nonstandard boot names are still supported
     * by that path, but deliberately not trusted from an unversioned cache.
     */
    if (!memchr(s, '\0', sizeof(game->startup)) || strlen(s) != 11) return 0;
    for (int i = 0; i < 4; i++)
        if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))) return 0;
    if (s[4] != '_' || s[8] != '.') return 0;
    for (int i = 5; i < 11; i++)
        if (i != 8 && (s[i] < '0' || s[i] > '9')) return 0;
    return 1;
}

static int queryISOGameListCache(const struct game_cache_list *cache, base_game_info_t *ginfo, const char *filename)
{
    char isoname[ISO_GAME_FNAME_MAX + 1];
    int i;

    for (i = 0; i < cache->count; i++) {
        if (!cachedStartupIsSerial(&cache->games[i]) ||
            !memchr(cache->games[i].name, '\0', sizeof(cache->games[i].name)) ||
            !memchr(cache->games[i].extension, '\0', sizeof(cache->games[i].extension)))
            continue;
        snprintf(isoname, sizeof(isoname), "%s%s", cache->games[i].name, cache->games[i].extension);

        if (strcmp(filename, isoname) == 0) {
            memcpy(ginfo, &cache->games[i], sizeof(base_game_info_t));
            return 0;
        }
    }

    return ENOENT;
}

struct iso_fname_node
{
    char name[256];
    int format;
    int nameLen;
    struct iso_fname_node *next;
};

static int scanForISO(char *path, char type, struct game_list_t **glist)
{
    int count = 0;
    struct game_cache_list cache = {0, NULL};
    base_game_info_t cachedGInfo;
    char fullpath[256];
    char activePath[256];
    int isSmb = (strncmp(path, "smb", 3) == 0);
    char sep = isSmb ? '\\' : '/';

    snprintf(activePath, sizeof(activePath), "%s", path);
    struct iso_fname_node *fhead = NULL, *ftail = NULL;

    if (isSmb) {
        /* Use fileXioDopen/Dread directly for smb0: so PS2SDK libcglue __path_absolute
         * never mangles "smb0:DVD", and close the SMB directory handle BEFORE mounting
         * ISOs via fileXioMount("iso:", ...) so strict SMB servers never drop the scan! */
        int dfd = fileXioDopen(activePath);
        if (dfd < 0) {
            /* Try with leading backslash after smb0: (e.g. smb0:\DVD) */
            const char *colon = strchr(path, ':');
            if (colon && colon[1] != '\\' && colon[1] != '/') {
                snprintf(activePath, sizeof(activePath), "%.*s\\%s", (int)(colon - path + 1), path, colon + 1);
                dfd = fileXioDopen(activePath);
            }
        }
        if (dfd < 0) {
            /* Fallback for case-sensitive Linux/router SMB shares ("cd" / "dvd") */
            snprintf(activePath, sizeof(activePath), "%s", path);
            size_t len = strlen(activePath);
            if (len >= 3 && strcmp(activePath + len - 3, "DVD") == 0)
                strcpy(activePath + len - 3, "dvd");
            else if (len >= 2 && strcmp(activePath + len - 2, "CD") == 0)
                strcpy(activePath + len - 2, "cd");
            dfd = fileXioDopen(activePath);
            if (dfd < 0) {
                const char *colon = strchr(activePath, ':');
                if (colon && colon[1] != '\\' && colon[1] != '/') {
                    char altPath[256];
                    snprintf(altPath, sizeof(altPath), "%.*s\\%s", (int)(colon - activePath + 1), activePath, colon + 1);
                    dfd = fileXioDopen(altPath);
                    if (dfd >= 0)
                        snprintf(activePath, sizeof(activePath), "%s", altPath);
                }
            }
        }

        if (dfd >= 0) {
            iox_dirent_t xdirent;
            while (fileXioDread(dfd, &xdirent) > 0) {
                int NameLen;
                int format = isValidIsoName(xdirent.name, &NameLen);
                if (format <= 0 || NameLen > ISO_GAME_NAME_MAX)
                    continue;
                struct iso_fname_node *fn = (struct iso_fname_node *)malloc(sizeof(struct iso_fname_node));
                if (!fn)
                    break;
                snprintf(fn->name, sizeof(fn->name), "%s", xdirent.name);
                fn->format = format;
                fn->nameLen = NameLen;
                fn->next = NULL;
                if (!fhead) fhead = ftail = fn;
                else { ftail->next = fn; ftail = fn; }
            }
            fileXioDclose(dfd);
        }
    } else {
        DIR *dir;
        struct dirent *dirent;
        if ((dir = opendir(activePath)) != NULL) {
            while ((dirent = readdir(dir)) != NULL) {
                int NameLen;
                int format = isValidIsoName(dirent->d_name, &NameLen);
                if (format <= 0 || NameLen > ISO_GAME_NAME_MAX)
                    continue;
                struct iso_fname_node *fn = (struct iso_fname_node *)malloc(sizeof(struct iso_fname_node));
                if (!fn)
                    break;
                snprintf(fn->name, sizeof(fn->name), "%s", dirent->d_name);
                fn->format = format;
                fn->nameLen = NameLen;
                fn->next = NULL;
                if (!fhead) fhead = ftail = fn;
                else { ftail->next = fn; ftail = fn; }
            }
            closedir(dir);
        }
    }

    int cacheLoaded = loadISOGameListCache(activePath, &cache) == 0;
    size_t base_path_len = strlen(activePath);
    strcpy(fullpath, activePath);
    fullpath[base_path_len] = sep;

    while (fhead != NULL) {
        struct iso_fname_node *fn = fhead;
        fhead = fhead->next;

        int NameLen = fn->nameLen;
        int format = fn->format;
        snprintf(fullpath + base_path_len + 1, sizeof(fullpath) - base_path_len - 1, "%s", fn->name);

        struct game_list_t *next = malloc(sizeof(struct game_list_t));
        if (!next) {
            free(fn);
            break; // Out of memory
        }

        next->next = *glist;
        *glist = next;
        base_game_info_t *game = &next->gameinfo;
        memset(game, 0, sizeof(base_game_info_t));

        if (format == GAME_FORMAT_OLD_ISO) {
            // old iso format can't be cached
            strncpy(game->name, &fn->name[GAME_STARTUP_MAX], NameLen);
            game->name[NameLen] = '\0';
            strncpy(game->startup, fn->name, GAME_STARTUP_MAX - 1);
            game->startup[GAME_STARTUP_MAX - 1] = '\0';
            strncpy(game->extension, &fn->name[GAME_STARTUP_MAX + NameLen], sizeof(game->extension) - 1);
            game->extension[sizeof(game->extension) - 1] = '\0';
        } else if (cacheLoaded && queryISOGameListCache(&cache, &cachedGInfo, fn->name) == 0) {
            // use cached entry
            memcpy(game, &cachedGInfo, sizeof(base_game_info_t));
        } else {
            // Read SYSTEM.CNF: on SMB, probe ISO9660 directly via fileXioOpen for BOTH .ISO and .ZSO
            // (faster & immune to isofs.irx SMB mount issues), then fall back to fileXioMount("iso:")
            char startup[GAME_STARTUP_MAX];
            int gotStartup = 0;

            if (isSmb) {
                if (sbProbeIsoStartupDirect(fullpath, 1, startup, GAME_STARTUP_MAX - 1) == 0)
                    gotStartup = 1;
            }

            if (!gotStartup) {
                int MountFD = fileXioMount("iso:", fullpath, FIO_MT_RDONLY);
                if (MountFD < 0 && isSmb) {
                    char altFull[256];
                    const char *colon = strchr(fullpath, ':');
                    if (colon) {
                        if (colon[1] == '\\')
                            snprintf(altFull, sizeof(altFull), "%.*s%s", (int)(colon - fullpath + 1), fullpath, colon + 2);
                        else
                            snprintf(altFull, sizeof(altFull), "%.*s\\%s", (int)(colon - fullpath + 1), fullpath, colon + 1);
                        MountFD = fileXioMount("iso:", altFull, FIO_MT_RDONLY);
                    }
                }

                if (MountFD >= 0 && GetStartupExecName("iso:/SYSTEM.CNF;1", startup, GAME_STARTUP_MAX - 1) == 0)
                    gotStartup = 1;
                fileXioUmount("iso:");
            }

            if (!gotStartup && !isSmb) {
                if (sbProbeIsoStartupDirect(fullpath, 0, startup, GAME_STARTUP_MAX - 1) == 0)
                    gotStartup = 1;
            }

            if (!gotStartup) {
                *glist = next->next;
                free(next);
                free(fn);
                continue;
            }

            strcpy(game->startup, startup);
            strncpy(game->name, fn->name, NameLen);
            game->name[NameLen] = '\0';
            strncpy(game->extension, &fn->name[NameLen], sizeof(game->extension) - 1);
            game->extension[sizeof(game->extension) - 1] = '\0';
        }

        game->parts = 1;
        game->media = type;
        game->format = format;
        game->sizeMB = 0;

        count++;
        free(fn);
    }

    while (fhead != NULL) {
        struct iso_fname_node *fn = fhead;
        fhead = fhead->next;
        free(fn);
    }

    if (cacheLoaded) {
        updateISOGameList(activePath, &cache, *glist, count);
        freeISOGameListCache(&cache);
    } else {
        updateISOGameList(activePath, NULL, *glist, count);
    }

    return count;
}

int sbReadList(base_game_info_t **list, const char *prefix, int *fsize, int *gamecount)
{
    int fd, size, id = 0, result;
    int count;
    char path[256];

    free(*list);
    *list = NULL;
    *fsize = -1;
    *gamecount = 0;

    // temporary storage for the game names
    struct game_list_t *dlist_head = NULL;

    // count iso games in "cd" directory
    snprintf(path, sizeof(path), "%sCD", prefix);
    count = scanForISO(path, SCECdPS2CD, &dlist_head);

    // count iso games in "dvd" directory
    snprintf(path, sizeof(path), "%sDVD", prefix);
    if ((result = scanForISO(path, SCECdPS2DVD, &dlist_head)) >= 0) {
        count = count < 0 ? result : count + result;
    }

    // count and process games in ul.cfg
    snprintf(path, sizeof(path), "%sul.cfg", prefix);
    fd = openFile(path, O_RDONLY);
    if (fd >= 0) {
        USBExtreme_game_entry_t GameEntry;

        if (count < 0)
            count = 0;
        size = getFileSize(fd);
        *fsize = size;
        count += size / sizeof(USBExtreme_game_entry_t);

        if (count > 0) {
            if ((*list = (base_game_info_t *)malloc(sizeof(base_game_info_t) * count)) != NULL) {
                memset(*list, 0, sizeof(base_game_info_t) * count);

                while (size > 0) {
                    base_game_info_t *g = &(*list)[id++];

                    // populate game entry in list even if entry corrupted
                    read(fd, &GameEntry, sizeof(USBExtreme_game_entry_t));
                    size -= sizeof(USBExtreme_game_entry_t);

                    // to ensure no leaks happen, we copy manually and pad the strings
                    memcpy(g->name, GameEntry.name, UL_GAME_NAME_MAX);
                    g->name[UL_GAME_NAME_MAX] = '\0';
                    memcpy(g->startup, GameEntry.startup, GAME_STARTUP_MAX);
                    g->startup[GAME_STARTUP_MAX] = '\0';
                    g->extension[0] = '\0';
                    g->parts = GameEntry.parts;
                    g->media = GameEntry.media;
                    g->format = GAME_FORMAT_USBLD;
                    g->sizeMB = 0;

                    /* TODO: size calculation is very slow
                    implmented some caching, or do not touch at all */

                    // calculate total size for individual game
                    /*int ulfd = 1;
                    u8 part;
                    unsigned int name_checksum = USBA_crc32(g->name);

                    for (part = 0; part < g->parts && ulfd >= 0; part++) {
                        snprintf(path, sizeof(path), "%sul.%08X.%s.%02x", prefix, name_checksum, g->startup, part);
                        ulfd = openFile(path, O_RDONLY);
                        if (ulfd >= 0) {
                            g->sizeMB += (getFileSize(ulfd) >> 20);
                            close(ulfd);
                        }
                    }*/
                }
            }
        }
        close(fd);
    } else if (count > 0) {
        *list = (base_game_info_t *)malloc(sizeof(base_game_info_t) * count);
    }

    if (*list != NULL) {
        // copy the dlist into the list
        while ((id < count) && dlist_head) {
            // copy one game, advance
            struct game_list_t *cur = dlist_head;
            dlist_head = dlist_head->next;

            memcpy(&(*list)[id++], &cur->gameinfo, sizeof(base_game_info_t));
            free(cur);
        }
    } else
        count = 0;

    if (count > 0)
        *gamecount = count;

    return count;
}

extern int probed_fd;
extern u32 probed_lba;
extern u8 IOBuffer[2048];

static int ProbeZISO(int fd)
{
    struct
    {
        ZISO_header header;
        u32 first_block;
    } ziso_data;
    lseek(fd, 0, SEEK_SET);
    if (read(fd, &ziso_data, sizeof(ziso_data)) == sizeof(ziso_data) && ziso_data.header.magic == ZSO_MAGIC) {
        // initialize ZSO
        ziso_init(&ziso_data.header, ziso_data.first_block);
        // set ISO file descriptor for ZSO reader
        probed_fd = fd;
        probed_lba = 0;
        return 1;
    } else {
        return 0;
    }
}

u32 sbGetISO9660MaxLBA(const char *path)
{
    u32 maxLBA;
    int file;

    if ((file = open(path, O_RDONLY, 0666)) >= 0) {
        if (ProbeZISO(file)) {
            if (ziso_read_sector(IOBuffer, 16, 1) == 1) {
                maxLBA = *(u32 *)(IOBuffer + 80);
            } else {
                maxLBA = 0;
            }
        } else {
            lseek(file, 16 * 2048 + 80, SEEK_SET);
            if (read(file, &maxLBA, sizeof(maxLBA)) != sizeof(maxLBA))
                maxLBA = 0;
        }
        close(file);
    } else {
        maxLBA = 0;
    }

    return maxLBA;
}

int sbProbeISO9660(const char *path, base_game_info_t *game, u32 layer1_offset)
{
    int result = -1, fd;
    char buffer[6];

    result = -1;
    if (game->media == SCECdPS2DVD) { // Only DVDs can have multiple layers.
        if ((fd = open(path, O_RDONLY, 0666)) >= 0) {
            if (ProbeZISO(fd)) {
                if (ziso_read_sector(IOBuffer, layer1_offset, 1) == 1 &&
                    ((IOBuffer[0x00] == 1) && (!strncmp((char *)(&IOBuffer[0x01]), "CD001", 5)))) {
                    result = 0;
                }
            } else {
                if (lseek64(fd, (u64)layer1_offset * 2048, SEEK_SET) == (u64)layer1_offset * 2048) {
                    if ((read(fd, buffer, sizeof(buffer)) == sizeof(buffer)) &&
                        ((buffer[0x00] == 1) && (!strncmp(&buffer[0x01], "CD001", 5)))) {
                        result = 0;
                    }
                }
            }
            close(fd);
        } else
            result = fd;
    }

    return result;
}

static const struct cdvdman_settings_common cdvdman_settings_common_sample = CDVDMAN_SETTINGS_DEFAULT_COMMON;

int sbPrepare(base_game_info_t *game, config_set_t *configSet, int size_cdvdman, void **cdvdman_irx, int *patchindex)
{
    int i;
    struct cdvdman_settings_common *settings;

    int compatmask = 0;
    configGetInt(configSet, CONFIG_ITEM_COMPAT, &compatmask);

    char gameid[5];
    configGetDiscIDBinary(configSet, gameid);

    for (i = 0, settings = NULL; i < size_cdvdman; i += 4) {
        if (!memcmp((void *)((u8 *)cdvdman_irx + i), &cdvdman_settings_common_sample, sizeof(cdvdman_settings_common_sample))) {
            settings = (struct cdvdman_settings_common *)((u8 *)cdvdman_irx + i);
            break;
        }
    }
    if (settings == NULL) {
        LOG("sbPrepare: unable to locate patch zone.\n");
        return -1;
    }

    if (game != NULL) {
        settings->NumParts = game->parts;
        settings->media = game->media;
    }
    settings->flags = 0;

    if (compatmask & COMPAT_MODE_1) {
        settings->flags |= IOPCORE_COMPAT_ACCU_READS;
    }

    if (compatmask & COMPAT_MODE_2) {
        settings->flags |= IOPCORE_COMPAT_ALT_READ;
    }

    if (compatmask & COMPAT_MODE_4) {
        settings->flags |= IOPCORE_COMPAT_0_SKIP_VIDEOS;
    }

    if (compatmask & COMPAT_MODE_5) {
        settings->flags |= IOPCORE_COMPAT_EMU_DVDDL;
    }

    if (compatmask & COMPAT_MODE_6) {
        settings->flags |= IOPCORE_ENABLE_POFF;
    }

    settings->fakemodule_flags = 0;
    settings->fakemodule_flags |= FAKE_MODULE_FLAG_CDVDFSV;
    settings->fakemodule_flags |= FAKE_MODULE_FLAG_CDVDSTM;

    InitGSMConfig(configSet);

    InitCheatsConfig(configSet);

    config_set_t *configGame = configGetByType(CONFIG_GAME);

#ifdef PADEMU
    int padEmuManualGlobal = 0;
    gPadEmuSource = 0;
    gEnablePadEmu = 1;
    gPadEmuSettings = 0x00030300; /* Default Plug & Play: USB, both players, vibration enabled */
    gPadMacroSource = 0;
    gPadMacroSettings = 0;

    if (configGetInt(configSet, CONFIG_ITEM_PADEMUSOURCE, &gPadEmuSource) && gPadEmuSource == SETTINGS_PERGAME) {
        gEnablePadEmu = 0;
        gPadEmuSettings = 0;
        configGetInt(configSet, CONFIG_ITEM_ENABLEPADEMU, &gEnablePadEmu);
        configGetInt(configSet, CONFIG_ITEM_PADEMUSETTINGS, &gPadEmuSettings);
        gUsbPlayerLaunchPreference = (gEnablePadEmu && !(gPadEmuSettings & 0xFF)) ? usbPlayersResolveForLaunch() : 0;
    } else if (configGetInt(configGame, "$PadEmuManual", &padEmuManualGlobal) && padEmuManualGlobal) {
        gEnablePadEmu = 0;
        gPadEmuSettings = 0;
        configGetInt(configGame, CONFIG_ITEM_ENABLEPADEMU, &gEnablePadEmu);
        configGetInt(configGame, CONFIG_ITEM_PADEMUSETTINGS, &gPadEmuSettings);
        gUsbPlayerLaunchPreference = (gEnablePadEmu && !(gPadEmuSettings & 0xFF)) ? usbPlayersResolveForLaunch() : 0;
    } else {
        gUsbPlayerLaunchPreference = usbPlayersResolveForLaunch();
        if (!gUsbPlayerLaunchPreference)
            gPadEmuSettings = 0x00030000 | (usbPlayersAutoMask() << 8);
    }

    if (configGetInt(configSet, CONFIG_ITEM_PADMACROSOURCE, &gPadMacroSource) && gPadMacroSource == SETTINGS_PERGAME) {
        configGetInt(configSet, CONFIG_ITEM_PADMACROSETTINGS, &gPadMacroSettings);
    } else {
        configGetInt(configGame, CONFIG_ITEM_PADMACROSETTINGS, &gPadMacroSettings);
    }

    if (gEnablePadEmu) {
        settings->fakemodule_flags |= FAKE_MODULE_FLAG_USBD;
    }
#endif
    // sanitise the settings
    gOSDLanguageSource = 0;
    gOSDLanguageEnable = 0;
    gOSDLanguageValue = 0;
    gOSDTVAspectRatio = 0;
    gOSDVideOutput = 0;

    if (configGetInt(configSet, CONFIG_ITEM_OSD_SETTINGS_SOURCE, &gOSDLanguageSource)) {
        configGetInt(configSet, CONFIG_ITEM_OSD_SETTINGS_ENABLE, &gOSDLanguageEnable);
        configGetInt(configSet, CONFIG_ITEM_OSD_SETTINGS_LANGID, &gOSDLanguageValue);
        configGetInt(configSet, CONFIG_ITEM_OSD_SETTINGS_TV_ASP, &gOSDTVAspectRatio);
        configGetInt(configSet, CONFIG_ITEM_OSD_SETTINGS_VMODE, &gOSDVideOutput);
    } else {
        configGetInt(configGame, CONFIG_ITEM_OSD_SETTINGS_ENABLE, &gOSDLanguageEnable);
        configGetInt(configGame, CONFIG_ITEM_OSD_SETTINGS_LANGID, &gOSDLanguageValue);
        configGetInt(configGame, CONFIG_ITEM_OSD_SETTINGS_TV_ASP, &gOSDTVAspectRatio);
        configGetInt(configGame, CONFIG_ITEM_OSD_SETTINGS_VMODE, &gOSDVideOutput);
    }

    *patchindex = i;

    // game id
    memcpy(settings->DiscID, gameid, sizeof(settings->DiscID));

    return compatmask;
}

void sbUnprepare(void *pCommon)
{
    memcpy(pCommon, &cdvdman_settings_common_sample, sizeof(struct cdvdman_settings_common));
}

void sbRebuildULCfg(base_game_info_t **list, const char *prefix, int gamecount, int excludeID)
{
    char path[256];
    USBExtreme_game_entry_t GameEntry;
    snprintf(path, sizeof(path), "%sul.cfg", prefix);

    FILE *file = fopen(path, "wb");
    if (file != NULL) {
        int i;
        base_game_info_t *game;

        memset(&GameEntry, 0, sizeof(GameEntry));
        GameEntry.Byte08 = 0x08; // just to be compatible with original ul.cfg
        memcpy(GameEntry.magic, "ul.", 3);

        for (i = 0; i < gamecount; i++) {
            game = &(*list)[i];

            if (game->format == GAME_FORMAT_USBLD && (i != excludeID)) {
                memcpy(GameEntry.startup, game->startup, GAME_STARTUP_MAX);
                memcpy(GameEntry.name, game->name, UL_GAME_NAME_MAX);
                // don't fill last symbol with zero, cause trailing symbol can be useful character
                GameEntry.parts = game->parts;
                GameEntry.media = game->media;

                fwrite(&GameEntry, sizeof(GameEntry), 1, file);
            }
        }

        fclose(file);
    }
}

static void sbCreatePath_name(const base_game_info_t *game, char *path, const char *prefix, const char *sep, int part, const char *game_name)
{
    switch (game->format) {
        case GAME_FORMAT_USBLD:
            snprintf(path, 256, "%sul.%08X.%s.%02x", prefix, USBA_crc32(game_name), game->startup, part);
            break;
        case GAME_FORMAT_ISO:
            snprintf(path, 256, "%s%s%s%s%s", prefix, (game->media == SCECdPS2CD) ? "CD" : "DVD", sep, game_name, game->extension);
            break;
        case GAME_FORMAT_OLD_ISO:
            snprintf(path, 256, "%s%s%s%s.%s%s", prefix, (game->media == SCECdPS2CD) ? "CD" : "DVD", sep, game->startup, game_name, game->extension);
            break;
    }
}

void sbCreatePath(const base_game_info_t *game, char *path, const char *prefix, const char *sep, int part)
{
    sbCreatePath_name(game, path, prefix, sep, part, game->name);
}

void sbDelete(base_game_info_t **list, const char *prefix, const char *sep, int gamecount, int id)
{
    int part;
    char path[256];
    base_game_info_t *game = &(*list)[id];

    for (part = 0; part < game->parts; part++) {
        sbCreatePath(game, path, prefix, sep, part);
        unlink(path);
    }

    if (game->format == GAME_FORMAT_USBLD) {
        sbRebuildULCfg(list, prefix, gamecount, id);
    }
}

void sbRename(base_game_info_t **list, const char *prefix, const char *sep, int gamecount, int id, char *newname)
{
    int part;
    char oldpath[256], newpath[256];
    base_game_info_t *game = &(*list)[id];

    for (part = 0; part < game->parts; part++) {
        sbCreatePath_name(game, oldpath, prefix, sep, part, game->name);
        sbCreatePath_name(game, newpath, prefix, sep, part, newname);
        rename(oldpath, newpath);
    }

    if (game->format == GAME_FORMAT_USBLD) {
        memset(game->name, 0, UL_GAME_NAME_MAX + 1);
        memcpy(game->name, newname, UL_GAME_NAME_MAX);
        sbRebuildULCfg(list, prefix, gamecount, -1);
    }
}

config_set_t *sbPopulateConfig(base_game_info_t *game, const char *prefix, const char *sep)
{
    char path[256];
    struct stat st;

    snprintf(path, sizeof(path), "%sCFG%s%s.cfg", prefix, sep, game->startup);
    config_set_t *config = configAlloc(0, NULL, path);
    configRead(config); // Does not matter if the config file could be loaded or not.

    // Get game size if not already set
    if (game->sizeMB == 0) {
        char gamepath[256];

        if (game->format == GAME_FORMAT_ISO) {
            snprintf(gamepath, sizeof(gamepath), "%s%s%s%s%s%s", prefix, sep, game->media == SCECdPS2CD ? "CD" : "DVD", sep, game->name, game->extension);

            if (stat(gamepath, &st) == 0)
                game->sizeMB = st.st_size >> 20;
        } else if (game->format == GAME_FORMAT_OLD_ISO) {
            snprintf(gamepath, sizeof(gamepath), "%s%s%s%s%s.%s%s", prefix, sep, game->media == SCECdPS2CD ? "CD" : "DVD", sep, game->startup, game->name, game->extension);

            if (stat(gamepath, &st) == 0)
                game->sizeMB = st.st_size >> 20;
        } else if (game->format == GAME_FORMAT_USBLD) {
            // Calculate total size for multi-part USBLD games
            int part;
            unsigned int name_checksum = USBA_crc32(game->name);

            for (part = 0; part < game->parts; part++) {
                snprintf(gamepath, sizeof(gamepath), "%sul.%08X.%s.%02x", prefix, name_checksum, game->startup, part);
                if (stat(gamepath, &st) == 0)
                    game->sizeMB += (st.st_size >> 20);
            }
        }
    }

    configSetStr(config, CONFIG_ITEM_NAME, game->name);
    configSetInt(config, CONFIG_ITEM_SIZE, game->sizeMB);

    if (game->format != GAME_FORMAT_USBLD) {
        if (!strcmp(game->extension, ".iso"))
            configSetStr(config, CONFIG_ITEM_FORMAT, "ISO");
        else if (!strcmp(game->extension, ".zso"))
            configSetStr(config, CONFIG_ITEM_FORMAT, "ZSO");
    } else if (game->format == GAME_FORMAT_USBLD)
        configSetStr(config, CONFIG_ITEM_FORMAT, "UL");

    configSetStr(config, CONFIG_ITEM_MEDIA, game->media == SCECdPS2CD ? "CD" : "DVD");

    configSetStr(config, CONFIG_ITEM_STARTUP, game->startup);

    return config;
}

static void sbCreateFoldersFromList(const char *path, const char **folders)
{
    int i;
    char fullpath[256];

    for (i = 0; folders[i] != NULL; i++) {
        sprintf(fullpath, "%s%s", path, folders[i]);
        mkdir(fullpath, 0777);
    }
}

void sbCreateFolders(const char *path, int createDiscImgFolders)
{
    const char *basicFolders[] = {"CFG", "THM", "LNG", "ART", "VMC", "CHT", "APPS", "POPS", NULL};
    const char *discImgFolders[] = {"CD", "DVD", NULL};

    sbCreateFoldersFromList(path, basicFolders);

    if (createDiscImgFolders)
        sbCreateFoldersFromList(path, discImgFolders);
}

int sbLoadCheats(const char *path, const char *file)
{
    char cheatfile[64];
    int cheatMode = 0;

    if (GetCheatsEnabled()) {
        snprintf(cheatfile, sizeof(cheatfile), "%sCHT/%s.cht", path, file);
        LOG("Loading Cheat File %s\n", cheatfile);

        if ((cheatMode = load_cheats(cheatfile)) < 0)
            LOG("Error: failed to load cheats\n");
        else {
            LOG("Cheats found\n");
            if ((gAutoLaunchGame == NULL) && (gAutoLaunchBDMGame == NULL) && (cheatMode == 1))
                guiManageCheats();
        }
    }

    return cheatMode;
}
