#include "include/opl.h"
#include "include/lang.h"
#include "include/gui.h"
#include "include/popssupport.h"
#include "include/supportbase.h"
#include "include/textures.h"
#include "include/ioman.h"
#include "include/system.h"
#include "include/modern_ui.h"
#include "include/ember_ui.h"
#include "include/keepcase_box3d.h"
#include "include/usb_players.h"
#include "modules/pademu/usb_player_order.h"

#include <elf-loader.h>
#include <sys/stat.h>
#include <ctype.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>

typedef struct
{
    char title[128];
    char vcdBase[128];     /* POPS: VCD basename; Ember: folder name inside games/ */
    char vcdExt[8];        /* POPS: ".VCD"; Ember: "" */
    char emberDir[128];    /* Ember: full path to Ember directory (e.g. "mass0:/EMBER") */
    char emberElf[32];     /* Ember: "ember.elf" or "EMBER.ELF" */
    char startup[64];      /* PS1 serial (SLUS_005.94) or fallback to folder/vcdBase */
    char prefix[64];       /* Storage root prefix for ART/CFG/PDF */
    char sep[2];           /* "/" or "\\" */
    short ownerMode;
    unsigned char isEmber; /* 0 = POPStarter VCD, 1 = Ember native (.cue/.bin folder) */
    unsigned char flagsChecked;
    unsigned char hasMultiDisc;
    unsigned char hasCheats;
    int sizeMB;
} pops_game_t;

struct pops_linked
{
    struct pops_linked *next;
    pops_game_t game;
};

static int popsForceUpdate = 1;
static int popsItemCount = 0;
static pops_game_t *popsList = NULL;
static char popsFallbackPrefix[64] = "mass0:/";

static item_list_t popsItemList;

static int popsIsPt(void)
{
    const char *l = lngGetValue();
    return (l && (strstr(l, "Portug") || strstr(l, "portug") || strstr(l, "PT")));
}

static int popsFileExists(const char *path)
{
    int fd = open(path, O_RDONLY, 0);
    if (fd >= 0) {
        close(fd);
        return 1;
    }
    return 0;
}

static int popsIsKnownSonyPrefix(const char *cand)
{
    return (!strncmp(cand, "SLUS", 4) || !strncmp(cand, "SCUS", 4) ||
            !strncmp(cand, "SLES", 4) || !strncmp(cand, "SCES", 4) ||
            !strncmp(cand, "SLPS", 4) || !strncmp(cand, "SLPM", 4) ||
            !strncmp(cand, "SCPS", 4) || !strncmp(cand, "PAPX", 4) ||
            !strncmp(cand, "PCPX", 4) || !strncmp(cand, "PBPX", 4) ||
            !strncmp(cand, "ESPM", 4) || !strncmp(cand, "SIPS", 4));
}

/* Match 11-char PS1/PS2 serial: AAAA_999.99 */
static int popsIsSerial11(const char *s)
{
    for (int i = 0; i < 4; i++) {
        if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z')))
            return 0;
    }
    if (s[4] != '_' || s[8] != '.')
        return 0;
    for (int i = 5; i < 11; i++) {
        if (i != 8 && (s[i] < '0' || s[i] > '9'))
            return 0;
    }
    return 1;
}

/* Extract PS1 serial from a folder/title name: supports "SLUS_005.94" and "SLUS-00594" */
static int popsExtractSerialFromText(const char *text, char *outSerial, size_t outSz)
{
    if (!text)
        return 0;
    size_t len = strlen(text);
    for (size_t i = 0; i + 10 <= len; i++) {
        if (i + 11 <= len && popsIsSerial11(text + i)) {
            char cand[12];
            for (int k = 0; k < 11; k++)
                cand[k] = (char)toupper((unsigned char)text[i + k]);
            cand[11] = '\0';
            if (popsIsKnownSonyPrefix(cand)) {
                snprintf(outSerial, outSz, "%s", cand);
                return 1;
            }
        }
        /* Also match Redump/No-Intro hyphenated form: SLUS-00594 -> SLUS_005.94 */
        if (text[i + 4] == '-' && isdigit((unsigned char)text[i + 5]) &&
            isdigit((unsigned char)text[i + 6]) && isdigit((unsigned char)text[i + 7]) &&
            isdigit((unsigned char)text[i + 8]) && isdigit((unsigned char)text[i + 9])) {
            char cand[12];
            int ok = 1;
            for (int k = 0; k < 4; k++) {
                if (!isalpha((unsigned char)text[i + k])) { ok = 0; break; }
                cand[k] = (char)toupper((unsigned char)text[i + k]);
            }
            if (ok) {
                cand[4] = '_';
                cand[5] = text[i + 5];
                cand[6] = text[i + 6];
                cand[7] = text[i + 7];
                cand[8] = '.';
                cand[9] = text[i + 8];
                cand[10] = text[i + 9];
                cand[11] = '\0';
                if (popsIsKnownSonyPrefix(cand)) {
                    snprintf(outSerial, outSz, "%s", cand);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* Scan a raw disc buffer for a PS1 serial near SYSTEM.CNF / root dir */
static int popsScanBufferForSerial(const unsigned char *buf, int got, char *outSerial, size_t outSz)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i + 11 < got; i++) {
            if (pass == 0) {
                if (i < 5)
                    continue;
                unsigned char prev = buf[i - 1];
                if (prev != '\\' && prev != ':' && prev != '/' && prev != ' ' && prev != '=')
                    continue;
            }
            if (popsIsSerial11((const char *)&buf[i])) {
                char cand[12];
                for (int k = 0; k < 11; k++)
                    cand[k] = (char)toupper(buf[i + k]);
                cand[11] = '\0';
                if (popsIsKnownSonyPrefix(cand)) {
                    snprintf(outSerial, outSz, "%s", cand);
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* Fast single-read PS1 Disc ID probe from VCD ISO9660 header/SYSTEM.CNF (offset 0x109300) */
static int popsProbeVcdSerial(const char *vcdPath, char *outSerial, size_t outSz)
{
    int fd = open(vcdPath, O_RDONLY, 0);
    if (fd < 0)
        return 0;

    int fsize = lseek(fd, 0, SEEK_END);
    if (fsize < 0x110000 || lseek(fd, 0x109300, SEEK_SET) < 0) {
        close(fd);
        return 0;
    }

    const int SCAN_LEN = 65536;
    unsigned char *buf = (unsigned char *)malloc(SCAN_LEN);
    if (!buf) {
        close(fd);
        return 0;
    }

    int got = read(fd, buf, SCAN_LEN);
    close(fd);
    int found = (got >= 32) ? popsScanBufferForSerial(buf, got, outSerial, outSz) : 0;
    free(buf);
    return found;
}

/* Fast PS1 Disc ID probe from raw Ember .bin (Mode2/2352 sector 16 = 0x9300, or Mode1/2048 = 0x8000) */
static int popsProbeBinSerial(const char *binPath, char *outSerial, size_t outSz, int *outSizeMB)
{
    int fd = open(binPath, O_RDONLY, 0);
    if (fd < 0)
        return 0;

    int fsize = lseek(fd, 0, SEEK_END);
    if (outSizeMB && fsize > 0)
        *outSizeMB = fsize >> 20;

    if (fsize < 0x10000) {
        close(fd);
        return 0;
    }

    const int SCAN_LEN = 65536;
    unsigned char *buf = (unsigned char *)malloc(SCAN_LEN);
    if (!buf) {
        close(fd);
        return 0;
    }

    int found = 0;
    /* Pass 1: Mode2/2352 sectors 16..44 (0x9300..0x19300) */
    if (lseek(fd, 0x9300, SEEK_SET) >= 0) {
        int got = read(fd, buf, SCAN_LEN);
        if (got >= 32)
            found = popsScanBufferForSerial(buf, got, outSerial, outSz);
    }
    /* Pass 2: Extended sectors 44..72 (0x19300..0x29300) for larger root dirs / SYSTEM.CNF */
    if (!found && fsize > 0x20000 && lseek(fd, 0x19300, SEEK_SET) >= 0) {
        int got = read(fd, buf, SCAN_LEN);
        if (got >= 32)
            found = popsScanBufferForSerial(buf, got, outSerial, outSz);
    }

    close(fd);
    free(buf);
    return found;
}

/* Locate first .bin file inside an Ember game directory to probe its PS1 Game ID & size */
static int popsFindFirstBinInFolder(const char *folderPath, const char *sep, int ioMode, char *outBinPath, size_t outSz)
{
    char bestName[256] = "";
    if (ioMode == ETH_MODE) {
        int dfd = fileXioDopen(folderPath);
        if (dfd < 0)
            return 0;
        iox_dirent_t xent;
        while (fileXioDread(dfd, &xent) > 0) {
            size_t len = strlen(xent.name);
            if (len < 5 || strcasecmp(xent.name + len - 4, ".bin") != 0)
                continue;
            /* Prefer Track 1 or the first .bin alphabetically */
            if (!bestName[0] || strcasecmp(xent.name, bestName) < 0)
                snprintf(bestName, sizeof(bestName), "%s", xent.name);
        }
        fileXioDclose(dfd);
    } else {
        DIR *dir = opendir(folderPath);
        if (!dir)
            return 0;
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            size_t len = strlen(ent->d_name);
            if (len < 5 || strcasecmp(ent->d_name + len - 4, ".bin") != 0)
                continue;
            if (!bestName[0] || strcasecmp(ent->d_name, bestName) < 0)
                snprintf(bestName, sizeof(bestName), "%s", ent->d_name);
        }
        closedir(dir);
    }

    if (!bestName[0])
        return 0;
    snprintf(outBinPath, outSz, "%s%s%s", folderPath, sep, bestName);
    return 1;
}

static void popsFreeList(void)
{
    if (popsList != NULL) {
        free(popsList);
        popsList = NULL;
    }
    popsItemCount = 0;
}

struct pops_scan_ctx
{
    struct pops_linked *head;
    int count;
};

struct pops_fname_node
{
    char name[256];
    struct pops_fname_node *next;
};

/* Scan Ember/games/<GameFolder> on a given device */
static void popsScanEmberDevice(const char *scanPrefix, const char *artPrefix, const char *sep, int ioMode, struct pops_scan_ctx *ctx)
{
    static const char *emberNames[3] = {"EMBER", "Ember", "ember"};
    static const char *gamesNames[3] = {"games", "GAMES", "Games"};
    char emberDir[128] = "";
    char gamesDir[160] = "";
    struct pops_fname_node *fhead = NULL, *ftail = NULL;

    for (int e = 0; e < 3 && !gamesDir[0]; e++) {
        char candEmber[128];
        snprintf(candEmber, sizeof(candEmber), "%s%s", scanPrefix, emberNames[e]);

        for (int g = 0; g < 3 && !gamesDir[0]; g++) {
            char candGames[160];
            snprintf(candGames, sizeof(candGames), "%s%s%s", candEmber, sep, gamesNames[g]);

            if (ioMode == ETH_MODE) {
                int dfd = fileXioDopen(candGames);
                if (dfd < 0) {
                    const char *colon = strchr(candGames, ':');
                    if (colon && colon[1] != '\\' && colon[1] != '/') {
                        char altDir[160];
                        snprintf(altDir, sizeof(altDir), "%.*s\\%s", (int)(colon - candGames + 1), candGames, colon + 1);
                        dfd = fileXioDopen(altDir);
                        if (dfd >= 0) {
                            snprintf(candGames, sizeof(candGames), "%s", altDir);
                            const char *ec = strchr(candEmber, ':');
                            if (ec && ec[1] != '\\' && ec[1] != '/') {
                                char altE[128];
                                snprintf(altE, sizeof(altE), "%.*s\\%s", (int)(ec - candEmber + 1), candEmber, ec + 1);
                                snprintf(candEmber, sizeof(candEmber), "%s", altE);
                            }
                        }
                    }
                }
                if (dfd < 0)
                    continue;

                snprintf(emberDir, sizeof(emberDir), "%s", candEmber);
                snprintf(gamesDir, sizeof(gamesDir), "%s", candGames);

                iox_dirent_t xent;
                while (fileXioDread(dfd, &xent) > 0) {
                    if (xent.name[0] == '.')
                        continue;
                    if (!FIO_S_ISDIR(xent.stat.mode))
                        continue;
                    struct pops_fname_node *fn = (struct pops_fname_node *)malloc(sizeof(struct pops_fname_node));
                    if (!fn)
                        break;
                    snprintf(fn->name, sizeof(fn->name), "%s", xent.name);
                    fn->next = NULL;
                    if (!fhead) fhead = ftail = fn;
                    else { ftail->next = fn; ftail = fn; }
                }
                fileXioDclose(dfd);
            } else {
                DIR *dir = opendir(candGames);
                if (!dir)
                    continue;

                snprintf(emberDir, sizeof(emberDir), "%s", candEmber);
                snprintf(gamesDir, sizeof(gamesDir), "%s", candGames);

                struct dirent *ent;
                while ((ent = readdir(dir)) != NULL) {
                    if (ent->d_name[0] == '.')
                        continue;
                    int isDir = 0;
#ifdef DT_DIR
                    if (ent->d_type == DT_DIR)
                        isDir = 1;
                    else if (ent->d_type == DT_UNKNOWN)
#endif
                    {
                        char subPath[256];
                        struct stat st;
                        snprintf(subPath, sizeof(subPath), "%s%s%s", candGames, sep, ent->d_name);
                        if (stat(subPath, &st) == 0 && S_ISDIR(st.st_mode))
                            isDir = 1;
                    }
                    if (!isDir)
                        continue;
                    struct pops_fname_node *fn = (struct pops_fname_node *)malloc(sizeof(struct pops_fname_node));
                    if (!fn)
                        break;
                    snprintf(fn->name, sizeof(fn->name), "%s", ent->d_name);
                    fn->next = NULL;
                    if (!fhead) fhead = ftail = fn;
                    else { ftail->next = fn; ftail = fn; }
                }
                closedir(dir);
            }
        }
    }

    if (!gamesDir[0] || !fhead) {
        while (fhead) {
            struct pops_fname_node *fn = fhead;
            fhead = fhead->next;
            free(fn);
        }
        return;
    }

    if (!popsFallbackPrefix[0])
        snprintf(popsFallbackPrefix, sizeof(popsFallbackPrefix), "%s", artPrefix);

    /* Detect exact ember.elf casing inside emberDir (default "ember.elf") */
    char elfName[32] = "ember.elf";
    {
        char probeElf[192];
        snprintf(probeElf, sizeof(probeElf), "%s%sember.elf", emberDir, sep);
        if (popsFileExists(probeElf)) {
            snprintf(elfName, sizeof(elfName), "ember.elf");
        } else {
            snprintf(probeElf, sizeof(probeElf), "%s%sEMBER.ELF", emberDir, sep);
            if (popsFileExists(probeElf))
                snprintf(elfName, sizeof(elfName), "EMBER.ELF");
        }
    }

    char cachePath[192];
    snprintf(cachePath, sizeof(cachePath), "%s%sember_ids.cfg", emberDir, sep);
    config_set_t *idCache = configAlloc(0, NULL, cachePath);
    int cacheModified = 0;
    if (idCache)
        configRead(idCache);

    while (fhead != NULL) {
        struct pops_fname_node *fn = fhead;
        fhead = fhead->next;
        const char *folder = fn->name;
        size_t len = strlen(folder);

        struct pops_linked *node = (struct pops_linked *)calloc(1, sizeof(struct pops_linked));
        if (!node) {
            free(fn);
            break;
        }

        pops_game_t *g = &node->game;
        g->isEmber = 1;
        g->ownerMode = (short)ioMode;
        snprintf(g->prefix, sizeof(g->prefix), "%s", artPrefix);
        snprintf(g->sep, sizeof(g->sep), "%s", sep);
        snprintf(g->emberDir, sizeof(g->emberDir), "%s", emberDir);
        snprintf(g->emberElf, sizeof(g->emberElf), "%s", elfName);
        snprintf(g->vcdBase, sizeof(g->vcdBase), "%s", folder);
        g->vcdExt[0] = '\0';

        /* Extract clean display title and PS1 Game ID (for ART, CFG, PDF manual & 3D Jewel Case) */
        if (len > 12 && folder[11] == '.' && popsIsSerial11(folder)) {
            for (int k = 0; k < 11; k++)
                g->startup[k] = (char)toupper((unsigned char)folder[k]);
            g->startup[11] = '\0';
            snprintf(g->title, sizeof(g->title), "%s", folder + 12);
        } else {
            snprintf(g->title, sizeof(g->title), "%s", folder);
            if (!popsExtractSerialFromText(folder, g->startup, sizeof(g->startup))) {
                const char *cachedId = NULL;
                char cacheKey[32];
                snprintf(cacheKey, sizeof(cacheKey), "%.31s", folder);
                if (idCache && configGetStr(idCache, cacheKey, &cachedId) && cachedId && *cachedId) {
                    snprintf(g->startup, sizeof(g->startup), "%s", cachedId);
                } else {
                    char gameSubDir[256], binPath[320];
                    snprintf(gameSubDir, sizeof(gameSubDir), "%s%s%s", gamesDir, sep, folder);
                    if (popsFindFirstBinInFolder(gameSubDir, sep, ioMode, binPath, sizeof(binPath)) &&
                        popsProbeBinSerial(binPath, g->startup, sizeof(g->startup), &g->sizeMB)) {
                        if (idCache) {
                            configSetStr(idCache, cacheKey, g->startup);
                            cacheModified = 1;
                        }
                    } else {
                        snprintf(g->startup, sizeof(g->startup), "%s", folder);
                    }
                }
            }
        }

        node->next = ctx->head;
        ctx->head = node;
        ctx->count++;
        free(fn);
    }

    while (fhead != NULL) {
        struct pops_fname_node *fn = fhead;
        fhead = fhead->next;
        free(fn);
    }

    if (idCache) {
        if (cacheModified)
            configWrite(idCache);
        configFree(idCache);
    }
}

static void popsScanDeviceCallback(const char *prefix, const char *sep, int ioMode, void *arg)
{
    struct pops_scan_ctx *ctx = (struct pops_scan_ctx *)arg;
    char popsDir[128], cachePath[160], fullPath[256];

    if (!prefix || !*prefix)
        return;

    /* 1. Scan native Ember games (<device>EMBER/games/<GameFolder>) */
    {
        int beforeEmber = ctx->count;
        popsScanEmberDevice(prefix, prefix, sep, ioMode, ctx);
        /* If a custom prefix subfolder is set (e.g. mass0:/PS2/), also check device root (mass0:/EMBER/) */
        if (ctx->count == beforeEmber) {
            const char *colon = strchr(prefix, ':');
            if (colon && colon[1] != '\0' && !(colon[1] == '/' && colon[2] == '\0') && !(colon[1] == '\\' && colon[2] == '\0')) {
                char rootPfx[32];
                snprintf(rootPfx, sizeof(rootPfx), "%.*s%s", (int)(colon - prefix + 1), prefix, (ioMode == ETH_MODE) ? "" : "/");
                popsScanEmberDevice(rootPfx, prefix, sep, ioMode, ctx);
            }
        }
    }

    /* 2. Scan classic POPStarter VCD games (POPS folder) */
    snprintf(popsDir, sizeof(popsDir), "%sPOPS", prefix);
    struct pops_fname_node *fhead = NULL, *ftail = NULL;

    if (ioMode == ETH_MODE) {
        int dfd = fileXioDopen(popsDir);
        if (dfd < 0) {
            const char *colon = strchr(popsDir, ':');
            if (colon && colon[1] != '\\' && colon[1] != '/') {
                char altDir[128];
                snprintf(altDir, sizeof(altDir), "%.*s\\%s", (int)(colon - popsDir + 1), popsDir, colon + 1);
                dfd = fileXioDopen(altDir);
                if (dfd >= 0)
                    snprintf(popsDir, sizeof(popsDir), "%s", altDir);
            }
        }
        if (dfd < 0)
            return;
        iox_dirent_t xent;
        while (fileXioDread(dfd, &xent) > 0) {
            size_t len = strlen(xent.name);
            if (len < 5 || strcasecmp(xent.name + len - 4, ".vcd") != 0)
                continue;
            struct pops_fname_node *fn = (struct pops_fname_node *)malloc(sizeof(struct pops_fname_node));
            if (!fn) break;
            snprintf(fn->name, sizeof(fn->name), "%s", xent.name);
            fn->next = NULL;
            if (!fhead) fhead = ftail = fn;
            else { ftail->next = fn; ftail = fn; }
        }
        fileXioDclose(dfd);
    } else {
        DIR *dir = opendir(popsDir);
        if (!dir)
            return;
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            size_t len = strlen(ent->d_name);
            if (len < 5 || strcasecmp(ent->d_name + len - 4, ".vcd") != 0)
                continue;
            struct pops_fname_node *fn = (struct pops_fname_node *)malloc(sizeof(struct pops_fname_node));
            if (!fn) break;
            snprintf(fn->name, sizeof(fn->name), "%s", ent->d_name);
            fn->next = NULL;
            if (!fhead) fhead = ftail = fn;
            else { ftail->next = fn; ftail = fn; }
        }
        closedir(dir);
    }

    if (!popsFallbackPrefix[0])
        snprintf(popsFallbackPrefix, sizeof(popsFallbackPrefix), "%s", prefix);

    snprintf(cachePath, sizeof(cachePath), "%s%spops_ids.cfg", popsDir, sep);
    config_set_t *idCache = configAlloc(0, NULL, cachePath);
    int cacheModified = 0;
    if (idCache)
        configRead(idCache);

    while (fhead != NULL) {
        struct pops_fname_node *fn = fhead;
        fhead = fhead->next;
        const char *name = fn->name;
        size_t len = strlen(name);

        struct pops_linked *node = (struct pops_linked *)calloc(1, sizeof(struct pops_linked));
        if (!node) {
            free(fn);
            break;
        }

        pops_game_t *g = &node->game;
        g->isEmber = 0;
        snprintf(g->prefix, sizeof(g->prefix), "%s", prefix);
        snprintf(g->sep, sizeof(g->sep), "%s", sep);
        g->ownerMode = (short)ioMode;

        size_t baseLen = len - 4;
        if (baseLen >= sizeof(g->vcdBase))
            baseLen = sizeof(g->vcdBase) - 1;
        memcpy(g->vcdBase, name, baseLen);
        g->vcdBase[baseLen] = '\0';
        snprintf(g->vcdExt, sizeof(g->vcdExt), "%s", name + len - 4);

        snprintf(fullPath, sizeof(fullPath), "%s%s%s", popsDir, sep, name);

        /* Extract startup ID and clean display title (probe once & cache in pops_ids.cfg even on SMB!) */
        if (baseLen > 12 && name[11] == '.' && popsIsSerial11(name)) {
            for (int k = 0; k < 11; k++)
                g->startup[k] = (char)toupper((unsigned char)name[k]);
            g->startup[11] = '\0';
            snprintf(g->title, sizeof(g->title), "%s", g->vcdBase + 12);
        } else {
            snprintf(g->title, sizeof(g->title), "%s", g->vcdBase);
            const char *cachedId = NULL;
            char cacheKey[32];
            snprintf(cacheKey, sizeof(cacheKey), "%.31s", g->vcdBase);
            if (idCache && configGetStr(idCache, cacheKey, &cachedId) && cachedId && *cachedId) {
                snprintf(g->startup, sizeof(g->startup), "%s", cachedId);
            } else if (popsProbeVcdSerial(fullPath, g->startup, sizeof(g->startup))) {
                if (idCache) {
                    configSetStr(idCache, cacheKey, g->startup);
                    cacheModified = 1;
                }
            } else {
                snprintf(g->startup, sizeof(g->startup), "%s", g->vcdBase);
            }
        }

        struct stat st;
        if (stat(fullPath, &st) == 0 && st.st_size > 0)
            g->sizeMB = (int)(st.st_size >> 20);

        node->next = ctx->head;
        ctx->head = node;
        ctx->count++;
        free(fn);
    }

    while (fhead != NULL) {
        struct pops_fname_node *fn = fhead;
        fhead = fhead->next;
        free(fn);
    }

    if (idCache) {
        if (cacheModified)
            configWrite(idCache);
        configFree(idCache);
    }
}

void popsInit(item_list_t *itemList)
{
    LOG("POPSSUPPORT Init\n");
    popsForceUpdate = 1;
    configGetInt(configGetByType(CONFIG_OPL), "app_frames_delay", &popsItemList.delay);
    popsList = NULL;
    popsItemCount = 0;
    popsItemList.enabled = 1;
}

item_list_t *popsGetObject(int initOnly)
{
    if (initOnly && !popsItemList.enabled)
        return NULL;
    return &popsItemList;
}

const char *popsGetItemPrefix(int id)
{
    if (popsList && id >= 0 && id < popsItemCount)
        return popsList[id].prefix;
    return popsFallbackPrefix;
}

int popsIsItemEmber(int id)
{
    if (popsList && id >= 0 && id < popsItemCount)
        return popsList[id].isEmber ? 1 : 0;
    return 0;
}

static int popsEmberProbeFile(const char *path, int isSmb)
{
    if (isSmb) {
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd >= 0) {
            fileXioClose(fd);
            return 1;
        }
        return 0;
    }
    return popsFileExists(path);
}

int popsGetEmberGameInfo(int id, char *outEmberDir, size_t dirSz, char *outSep, size_t sepSz,
                         int *outOwnerMode, char *outGameFolder, size_t folderSz,
                         int *outHasMultiDisc, int *outHasCheats)
{
    if (!popsList || id < 0 || id >= popsItemCount || !popsList[id].isEmber)
        return 0;
    pops_game_t *g = &popsList[id];
    if (outEmberDir && dirSz)
        snprintf(outEmberDir, dirSz, "%s", g->emberDir);
    if (outSep && sepSz)
        snprintf(outSep, sepSz, "%s", g->sep);
    if (outOwnerMode)
        *outOwnerMode = g->ownerMode;
    if (outGameFolder && folderSz)
        snprintf(outGameFolder, folderSz, "%s", g->vcdBase);

    if ((outHasMultiDisc || outHasCheats) && !g->flagsChecked) {
        g->flagsChecked = 1;
        int isSmb = (g->ownerMode == ETH_MODE);
        char s = g->sep[0] ? g->sep[0] : '/';
        char p1[256], p2[256];
        snprintf(p1, sizeof(p1), "%s%cgames%c%s%cDiscs.txt", g->emberDir, s, s, g->vcdBase, s);
        snprintf(p2, sizeof(p2), "%s%cgames%c%s%cdiscs.txt", g->emberDir, s, s, g->vcdBase, s);
        g->hasMultiDisc = (popsEmberProbeFile(p1, isSmb) || popsEmberProbeFile(p2, isSmb)) ? 1 : 0;
        snprintf(p1, sizeof(p1), "%s%cgames%c%s%cCheats.txt", g->emberDir, s, s, g->vcdBase, s);
        snprintf(p2, sizeof(p2), "%s%cgames%c%s%ccheats.txt", g->emberDir, s, s, g->vcdBase, s);
        g->hasCheats = (popsEmberProbeFile(p1, isSmb) || popsEmberProbeFile(p2, isSmb)) ? 1 : 0;
    }

    if (outHasMultiDisc)
        *outHasMultiDisc = g->hasMultiDisc;
    if (outHasCheats)
        *outHasCheats = g->hasCheats;
    return 1;
}

static char *popsGetPrefix(item_list_t *itemList)
{
    return popsFallbackPrefix;
}

static int popsNeedsUpdate(item_list_t *itemList)
{
    int update = 0;
    if (popsForceUpdate) {
        popsForceUpdate = 0;
        update = 1;
    }
    if (oplShouldPopsUpdate())
        update = 1;
    return update;
}

static int popsUpdateItemList(item_list_t *itemList)
{
    struct pops_scan_ctx ctx = {NULL, 0};
    popsFreeList();
    popsFallbackPrefix[0] = '\0';

    oplScanPopsDevices(&popsScanDeviceCallback, &ctx);

    if (!popsFallbackPrefix[0])
        strcpy(popsFallbackPrefix, "mass0:/");

    if (ctx.count > 0) {
        popsList = (pops_game_t *)malloc((size_t)ctx.count * sizeof(pops_game_t));
        if (popsList) {
            popsItemCount = ctx.count;
            struct pops_linked *cur = ctx.head;
            for (int i = 0; cur != NULL; i++) {
                memcpy(&popsList[ctx.count - 1 - i], &cur->game, sizeof(pops_game_t));
                struct pops_linked *nxt = cur->next;
                free(cur);
                cur = nxt;
            }
        } else {
            struct pops_linked *cur = ctx.head;
            while (cur) {
                struct pops_linked *nxt = cur->next;
                free(cur);
                cur = nxt;
            }
        }
    }

    LOG("POPSSUPPORT %d PS1 games loaded (Ember + POPS)\n", popsItemCount);
    return popsItemCount;
}

static int popsGetItemCount(item_list_t *itemList)
{
    return popsItemCount;
}

static char *popsGetItemName(item_list_t *itemList, int id)
{
    return popsList[id].title;
}

static int popsGetItemNameLength(item_list_t *itemList, int id)
{
    return 100;
}

static char *popsGetItemStartup(item_list_t *itemList, int id)
{
    return popsList[id].startup;
}

static void popsDeleteItem(item_list_t *itemList, int id)
{
    if (!popsList || id < 0 || id >= popsItemCount)
        return;
    /* Protect Ember game folders (which also hold MC1.vmc/MC2.vmc saves) from accidental single-click delete */
    if (popsList[id].isEmber)
        return;
    char path[256];
    snprintf(path, sizeof(path), "%sPOPS%s%s%s", popsList[id].prefix, popsList[id].sep, popsList[id].vcdBase, popsList[id].vcdExt);
    unlink(path);
    popsForceUpdate = 1;
}

static void popsRenameItem(item_list_t *itemList, int id, char *newName)
{
    if (!popsList || id < 0 || id >= popsItemCount || !newName || !*newName)
        return;
    pops_game_t *g = &popsList[id];
    if (g->isEmber) {
        char oldPath[256], newPath[256];
        snprintf(oldPath, sizeof(oldPath), "%s%sgames%s%s", g->emberDir, g->sep, g->sep, g->vcdBase);
        snprintf(newPath, sizeof(newPath), "%s%sgames%s%s", g->emberDir, g->sep, g->sep, newName);
        rename(oldPath, newPath);
        popsForceUpdate = 1;
        return;
    }
    char oldPath[256], newPath[256];
    snprintf(oldPath, sizeof(oldPath), "%sPOPS%s%s%s", g->prefix, g->sep, g->vcdBase, g->vcdExt);
    if (strlen(g->vcdBase) > 12 && g->vcdBase[11] == '.' && popsIsSerial11(g->vcdBase))
        snprintf(newPath, sizeof(newPath), "%sPOPS%s%.11s.%s%s", g->prefix, g->sep, g->vcdBase, newName, g->vcdExt);
    else
        snprintf(newPath, sizeof(newPath), "%sPOPS%s%s%s", g->prefix, g->sep, newName, g->vcdExt);
    rename(oldPath, newPath);
    popsForceUpdate = 1;
}

static void popsLaunchEmber(int id)
{
    char emberDir[128], emberElf[32], sep[2], gameFolder[128], gameArg[224], title[128], startup[64];
    short ownerMode = popsList[id].ownerMode;

    snprintf(emberDir, sizeof(emberDir), "%s", popsList[id].emberDir);
    snprintf(emberElf, sizeof(emberElf), "%s", popsList[id].emberElf);
    snprintf(sep, sizeof(sep), "%s", popsList[id].sep);
    snprintf(gameFolder, sizeof(gameFolder), "%s", popsList[id].vcdBase);
    snprintf(title, sizeof(title), "%s", popsList[id].title);
    snprintf(startup, sizeof(startup), "%s", popsList[id].startup);
    snprintf(gameArg, sizeof(gameArg), "%s", gameFolder);

    /* Validate ember.elf exists before tearing down GUI */
    char elfPath[256];
    snprintf(elfPath, sizeof(elfPath), "%s%s%s", emberDir, sep, emberElf);
    if (!popsEmberProbeFile(elfPath, ownerMode == ETH_MODE)) {
        char altElf[256];
        snprintf(altElf, sizeof(altElf), "%s%sEMBER.ELF", emberDir, sep);
        if (popsEmberProbeFile(altElf, ownerMode == ETH_MODE)) {
            snprintf(elfPath, sizeof(elfPath), "%s", altElf);
        } else {
            keepcaseBox3DEndDirectLaunch();
            char msg[256];
            snprintf(msg, sizeof(msg), popsIsPt()
                ? "Ember: ember.elf não encontrado em %s."
                : "Ember: ember.elf not found in %s.", emberDir);
            guiMsgBox(msg, 0, NULL);
            return;
        }
    }

    /* Validate bios.bin exists beside ember.elf so user gets a clear message instead of BIOS drop */
    char biosPath[256], biosPathUp[256];
    snprintf(biosPath, sizeof(biosPath), "%s%sbios.bin", emberDir, sep);
    snprintf(biosPathUp, sizeof(biosPathUp), "%s%sBIOS.BIN", emberDir, sep);
    if (!popsEmberProbeFile(biosPath, ownerMode == ETH_MODE) && !popsEmberProbeFile(biosPathUp, ownerMode == ETH_MODE)) {
        keepcaseBox3DEndDirectLaunch();
        char msg[256];
        snprintf(msg, sizeof(msg), popsIsPt()
            ? "Ember: bios.bin não encontrado em %s. Copie sua BIOS de PS1 como bios.bin."
            : "Ember: bios.bin not found in %s. Copy your PS1 BIOS as bios.bin.", emberDir);
        guiMsgBox(msg, 0, NULL);
        return;
    }

    /* Multi-Disc Picker when Discs.txt is present in the Ember game folder */
    if (!emberUIPickDiscIfMulti(emberDir, sep, gameFolder, title, gameArg, sizeof(gameArg))) {
        keepcaseBox3DEndDirectLaunch();
        return;
    }

    if (gRememberLastPlayed) {
        configSetStr(configGetByType(CONFIG_LAST), "last_played", startup);
        saveConfig(CONFIG_LAST, 0);
    }

    /* Resolve USB / BT PADEMU settings BEFORE deinit() while USB controller snapshots are live */
    int usePadEmu = 0;
    int isBtPadEmu = 0;
    u32 packedPadSettings = 0;
    u32 padMacroSettings = 0;
#ifdef PADEMU
    {
        int enablePadEmu = 1;
        int padEmuSettings = 0x00030300; /* Plug & Play default: USB, ports 1 & 2, vibration ON */
        int padEmuManualGlobal = 0;
        unsigned usbPref = 0;
        config_set_t *configGame = configGetByType(CONFIG_GAME);

        if (configGame && configGetInt(configGame, "$PadEmuManual", &padEmuManualGlobal) && padEmuManualGlobal) {
            enablePadEmu = 0;
            padEmuSettings = 0;
            configGetInt(configGame, CONFIG_ITEM_ENABLEPADEMU, &enablePadEmu);
            configGetInt(configGame, CONFIG_ITEM_PADEMUSETTINGS, &padEmuSettings);
            usbPref = (enablePadEmu && !(padEmuSettings & 0xFF)) ? usbPlayersResolveForLaunch() : 0;
        } else {
            usbPref = usbPlayersResolveForLaunch();
            if (!usbPref)
                padEmuSettings = 0x00030000 | (usbPlayersAutoMask() << 8);
        }

        if (configGame) {
            int macroVal = 0;
            if (configGetInt(configGame, CONFIG_ITEM_PADMACROSETTINGS, &macroVal))
                padMacroSettings = (u32)macroVal;
        }

        isBtPadEmu = (padEmuSettings & 0xFF) != 0;
        packedPadSettings = usbPlayerPack((unsigned int)(padEmuSettings >> 8), usbPref, !isBtPadEmu);
        packedPadSettings &= 0x00FFFFFFu; /* byte 3 (vmc) = 0 -> pademu installs its own sio2man hook */

        /* Enable PADEMU whenever enabled and at least one port/player or BT mode is active */
        if (enablePadEmu && (isBtPadEmu || (packedPadSettings & 0x0Fu) != 0 || usbPref != 0))
            usePadEmu = 1;
    }
#endif

    char partition[128] = "";
    if (ownerMode == HDD_MODE)
        snprintf(partition, sizeof(partition), "%s:", gOPLPart);

    int bdmDevType = oplGetBdmDeviceType(ownerMode);

    /* Full GUI teardown without stopping USB mass storage (USBMASS_DEVCTL_STOP_ALL) or DEV9 (DDIOC_OFF);
     * sysLaunchEmberElf performs a clean IOP reset + loads clean storage & usb_pademu right before NoReset ELF boot. */
    deinit(UNMOUNT_EXCEPTION, IO_MODE_SELECTED_ALL);
    sysLaunchEmberElf(elfPath, gameArg, ownerMode, bdmDevType, partition,
                      usePadEmu, isBtPadEmu, packedPadSettings, padMacroSettings);
}

static void popsLaunchItem(item_list_t *itemList, int id, config_set_t *configSet)
{
    if (!popsList || id < 0 || id >= popsItemCount)
        return;

    if (popsList[id].isEmber) {
        popsLaunchEmber(id);
        return;
    }

    /* Copy needed strings to stack before deinit() frees popsList */
    char prefix[64], sep[2], vcdBase[128], vcdExt[8], startup[64];
    short ownerMode = popsList[id].ownerMode;
    snprintf(prefix, sizeof(prefix), "%s", popsList[id].prefix);
    snprintf(sep, sizeof(sep), "%s", popsList[id].sep);
    snprintf(vcdBase, sizeof(vcdBase), "%s", popsList[id].vcdBase);
    snprintf(vcdExt, sizeof(vcdExt), "%s", popsList[id].vcdExt);
    snprintf(startup, sizeof(startup), "%s", popsList[id].startup);

    if (gRememberLastPlayed) {
        configSetStr(configGetByType(CONFIG_LAST), "last_played", startup);
        saveConfig(CONFIG_LAST, 0);
    }

    char elfPath[256] = "";
    char vcdArg[256] = "";
    int useArg = 0;

    /* 1. Check classic per-game renamed POPStarter ELF (XX.<Game>.ELF / SB.<Game>.ELF / <Game>.ELF) */
    const char *tag = (ownerMode == ETH_MODE) ? "SB." : ((ownerMode == HDD_MODE) ? "" : "XX.");
    char perGameCandidates[4][256];
    snprintf(perGameCandidates[0], sizeof(perGameCandidates[0]), "%sPOPS%s%s%s.ELF", prefix, sep, tag, vcdBase);
    snprintf(perGameCandidates[1], sizeof(perGameCandidates[1]), "mc0:/POPS/%s%s.ELF", tag, vcdBase);
    snprintf(perGameCandidates[2], sizeof(perGameCandidates[2]), "mc1:/POPS/%s%s.ELF", tag, vcdBase);
    snprintf(perGameCandidates[3], sizeof(perGameCandidates[3]), "mass0:/POPS/%s%s.ELF", tag, vcdBase);
    for (int i = 0; i < 4; i++) {
        if (popsFileExists(perGameCandidates[i])) {
            snprintf(elfPath, sizeof(elfPath), "%s", perGameCandidates[i]);
            useArg = 0;
            break;
        }
    }

    /* 2. Check modern single shared POPSTARTER.ELF (zero ELF duplication!) */
    if (!elfPath[0]) {
        char sharedCandidates[6][256];
        int nCand = 0;
        if (ownerMode != ETH_MODE)
            snprintf(sharedCandidates[nCand++], 256, "%sPOPS%sPOPSTARTER.ELF", prefix, sep);
        snprintf(sharedCandidates[nCand++], 256, "mc0:/POPS/POPSTARTER.ELF");
        snprintf(sharedCandidates[nCand++], 256, "mc1:/POPS/POPSTARTER.ELF");
        snprintf(sharedCandidates[nCand++], 256, "mass0:/POPS/POPSTARTER.ELF");
        snprintf(sharedCandidates[nCand++], 256, "mc0:/POPSTARTER/POPSTARTER.ELF");
        if (ownerMode == ETH_MODE)
            snprintf(sharedCandidates[nCand++], 256, "%sPOPS%sPOPSTARTER.ELF", prefix, sep);

        for (int i = 0; i < nCand; i++) {
            if (popsFileExists(sharedCandidates[i])) {
                snprintf(elfPath, sizeof(elfPath), "%s", sharedCandidates[i]);
                useArg = 1;
                break;
            }
        }

        if (useArg) {
            if (ownerMode == ETH_MODE) {
                if (gETHPrefix[0])
                    snprintf(vcdArg, sizeof(vcdArg), "smb0:/%s/POPS/%s%s", gETHPrefix, vcdBase, vcdExt);
                else
                    snprintf(vcdArg, sizeof(vcdArg), "smb0:/POPS/%s%s", vcdBase, vcdExt);
            } else if (ownerMode == HDD_MODE) {
                snprintf(vcdArg, sizeof(vcdArg), "hdd0:__common:pfs:/POPS/%s%s", vcdBase, vcdExt);
            } else {
                snprintf(vcdArg, sizeof(vcdArg), "%sPOPS/%s%s", prefix, vcdBase, vcdExt);
            }
        }
    }

    if (!elfPath[0]) {
        keepcaseBox3DEndDirectLaunch();
        guiMsgBox(popsIsPt()
            ? "POPSTARTER.ELF não encontrado em POPS/ ou mc0:/POPS/."
            : "POPSTARTER.ELF not found in POPS/ or mc0:/POPS/.", 0, NULL);
        return;
    }

    /* Protect against black screen when POPSTARTER.ELF only exists on SMB:
     * deinit() shuts down SMB before LoadELFFromFile runs, so POPSTARTER.ELF must live on MC or USB! */
    if (strncmp(elfPath, "smb", 3) == 0) {
        keepcaseBox3DEndDirectLaunch();
        guiMsgBox(popsIsPt()
            ? "Para jogar PS1 via SMB, copie o POPSTARTER.ELF para mc0:/POPS/ ou mass0:/POPS/ (não pode iniciar direto da rede)."
            : "To play PS1 over SMB, copy POPSTARTER.ELF to mc0:/POPS/ or mass0:/POPS/ (cannot boot ELF directly from SMB).", 0, NULL);
        return;
    }

    int bootMode = oplPath2Mode(elfPath);
    if (bootMode < 0)
        bootMode = APP_MODE;

    char partition[128] = "";
    if (bootMode == HDD_MODE)
        snprintf(partition, sizeof(partition), "%s:", gOPLPart);

    char *argv[1];
    int argc = 0;
    if (useArg && vcdArg[0]) {
        argv[0] = vcdArg;
        argc = 1;
    }

    deinit(UNMOUNT_EXCEPTION, bootMode);
    LoadELFFromFileWithPartition(elfPath, partition, argc, argv);
}

static config_set_t *popsGetConfig(item_list_t *itemList, int id)
{
    pops_game_t *g = &popsList[id];
    char cfgPath[256], sizeStr[24];
    snprintf(cfgPath, sizeof(cfgPath), "%sCFG%s%s.cfg", g->prefix, g->sep, g->startup);
    if (!popsFileExists(cfgPath) && strcmp(g->startup, g->vcdBase) != 0) {
        char altCfg[256];
        snprintf(altCfg, sizeof(altCfg), "%sCFG%s%s.cfg", g->prefix, g->sep, g->vcdBase);
        if (popsFileExists(altCfg))
            snprintf(cfgPath, sizeof(cfgPath), "%s", altCfg);
    }

    config_set_t *config = configAlloc(0, NULL, cfgPath);
    configRead(config);

    configSetStr(config, CONFIG_ITEM_NAME, g->title);
    configSetStr(config, CONFIG_ITEM_LONGNAME, g->title);
    configSetStr(config, CONFIG_ITEM_STARTUP, g->startup);
    configSetStr(config, CONFIG_ITEM_MEDIA, "PS1");
    configSetStr(config, CONFIG_ITEM_FORMAT, g->isEmber ? "EMBER" : "VCD");
    if (g->sizeMB > 0) {
        snprintf(sizeStr, sizeof(sizeStr), "%d MiB", g->sizeMB);
        configSetStr(config, CONFIG_ITEM_SIZE, sizeStr);
    }
    return config;
}

static int popsGetImage(item_list_t *itemList, char *folder, int isRelative, char *value, char *suffix, GSTEXTURE *resultTex, short psm)
{
    char path[256];
    /* Match item by startup so we probe only its own device first (zero unnecessary SMB/USB stalls) */
    for (int i = 0; i < popsItemCount; i++) {
        if (strcmp(popsList[i].startup, value) == 0) {
            const char *pfx = popsList[i].prefix;
            const char *sep = popsList[i].sep;
            snprintf(path, sizeof(path), "%s%s%s%s_%s", pfx, folder, sep, value, suffix);
            if (texDiscoverLoad(resultTex, path, -1) >= 0)
                return 0;

            if (!popsList[i].isEmber) {
                /* Fallback for OPL Manager POPStarter ELF art naming: XX.<vcdBase>.ELF_COV / SB.<vcdBase>.ELF_COV */
                const char *tag = (popsList[i].ownerMode == ETH_MODE) ? "SB." : ((popsList[i].ownerMode == HDD_MODE) ? "" : "XX.");
                snprintf(path, sizeof(path), "%s%s%s%s%s.ELF_%s", pfx, folder, sep, tag, popsList[i].vcdBase, suffix);
                if (texDiscoverLoad(resultTex, path, -1) >= 0)
                    return 0;
            }

            if (strcmp(popsList[i].vcdBase, value) != 0) {
                snprintf(path, sizeof(path), "%s%s%s%s_%s", pfx, folder, sep, popsList[i].vcdBase, suffix);
                if (texDiscoverLoad(resultTex, path, -1) >= 0)
                    return 0;
            }
            return -1;
        }
    }

    snprintf(path, sizeof(path), "%s%s/%s_%s", popsFallbackPrefix, folder, value, suffix);
    return texDiscoverLoad(resultTex, path, -1);
}

static int popsGetTextId(item_list_t *itemList)
{
    return -1; /* Rendered as "PS1" */
}

static int popsGetIconId(item_list_t *itemList)
{
    return CD_MEDIA;
}

static void popsCleanUp(item_list_t *itemList, int exception)
{
    if (popsItemList.enabled) {
        LOG("POPSSUPPORT CleanUp\n");
        popsFreeList();
    }
}

static void popsShutdown(item_list_t *itemList)
{
    if (popsItemList.enabled) {
        LOG("POPSSUPPORT Shutdown\n");
        popsFreeList();
    }
}

static item_list_t popsItemList = {
    POPS_MODE, -1, 0, MODE_FLAG_NO_COMPAT | MODE_FLAG_NO_UPDATE, MENU_MIN_INACTIVE_FRAMES, POPS_MODE_UPDATE_DELAY, NULL, NULL,
    &popsGetTextId, &popsGetPrefix, &popsInit, &popsNeedsUpdate, &popsUpdateItemList,
    &popsGetItemCount, NULL, &popsGetItemName, &popsGetItemNameLength, &popsGetItemStartup,
    &popsDeleteItem, &popsRenameItem, &popsLaunchItem, &popsGetConfig, &popsGetImage,
    &popsCleanUp, &popsShutdown, NULL, &popsGetIconId};
