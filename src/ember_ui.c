#include "include/opl.h"
#include "include/ember_ui.h"
#include "include/modern_ui.h"
#include "include/ethsupport.h"
#include "include/pad.h"
#include "include/gui.h"
#include "include/lang.h"
#include "include/fntsys.h"
#include "include/renderman.h"
#include "include/sound.h"
#include "include/system.h"
#include "include/config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <elf-loader.h>
#include <libmc.h>

static int euIsPt(void)
{
    const char *l = lngGetValue();
    return (l && (strstr(l, "Portug") || strstr(l, "portug") || strstr(l, "PT")));
}

static u64 euRgba(int r, int g, int b, int a) { return GS_SETREG_RGBA(r, g, b, a); }
static u64 euTextTint(u64 c) { return euRgba((c & 255) / 2, ((c >> 8) & 255) / 2, ((c >> 16) & 255) / 2, (c >> 24) & 255); }
static u64 euInk(void)      { return euRgba(242, 244, 248, 128); }
static u64 euMuted(void)    { return euRgba(136, 146, 164, 128); }
static u64 euHairline(void) { return euRgba(34, 38, 46, 128); }

static int euIsSmbPath(const char *path)
{
    return (path && strncmp(path, "smb", 3) == 0);
}

static int euReadAllText(const char *path, char *buf, size_t maxSz)
{
    if (!path || !buf || maxSz < 2)
        return -1;
    buf[0] = '\0';
    if (euIsSmbPath(path)) {
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd < 0)
            return -1;
        int got = fileXioRead(fd, buf, (int)(maxSz - 1));
        fileXioClose(fd);
        if (got < 0)
            return -1;
        buf[got] = '\0';
        return got;
    }
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return -1;
    int got = read(fd, buf, (int)(maxSz - 1));
    close(fd);
    if (got < 0)
        return -1;
    buf[got] = '\0';
    return got;
}

static int euWriteAllText(const char *path, const char *data, size_t len)
{
    if (!path || !data)
        return -1;
    if (euIsSmbPath(path)) {
        int fd = fileXioOpen(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0)
            return -1;
        int wrote = fileXioWrite(fd, (void *)data, (int)len);
        fileXioClose(fd);
        return (wrote == (int)len) ? 0 : -1;
    }
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return -1;
    int wrote = write(fd, data, len);
    close(fd);
    return (wrote == (int)len) ? 0 : -1;
}

static void euRemoveFile(const char *path)
{
    if (!path)
        return;
    if (euIsSmbPath(path))
        fileXioRemove(path);
    else
        remove(path);
}

static int euFileExists(const char *path)
{
    if (!path || !*path)
        return 0;
    if (euIsSmbPath(path)) {
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd >= 0) {
            fileXioClose(fd);
            return 1;
        }
        return 0;
    }
    int fd = open(path, O_RDONLY, 0);
    if (fd >= 0) {
        close(fd);
        return 1;
    }
    return 0;
}

/* ============================================================================
 * 1. EMBER SETTINGS EDITOR (GLOBAL & PER-GAME)
 * ============================================================================ */

typedef struct {
    const char *key;
    const char *labelPt;
    const char *labelEn;
    const char *values[6];
    const char *dispPt[6];
    const char *dispEn[6];
    int count;
    int cur;
} EmberOption;

static void trimSpaces(char *s)
{
    if (!s) return;
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = '\0';
}

static void euLoadOptionsFromText(const char *text, EmberOption *opts, int nOpts, char *unknownBuf, size_t unknownSz)
{
    if (unknownBuf && unknownSz)
        unknownBuf[0] = '\0';
    if (!text || !*text)
        return;

    const char *p = text;
    while (*p) {
        char line[256];
        size_t i = 0;
        while (*p && *p != '\n' && i < sizeof(line) - 1)
            line[i++] = *p++;
        if (*p == '\n') p++;
        line[i] = '\0';
        trimSpaces(line);
        if (!line[0] || line[0] == '#' || line[0] == ';')
            continue;

        char *colon = strchr(line, ':');
        if (!colon)
            continue;
        *colon = '\0';
        char *key = line;
        char *val = colon + 1;
        trimSpaces(key);
        trimSpaces(val);

        int matched = 0;
        for (int k = 0; k < nOpts; k++) {
            if (strcasecmp(key, opts[k].key) == 0) {
                matched = 1;
                for (int v = 0; v < opts[k].count; v++) {
                    if (opts[k].values[v] && strcasecmp(val, opts[k].values[v]) == 0) {
                        opts[k].cur = v;
                        break;
                    }
                }
                break;
            }
        }
        if (!matched && unknownBuf && unknownSz > 0) {
            size_t curLen = strlen(unknownBuf);
            if (curLen + strlen(key) + strlen(val) + 4 < unknownSz)
                snprintf(unknownBuf + curLen, unknownSz - curLen, "%s: %s\n", key, val);
        }
    }
}

static int euSerializeOptions(EmberOption *opts, int nOpts, const char *unknownBuf, int isPerGame, char *out, size_t outSz)
{
    size_t pos = 0;
    int writtenKeys = 0;
    pos += (size_t)snprintf(out + pos, outSz - pos, "# Ember Settings - Ouroboros Loader\n");
    for (int k = 0; k < nOpts; k++) {
        const char *val = opts[k].values[opts[k].cur];
        if (!val || !val[0])
            continue; /* "" = inherit global (per-game) or omit (exit path browser) */
        pos += (size_t)snprintf(out + pos, outSz - pos, "%s: %s\n", opts[k].key, val);
        writtenKeys++;
    }
    if (unknownBuf && unknownBuf[0] && pos + strlen(unknownBuf) + 1 < outSz) {
        strcpy(out + pos, unknownBuf);
        pos += strlen(unknownBuf);
        writtenKeys++;
    }
    (void)isPerGame;
    return writtenKeys;
}

static int euRunOptionsScreen(const char *title, const char *subtitle, EmberOption *opts, int nOpts, int allowCrtPreset)
{
    int sel = 0, scroll = 0;
    int maxVis = 7;
    int pt = euIsPt();
    int btnOk = (gSelectButton == KEY_CIRCLE) ? KEY_CIRCLE : KEY_CROSS;
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    int saved = 0;

    readPads();
    while (1) {
        readPads();
        if (getKey(KEY_UP)) {
            sel = (sel + nOpts - 1) % nOpts;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_DOWN)) {
            sel = (sel + 1) % nOpts;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_LEFT)) {
            opts[sel].cur = (opts[sel].cur + opts[sel].count - 1) % opts[sel].count;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_RIGHT)) {
            opts[sel].cur = (opts[sel].cur + 1) % opts[sel].count;
            sfxPlay(SFX_CURSOR);
        } else if (allowCrtPreset && getKeyOn(KEY_TRIANGLE)) {
            /* 1-click CRT 240p + Physical PS2 Memory Card + debug off + mc0:/BOOT/BOOT.ELF */
            for (int k = 0; k < nOpts; k++) {
                if (strcasecmp(opts[k].key, "display") == 0) opts[k].cur = 0;       /* 240 */
                else if (strcasecmp(opts[k].key, "timing") == 0) opts[k].cur = 0;   /* auto */
                else if (strcasecmp(opts[k].key, "memory card") == 0) opts[k].cur = 0; /* ps2 */
                else if (strcasecmp(opts[k].key, "controller") == 0) opts[k].cur = 0;  /* auto */
                else if (strcasecmp(opts[k].key, "menu") == 0) opts[k].cur = 0;     /* on */
                else if (strcasecmp(opts[k].key, "exit path") == 0) opts[k].cur = 0;/* mc0:/BOOT/BOOT.ELF */
                else if (strcasecmp(opts[k].key, "debug") == 0) opts[k].cur = 0;    /* off */
            }
            sfxPlay(SFX_CONFIRM);
            modernUISetToastMsg(pt ? "Preset CRT 240p + MC PS2 aplicado (aperte X para salvar)"
                                   : "CRT 240p + PS2 MC preset applied (press Confirm to save)", 1);
        } else if (getKeyOn(btnOk)) {
            sfxPlay(SFX_CONFIRM);
            saved = 1;
            break;
        } else if (getKeyOn(btnBack) || getKeyOn(KEY_START)) {
            sfxPlay(SFX_CANCEL);
            saved = 0;
            break;
        }

        if (sel < scroll) scroll = sel;
        if (sel >= scroll + maxVis) scroll = sel - maxVis + 1;

        rmStartFrame();
        modernUIBackground();
        modernUIFormFrame(title);

        if (subtitle && subtitle[0]) {
            modernUILabel(FNT_DEFAULT, 24, 92, 592, subtitle, euTextTint(euMuted()));
        }

        int listTop = (subtitle && subtitle[0]) ? 118 : 98;
        for (int i = 0; i < maxVis && (scroll + i) < nOpts; i++) {
            int idx = scroll + i;
            int y = listTop + i * 44;
            int isSel = (idx == sel);
            modernUIRow(24, y, 592, 38, isSel, 0);

            const char *lbl = pt ? opts[idx].labelPt : opts[idx].labelEn;
            const char *val = pt ? opts[idx].dispPt[opts[idx].cur] : opts[idx].dispEn[opts[idx].cur];

            modernUILabel(FNT_DEFAULT, 40, y + 9, 270, lbl, euTextTint(isSel ? euInk() : euRgba(200, 208, 220, 128)));

            char valBuf[80];
            if (isSel)
                snprintf(valBuf, sizeof(valBuf), "< %s >", val);
            else
                snprintf(valBuf, sizeof(valBuf), "%s", val);
            int vw = fntCalcDimensions(FNT_DEFAULT, valBuf);
            if (vw > 280) vw = 280;
            modernUILabel(FNT_DEFAULT, 600 - vw, y + 9, 286, valBuf,
                          euTextTint(isSel ? modernUIAccentColor(0) : euMuted()));
        }

        if (scroll > 0)
            modernUILabel(FNT_DEFAULT, 622, listTop, 16, "^", euTextTint(modernUIAccentColor(0)));
        if (scroll + maxVis < nOpts)
            modernUILabel(FNT_DEFAULT, 622, listTop + maxVis * 44 - 22, 16, "v", euTextTint(modernUIAccentColor(0)));

        /* Bottom hints */
        char hint[128];
        if (allowCrtPreset) {
            snprintf(hint, sizeof(hint), pt
                ? "Esq/Dir: Mudar  |  Triângulo: Padrão CRT+PS2  |  %s: Salvar  |  %s: Voltar"
                : "L/R: Change  |  Triangle: CRT+PS2 Preset  |  %s: Save  |  %s: Back",
                (gSelectButton == KEY_CIRCLE) ? "O" : "X",
                (gSelectButton == KEY_CIRCLE) ? "X" : "O");
        } else {
            snprintf(hint, sizeof(hint), pt
                ? "Esq/Dir: Alterar   |   %s: Salvar   |   %s: Cancelar"
                : "Left/Right: Change   |   %s: Save   |   %s: Cancel",
                (gSelectButton == KEY_CIRCLE) ? "O" : "X",
                (gSelectButton == KEY_CIRCLE) ? "X" : "O");
        }
        int hw = fntCalcDimensions(FNT_DEFAULT, hint);
        if (hw > 620) hw = 620;
        modernUILabel(FNT_DEFAULT, (640 - hw) / 2, 450, 624, hint, euTextTint(euMuted()));

        modernUIDrawToast();
        rmEndFrame();
    }
    readPads();
    return saved;
}

static int euCollectEmberDirs(char dirs[4][128], char seps[4])
{
    static const char *probes[] = {
        "mass0:/EMBER", "mass0:/Ember", "mass0:/ember",
        "mass1:/EMBER", "mass1:/Ember",
        "smb0:\\EMBER", "smb0:\\Ember",
        "pfs0:/EMBER", "mc0:/EMBER",
        NULL
    };
    int count = 0;
    for (int i = 0; probes[i] && count < 4; i++) {
        if (strncmp(probes[i], "smb", 3) == 0 && gNetworkStartup != 0)
            continue;
        char sep = (strncmp(probes[i], "smb", 3) == 0) ? '\\' : '/';
        char elf1[160], elf2[160];
        snprintf(elf1, sizeof(elf1), "%s%cember.elf", probes[i], sep);
        snprintf(elf2, sizeof(elf2), "%s%cEMBER.ELF", probes[i], sep);
        if (euFileExists(elf1) || euFileExists(elf2)) {
            /* Avoid duplicates on same device */
            int dup = 0;
            for (int j = 0; j < count; j++) {
                if (strncmp(dirs[j], probes[i], 5) == 0) {
                    dup = 1;
                    break;
                }
            }
            if (!dup) {
                snprintf(dirs[count], 128, "%s", probes[i]);
                seps[count] = sep;
                count++;
            }
        }
    }
    return count;
}

void emberUIEditGlobalSettings(void)
{
    int pt = euIsPt();
    char dirs[4][128];
    char seps[4];
    int nDirs = euCollectEmberDirs(dirs, seps);
    if (nDirs == 0) {
        guiMsgBox(pt
            ? "Ember não encontrado!\nColoque EMBER/ember.elf no USB (mass0:/) ou SMB."
            : "Ember not found!\nPlace EMBER/ember.elf on USB (mass0:/) or SMB.", 0, NULL);
        return;
    }

    EmberOption opts[11] = {
        { "display", "Resolução de Vídeo", "Video Output",
          {"240", "480", "480p", NULL, NULL, NULL},
          {"240p (TV CRT)", "480i (Padrão)", "480p (Componente/HDMI)", NULL, NULL, NULL},
          {"240p (CRT TV)", "480i (Default)", "480p (Component/HDMI)", NULL, NULL, NULL}, 3, 0 },
        { "timing", "Temporização (Hz)", "Timing (Hz)",
          {"auto", "ntsc", "pal", NULL, NULL, NULL},
          {"Auto (Região do Disco)", "NTSC (60Hz)", "PAL (50Hz)", NULL, NULL, NULL},
          {"Auto (Disc Region)", "NTSC (60Hz)", "PAL (50Hz)", NULL, NULL, NULL}, 3, 0 },
        { "memory card", "Memory Card", "Memory Card",
          {"ps2", "vmc", "ps1", "mmce", NULL, NULL},
          {"PS2 Físico (mc0/mc1)", "VMC (por jogo)", "PS1 Físico", "MMCE (SD2PSX)", NULL, NULL},
          {"Real PS2 Card", "VMC (per game)", "Real PS1 Card", "MMCE (SD2PSX)", NULL, NULL}, 4, 0 },
        { "controller", "Modo do Controle", "Controller Mode",
          {"auto", "analog", "d2a", NULL, NULL, NULL},
          {"Auto (DualShock)", "Analógico Ligado", "D2A (Analógico = D-Pad)", NULL, NULL, NULL},
          {"Auto (DualShock)", "Analog On", "D2A (Stick = D-Pad)", NULL, NULL, NULL}, 3, 0 },
        { "shading", "Profundidade de Cor", "Color Shading",
          {"15", "24", "24d", NULL, NULL, NULL},
          {"15-bit (PS1 Autêntico)", "24-bit (Suave)", "24d (24-bit Escuro)", NULL, NULL, NULL},
          {"15-bit (PS1 Native)", "24-bit (Smooth)", "24d (Dark 24-bit)", NULL, NULL, NULL}, 3, 0 },
        { "dither", "Dithering PS1", "PS1 Dithering",
          {"on", "off", NULL, NULL, NULL, NULL},
          {"Ligado", "Desligado (Suave)", NULL, NULL, NULL, NULL},
          {"On", "Off (Smooth)", NULL, NULL, NULL, NULL}, 2, 0 },
        { "deinterlace", "Desentrelaçar (480p)", "Deinterlace (480p)",
          {"blend", "weave", "progressive", NULL, NULL, NULL},
          {"Blend (Padrão)", "Weave", "Progressivo (Nítido)", NULL, NULL, NULL},
          {"Blend (Default)", "Weave", "Progressive (Sharp)", NULL, NULL, NULL}, 3, 0 },
        { "deflicker", "Filtro Deflicker (480i)", "Deflicker (480i)",
          {"off", "on", NULL, NULL, NULL, NULL},
          {"Desligado", "Ligado", NULL, NULL, NULL, NULL},
          {"Off", "On", NULL, NULL, NULL, NULL}, 2, 0 },
        { "menu", "Menu no Jogo", "In-Game Menu",
          {"on", "alt", "off", NULL, NULL, NULL},
          {"Padrão (L1+L2+R1+R2+SEL+STA)", "Alternativo (L2+R2+STA+Dir)", "Desativado", NULL, NULL, NULL},
          {"Default (L1+L2+R1+R2+SEL+STA)", "Alt (L2+R2+STA+Right)", "Off", NULL, NULL, NULL}, 3, 0 },
        { "exit path", "Ao Sair do Jogo", "Exit Game Path",
          {"mc0:/BOOT/BOOT.ELF", "mass:/APPS/OUROBOROS_1.2_EMBER/OUROBOROS_1.2_EMBER_TEST.ELF", "", NULL, NULL, NULL},
          {"Ouroboros (mc0:/BOOT/BOOT.ELF)", "Ouroboros USB (mass:/APPS/...)", "Browser do PS2", NULL, NULL, NULL},
          {"Ouroboros (mc0:/BOOT/BOOT.ELF)", "Ouroboros USB (mass:/APPS/...)", "PS2 Browser", NULL, NULL, NULL}, 3, 0 },
        { "debug", "Log de Inicialização", "Startup Debug Log",
          {"off", "on", NULL, NULL, NULL, NULL},
          {"Desligado", "Ligado (Tela de Texto)", NULL, NULL, NULL, NULL},
          {"Off", "On (Text Log)", NULL, NULL, NULL, NULL}, 2, 0 }
    };

    char rawText[2048];
    char unknownBuf[512];
    char firstPath[160];
    snprintf(firstPath, sizeof(firstPath), "%s%csettings.txt", dirs[0], seps[0]);
    if (euReadAllText(firstPath, rawText, sizeof(rawText)) >= 0)
        euLoadOptionsFromText(rawText, opts, 11, unknownBuf, sizeof(unknownBuf));
    else
        unknownBuf[0] = '\0';

    char sub[128];
    if (nDirs == 1)
        snprintf(sub, sizeof(sub), "%s: %s%csettings.txt", pt ? "Arquivo" : "File", dirs[0], seps[0]);
    else
        snprintf(sub, sizeof(sub), pt ? "Sincroniza %d pastas EMBER (ex: %s)" : "Syncs %d EMBER folders (e.g. %s)", nDirs, dirs[0]);

    if (euRunOptionsScreen(pt ? "Configurações do Ember (PS1)" : "Ember Settings (PS1)", sub, opts, 11, 1)) {
        char outText[2048];
        euSerializeOptions(opts, 11, unknownBuf, 0, outText, sizeof(outText));
        int okCount = 0;
        for (int i = 0; i < nDirs; i++) {
            char spath[160];
            snprintf(spath, sizeof(spath), "%s%csettings.txt", dirs[i], seps[i]);
            if (euWriteAllText(spath, outText, strlen(outText)) == 0)
                okCount++;
        }
        if (okCount > 0)
            modernUISetToastMsg(pt ? "Configurações do Ember salvas!" : "Ember settings saved!", 1);
        else
            modernUISetToastMsg(pt ? "Erro ao salvar settings.txt (somente leitura?)" : "Failed to save settings.txt (read-only?)", 0);
    }
}

void emberUIEditGameSettings(const char *emberDir, const char *sep, int ownerMode, const char *gameFolder, const char *title)
{
    (void)ownerMode;
    if (!emberDir || !gameFolder)
        return;
    int pt = euIsPt();
    char s = (sep && sep[0]) ? sep[0] : '/';
    char cfgPath[256];
    snprintf(cfgPath, sizeof(cfgPath), "%s%cgames%c%s%csettings.txt", emberDir, s, s, gameFolder, s);

    EmberOption opts[8] = {
        { "timing", "Temporização (Hz)", "Timing (Hz)",
          {"", "auto", "ntsc", "pal", NULL, NULL},
          {"Herdar Global", "Auto", "NTSC (60Hz)", "PAL (50Hz)", NULL, NULL},
          {"Inherit Global", "Auto", "NTSC (60Hz)", "PAL (50Hz)", NULL, NULL}, 4, 0 },
        { "controller", "Modo do Controle", "Controller Mode",
          {"", "auto", "analog", "d2a", NULL, NULL},
          {"Herdar Global", "Auto (DualShock)", "Analógico Ligado", "D2A (Analógico = D-Pad)", NULL, NULL},
          {"Inherit Global", "Auto (DualShock)", "Analog On", "D2A (Stick = D-Pad)", NULL, NULL}, 4, 0 },
        { "memory card", "Memory Card", "Memory Card",
          {"", "ps2", "vmc", "ps1", "mmce", NULL},
          {"Herdar Global", "PS2 Físico", "VMC (por jogo)", "PS1 Físico", "MMCE", NULL},
          {"Inherit Global", "Real PS2 Card", "VMC (per game)", "Real PS1 Card", "MMCE", NULL}, 5, 0 },
        { "shading", "Profundidade de Cor", "Color Shading",
          {"", "15", "24", "24d", NULL, NULL},
          {"Herdar Global", "15-bit (PS1)", "24-bit (Suave)", "24d (24-bit Escuro)", NULL, NULL},
          {"Inherit Global", "15-bit (PS1)", "24-bit (Smooth)", "24d (Dark 24-bit)", NULL, NULL}, 4, 0 },
        { "dither", "Dithering PS1", "PS1 Dithering",
          {"", "on", "off", NULL, NULL, NULL},
          {"Herdar Global", "Ligado", "Desligado", NULL, NULL, NULL},
          {"Inherit Global", "On", "Off", NULL, NULL, NULL}, 3, 0 },
        { "deinterlace", "Desentrelaçar (480p)", "Deinterlace (480p)",
          {"", "blend", "weave", "progressive", NULL, NULL},
          {"Herdar Global", "Blend", "Weave", "Progressivo", NULL, NULL},
          {"Inherit Global", "Blend", "Weave", "Progressive", NULL, NULL}, 4, 0 },
        { "deflicker", "Filtro Deflicker", "Deflicker",
          {"", "off", "on", NULL, NULL, NULL},
          {"Herdar Global", "Desligado", "Ligado", NULL, NULL, NULL},
          {"Inherit Global", "Off", "On", NULL, NULL, NULL}, 3, 0 },
        { "menu", "Menu no Jogo", "In-Game Menu",
          {"", "on", "alt", "off", NULL, NULL},
          {"Herdar Global", "Padrão", "Alternativo (L2+R2+STA+Dir)", "Desativado", NULL, NULL},
          {"Inherit Global", "Default", "Alt (L2+R2+STA+Right)", "Off", NULL, NULL}, 4, 0 }
    };

    char rawText[2048];
    char unknownBuf[512];
    if (euReadAllText(cfgPath, rawText, sizeof(rawText)) >= 0)
        euLoadOptionsFromText(rawText, opts, 8, unknownBuf, sizeof(unknownBuf));
    else
        unknownBuf[0] = '\0';

    char head[128];
    snprintf(head, sizeof(head), pt ? "Ember: %.48s" : "Ember: %.48s", title ? title : gameFolder);

    if (euRunOptionsScreen(head, pt ? "Ajustes individuais deste jogo (sobrescreve o global)" : "Per-game overrides (overrides global settings)", opts, 8, 0)) {
        char outText[2048];
        int written = euSerializeOptions(opts, 8, unknownBuf, 1, outText, sizeof(outText));
        if (written == 0) {
            euRemoveFile(cfgPath);
            modernUISetToastMsg(pt ? "Jogo voltou ao padrão global do Ember" : "Game reset to global Ember settings", 1);
        } else if (euWriteAllText(cfgPath, outText, strlen(outText)) == 0) {
            modernUISetToastMsg(pt ? "Configurações do jogo salvas!" : "Per-game Ember settings saved!", 1);
        } else {
            modernUISetToastMsg(pt ? "Erro ao salvar (pasta somente leitura?)" : "Save failed (read-only share?)", 0);
        }
    }
}

/* ============================================================================
 * 2. BUILT-IN BOOT.ELF UPDATER (SMB + USB -> mc0:/BOOT/BOOT.ELF)
 * ============================================================================ */

static int gMc1FreeCached = -2; /* -2 = unqueried, -1 = missing, >=0 = free KB */

static void drawUpdaterFrame(const char *title, const char *stepMsg, const char *detail, int pct, int isError, int isDone)
{
    rmStartFrame();
    modernUIBackground();
    modernUIFormFrame(title);

    modernUIPanel(40, 128, 560, 210);
    u64 barCol = isError ? euRgba(224, 68, 72, 128) : (isDone ? euRgba(48, 204, 114, 128) : modernUIAccentColor(0));
    rmDrawRect(40, 138, 4, 190, barCol);

    modernUILabel(FNT_DEFAULT, 62, 152, 516, stepMsg ? stepMsg : "", euTextTint(euInk()));
    if (detail && detail[0])
        modernUIWrappedLabel(FNT_DEFAULT, 62, 184, 516, detail, euTextTint(euMuted()), 1);

    /* Progress bar */
    if (pct >= 0) {
        if (pct > 100) pct = 100;
        modernUIRoundedRect(62, 266, 516, 18, 6, euRgba(26, 30, 38, 128));
        int fillW = (516 * pct) / 100;
        if (fillW >= 12)
            modernUIRoundedRect(62, 266, fillW, 18, 6, barCol);
        else if (fillW > 0)
            rmDrawRect(62, 266, fillW, 18, barCol);

        char ptxt[32];
        snprintf(ptxt, sizeof(ptxt), "%d%%", pct);
        int pw = fntCalcDimensions(FNT_DEFAULT, ptxt);
        modernUILabel(FNT_DEFAULT, 62 + (516 - pw) / 2, 294, 100, ptxt, euTextTint(euInk()));
    }

    rmEndFrame();
}

static int euProbeElfFile(const char *path, size_t *outSize)
{
    if (!path) return 0;
    if (euIsSmbPath(path)) {
        if (gNetworkStartup != 0)
            return 0;
        int fd = fileXioOpen(path, O_RDONLY, 0);
        if (fd < 0)
            return 0;
        int sz = fileXioLseek(fd, 0, SEEK_END);
        fileXioClose(fd);
        if (sz >= (100 * 1024) && sz <= (6 * 1024 * 1024)) {
            if (outSize) *outSize = (size_t)sz;
            return 1;
        }
        return 0;
    }
    struct stat st;
    if (stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= (100 * 1024) && st.st_size <= (6 * 1024 * 1024)) {
        if (outSize) *outSize = (size_t)st.st_size;
        return 1;
    }
    return 0;
}

void ouroborosRunBootUpdater(void)
{
    int pt = euIsPt();
    const char *title = pt ? "Atualizar Ouroboros (mc0:/BOOT/BOOT.ELF)" : "Update Ouroboros (mc0:/BOOT/BOOT.ELF)";
    char srcPath[256] = "";
    size_t elfSize = 0;

    static const char *smbCandidates[] = {
        "smb0:\\OUROBOROS_UPDATE.ELF",
        "smb0:\\OUROBOROS.ELF",
        "smb0:\\OUROBOROS_1.2.ELF",
        "smb0:\\APPS\\OUROBOROS_1.2_EMBER\\OUROBOROS_1.2_EMBER_TEST.ELF",
        "smb0:\\OPNPS2LD.ELF",
        NULL
    };
    static const char *usbRelCandidates[] = {
        "OUROBOROS_UPDATE.ELF",
        "OUROBOROS.ELF",
        "OUROBOROS_1.2.ELF",
        "APPS/OUROBOROS_1.2_EMBER/OUROBOROS_1.2_EMBER_TEST.ELF",
        "APPS/OUROBOROS/OUROBOROS.ELF",
        "OPNPS2LD.ELF",
        NULL
    };

    drawUpdaterFrame(title, pt ? "Procurando nova versão no SMB e USB..." : "Searching SMB and USB for new ELF...", "", 5, 0, 0);

    int found = 0;
    /* 1. Check SMB share first if connected (update directly from PC without removing USB!) */
    if (gNetworkStartup == 0) {
        for (int i = 0; smbCandidates[i] && !found; i++) {
            if (euProbeElfFile(smbCandidates[i], &elfSize)) {
                snprintf(srcPath, sizeof(srcPath), "%s", smbCandidates[i]);
                found = 1;
            }
        }
    }
    /* 2. Check USB mass0: and mass1: */
    for (int u = 0; u < 2 && !found; u++) {
        for (int i = 0; usbRelCandidates[i] && !found; i++) {
            char probe[256];
            snprintf(probe, sizeof(probe), "mass%d:/%s", u, usbRelCandidates[i]);
            if (euProbeElfFile(probe, &elfSize)) {
                snprintf(srcPath, sizeof(srcPath), "%s", probe);
                found = 1;
            }
        }
    }

    if (!found) {
        guiMsgBox(pt
            ? "Nenhum arquivo ELF encontrado!\nColoque OUROBOROS.ELF na raiz do SMB ou USB\n(ou em APPS/OUROBOROS_1.2_EMBER/)."
            : "No update ELF found!\nPlace OUROBOROS.ELF in SMB or USB root\n(or in APPS/OUROBOROS_1.2_EMBER/).", 0, NULL);
        return;
    }

    char confirmMsg[320];
    snprintf(confirmMsg, sizeof(confirmMsg), pt
        ? "Encontrado (%u KB):\n%s\n\nSubstituir mc0:/BOOT/BOOT.ELF agora?"
        : "Found (%u KB):\n%s\n\nReplace mc0:/BOOT/BOOT.ELF now?",
        (unsigned)(elfSize / 1024), srcPath);
    if (!guiMsgBox(confirmMsg, 1, NULL))
        return;

    /* Step 1: Read entire ELF into EE RAM BEFORE touching mc0:/BOOT/BOOT.ELF */
    unsigned char *buf = (unsigned char *)malloc(elfSize);
    if (!buf) {
        guiMsgBox(pt ? "Sem memória RAM suficiente para carregar o ELF." : "Not enough RAM to buffer ELF.", 0, NULL);
        return;
    }

    int isSmb = euIsSmbPath(srcPath);
    int fdIn = isSmb ? fileXioOpen(srcPath, O_RDONLY, 0) : open(srcPath, O_RDONLY, 0);
    if (fdIn < 0) {
        free(buf);
        guiMsgBox(pt ? "Erro ao abrir o arquivo de origem." : "Failed to open source ELF.", 0, NULL);
        return;
    }

    size_t gotTotal = 0;
    const size_t chunk = 32768;
    int lastPct = -1;
    while (gotTotal < elfSize) {
        size_t want = elfSize - gotTotal;
        if (want > chunk) want = chunk;
        int got = isSmb ? fileXioRead(fdIn, buf + gotTotal, (int)want) : read(fdIn, buf + gotTotal, want);
        if (got <= 0)
            break;
        gotTotal += (size_t)got;
        int pct = (int)((gotTotal * 40) / elfSize);
        if (pct != lastPct) {
            lastPct = pct;
            drawUpdaterFrame(title, pt ? "[1/3] Lendo e validando ELF na RAM..." : "[1/3] Reading and validating ELF...", srcPath, pct, 0, 0);
        }
    }
    if (isSmb) fileXioClose(fdIn);
    else close(fdIn);

    if (gotTotal != elfSize || buf[0] != 0x7F || buf[1] != 'E' || buf[2] != 'L' || buf[3] != 'F') {
        free(buf);
        guiMsgBox(pt ? "Arquivo ELF inválido ou leitura incompleta!" : "Invalid ELF header or incomplete read!", 0, NULL);
        return;
    }

    /* Step 2: Write to mc0:/BOOT/BOOT.ELF */
    drawUpdaterFrame(title, pt ? "[2/3] Gravando mc0:/BOOT/BOOT.ELF no MC1..." : "[2/3] Writing mc0:/BOOT/BOOT.ELF to MC1...", srcPath, 42, 0, 0);
    mkdir("mc0:/BOOT", 0777);
    remove("mc0:/BOOT/BOOT.ELF");

    int fdOut = open("mc0:/BOOT/BOOT.ELF", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fdOut < 0) {
        free(buf);
        guiMsgBox(pt ? "Erro ao criar mc0:/BOOT/BOOT.ELF!\nVerifique se o Memory Card 1 está encaixado." : "Failed to create mc0:/BOOT/BOOT.ELF!\nCheck Memory Card slot 1.", 0, NULL);
        return;
    }

    size_t wroteTotal = 0;
    lastPct = -1;
    while (wroteTotal < elfSize) {
        size_t want = elfSize - wroteTotal;
        if (want > chunk) want = chunk;
        int wrote = write(fdOut, buf + wroteTotal, want);
        if (wrote <= 0)
            break;
        wroteTotal += (size_t)wrote;
        int pct = 40 + (int)((wroteTotal * 40) / elfSize);
        if (pct != lastPct) {
            lastPct = pct;
            drawUpdaterFrame(title, pt ? "[2/3] Gravando mc0:/BOOT/BOOT.ELF no MC1..." : "[2/3] Writing mc0:/BOOT/BOOT.ELF to MC1...", srcPath, pct, 0, 0);
        }
    }
    close(fdOut);

    if (wroteTotal != elfSize) {
        free(buf);
        guiMsgBox(pt ? "Gravação incompleta no MC1 (espaço insuficiente?)." : "Incomplete write to MC1 (not enough free space?).", 0, NULL);
        return;
    }

    /* Step 3: Byte-for-byte integrity check */
    unsigned char *vbuf = (unsigned char *)malloc(chunk);
    int fdChk = open("mc0:/BOOT/BOOT.ELF", O_RDONLY, 0);
    int mismatch = (!vbuf || fdChk < 0);
    size_t chkTotal = 0;
    lastPct = -1;
    while (!mismatch && chkTotal < elfSize) {
        size_t want = elfSize - chkTotal;
        if (want > chunk) want = chunk;
        int got = read(fdChk, vbuf, want);
        if (got != (int)want || memcmp(vbuf, buf + chkTotal, want) != 0) {
            mismatch = 1;
            break;
        }
        chkTotal += want;
        int pct = 80 + (int)((chkTotal * 20) / elfSize);
        if (pct != lastPct) {
            lastPct = pct;
            drawUpdaterFrame(title, pt ? "[3/3] Verificando integridade byte a byte..." : "[3/3] Verifying byte-for-byte...", srcPath, pct, 0, 0);
        }
    }
    if (fdChk >= 0) close(fdChk);
    free(vbuf);
    free(buf);

    if (mismatch) {
        guiMsgBox(pt ? "Falha na verificação do BOOT.ELF! Tente novamente." : "BOOT.ELF verification failed! Please retry.", 0, NULL);
        return;
    }

    drawUpdaterFrame(title, pt ? "mc0:/BOOT/BOOT.ELF atualizado com sucesso!" : "mc0:/BOOT/BOOT.ELF updated successfully!", srcPath, 100, 0, 1);

    /* Refresh cached MC1 free space on next System tab render */
    gMc1FreeCached = -2;

    if (guiMsgBox(pt
        ? "BOOT.ELF atualizado e verificado com sucesso!\n\nReiniciar no novo Ouroboros agora?"
        : "BOOT.ELF updated and verified successfully!\n\nReboot into the new Ouroboros now?", 1, NULL)) {
        deinit(UNMOUNT_EXCEPTION, IO_MODE_SELECTED_ALL);
        LoadELFFromFile("mc0:/BOOT/BOOT.ELF", 0, NULL);
    }
}

/* ============================================================================
 * 3. INTERACTIVE CRT SCREEN CALIBRATION (X / Y OFFSET + OVERSCAN)
 * ============================================================================ */

void ouroborosCrtCalibrate(void)
{
    int pt = euIsPt();
    int oldX = gXOff, oldY = gYOff, oldOver = gOverscan;
    int btnOk = (gSelectButton == KEY_CIRCLE) ? KEY_CIRCLE : KEY_CROSS;
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    int saved = 0;

    readPads();
    while (1) {
        readPads();
        int changed = 0;

        if (getKey(KEY_LEFT))  { gXOff -= 2; if (gXOff < -120) gXOff = -120; changed = 1; }
        if (getKey(KEY_RIGHT)) { gXOff += 2; if (gXOff >  120) gXOff =  120; changed = 1; }
        if (getKey(KEY_UP))    { gYOff -= 2; if (gYOff < -120) gYOff = -120; changed = 1; }
        if (getKey(KEY_DOWN))  { gYOff += 2; if (gYOff >  120) gYOff =  120; changed = 1; }
        if (getKey(KEY_L1))    { gOverscan += 5; if (gOverscan > 100) gOverscan = 100; changed = 2; }
        if (getKey(KEY_R1))    { gOverscan -= 5; if (gOverscan <   0) gOverscan =   0; changed = 2; }
        if (getKeyOn(KEY_TRIANGLE)) {
            gXOff = 0;
            gYOff = 0;
            gOverscan = 0;
            changed = 2;
            sfxPlay(SFX_CURSOR);
        }

        if (changed) {
            rmSetDisplayOffset(gXOff, gYOff);
            if (changed == 2) {
                rmSetOverscan(gOverscan);
                guiUpdateScreenScale();
            }
        }

        if (getKeyOn(btnOk)) {
            sfxPlay(SFX_CONFIRM);
            saved = 1;
            break;
        }
        if (getKeyOn(btnBack) || getKeyOn(KEY_START)) {
            sfxPlay(SFX_CANCEL);
            gXOff = oldX;
            gYOff = oldY;
            gOverscan = oldOver;
            rmSetDisplayOffset(gXOff, gYOff);
            rmSetOverscan(gOverscan);
            guiUpdateScreenScale();
            break;
        }

        rmStartFrame();
        modernUIBackground();

        /* Crisp edge bounding box & CRT safe-area corner markers */
        u64 acc = modernUIAccentColor(0);
        rmDrawRect(0, 0, 640, 3, acc);
        rmDrawRect(0, 477, 640, 3, acc);
        rmDrawRect(0, 0, 3, 480, acc);
        rmDrawRect(637, 0, 3, 480, acc);

        /* Subtle center cross */
        rmDrawRect(319, 12, 2, 456, euHairline());
        rmDrawRect(12, 239, 616, 2, euHairline());

        /* Corner L-brackets */
        rmDrawRect(12, 12, 36, 3, euInk());
        rmDrawRect(12, 12, 3, 36, euInk());
        rmDrawRect(592, 12, 36, 3, euInk());
        rmDrawRect(625, 12, 3, 36, euInk());
        rmDrawRect(12, 465, 36, 3, euInk());
        rmDrawRect(12, 432, 3, 36, euInk());
        rmDrawRect(592, 465, 36, 3, euInk());
        rmDrawRect(625, 432, 3, 36, euInk());

        /* Center calibration card */
        modernUIPanel(110, 130, 420, 220);
        rmDrawRect(110, 140, 4, 200, acc);

        modernUILabel(FNT_DEFAULT, 132, 148, 380,
                      pt ? "Ajuste de Tela CRT (Posição / Margem)" : "CRT Screen Adjust (Position / Overscan)",
                      euTextTint(euInk()));

        char stats[128];
        snprintf(stats, sizeof(stats), "X: %+d px    |    Y: %+d px    |    Overscan: %d.%d%%",
                 gXOff, gYOff, gOverscan / 10, gOverscan % 10);
        modernUILabel(FNT_DEFAULT, 132, 190, 380, stats, euTextTint(acc));

        modernUILabel(FNT_DEFAULT, 132, 232, 380,
                      pt ? "D-Pad: Mover posição X / Y da tela" : "D-Pad: Move screen X / Y position",
                      euTextTint(euMuted()));
        modernUILabel(FNT_DEFAULT, 132, 256, 380,
                      pt ? "L1 / R1: Aumentar / Diminuir margem (Overscan)" : "L1 / R1: Increase / Decrease Overscan",
                      euTextTint(euMuted()));
        modernUILabel(FNT_DEFAULT, 132, 280, 380,
                      pt ? "Triângulo: Resetar para 0" : "Triangle: Reset to 0",
                      euTextTint(euMuted()));
        modernUILabel(FNT_DEFAULT, 132, 314, 380,
                      pt ? "Confirmar: Salvar   |   Voltar: Cancelar" : "Confirm: Save   |   Back: Cancel",
                      euTextTint(euInk()));

        rmEndFrame();
    }

    if (saved) {
        int ok = (saveConfig(CONFIG_OPL, 0) == 1);
        modernUISetToastMsg(ok
            ? (pt ? "Ajuste de tela CRT salvo!" : "CRT screen adjustment saved!")
            : (pt ? "Ajuste aplicado (salve em Sistema)" : "Applied (save in System menu)"), ok);
    }
    readPads();
}

/* ============================================================================
 * 4. EMBER MULTI-DISC SELECTOR (Discs.txt) & CHEATS MANAGER (Cheats.txt)
 * ============================================================================ */

int emberUIPickDiscIfMulti(const char *emberDir, const char *sep, const char *gameFolder, const char *title,
                           char *outGameArg, size_t outSz)
{
    if (!emberDir || !gameFolder || !outGameArg || outSz < 8)
        return 0;

    snprintf(outGameArg, outSz, "%s", gameFolder);
    char s = (sep && sep[0]) ? sep[0] : '/';
    char dpath[256];
    char raw[2048];
    snprintf(dpath, sizeof(dpath), "%s%cgames%c%s%cDiscs.txt", emberDir, s, s, gameFolder, s);
    if (euReadAllText(dpath, raw, sizeof(raw)) < 0) {
        snprintf(dpath, sizeof(dpath), "%s%cgames%c%s%cdiscs.txt", emberDir, s, s, gameFolder, s);
        if (euReadAllText(dpath, raw, sizeof(raw)) < 0)
            return 1; /* Single-disc game: launch immediately */
    }

    char discs[8][128];
    int nDiscs = 0;
    const char *p = raw;
    while (*p && nDiscs < 8) {
        char line[128];
        size_t i = 0;
        while (*p && *p != '\n' && i < sizeof(line) - 1)
            line[i++] = *p++;
        if (*p == '\n') p++;
        line[i] = '\0';
        trimSpaces(line);
        if (!line[0] || line[0] == '#' || line[0] == ';')
            continue;
        snprintf(discs[nDiscs++], sizeof(discs[0]), "%s", line);
    }

    if (nDiscs <= 1)
        return 1;

    int pt = euIsPt();
    int sel = 0;
    int btnOk = (gSelectButton == KEY_CIRCLE) ? KEY_CIRCLE : KEY_CROSS;
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    char head[128];
    snprintf(head, sizeof(head), pt ? "Selecionar Disco · %.44s" : "Select Disc · %.44s", title ? title : gameFolder);

    readPads();
    while (1) {
        readPads();
        if (getKey(KEY_UP)) {
            sel = (sel + nDiscs - 1) % nDiscs;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_DOWN)) {
            sel = (sel + 1) % nDiscs;
            sfxPlay(SFX_CURSOR);
        } else if (getKeyOn(btnOk)) {
            sfxPlay(SFX_CONFIRM);
            snprintf(outGameArg, outSz, "%s/%s", gameFolder, discs[sel]);
            readPads();
            return 1;
        } else if (getKeyOn(btnBack) || getKeyOn(KEY_START)) {
            sfxPlay(SFX_CANCEL);
            readPads();
            return 0;
        }

        rmStartFrame();
        modernUIBackground();
        modernUIFormFrame(head);

        modernUILabel(FNT_DEFAULT, 24, 92, 592,
                      pt ? "Jogo Multi-Disco detectado (Discs.txt) — escolha qual disco iniciar:"
                         : "Multi-Disc game detected (Discs.txt) — choose which disc to boot:",
                      euTextTint(euMuted()));

        for (int i = 0; i < nDiscs && i < 7; i++) {
            int y = 122 + i * 44;
            int isSel = (i == sel);
            modernUIRow(24, y, 592, 38, isSel, 0);
            char lbl[160];
            snprintf(lbl, sizeof(lbl), "%s %d  ·  %s", pt ? "Disco" : "Disc", i + 1, discs[i]);
            modernUILabel(FNT_DEFAULT, 42, y + 9, 550, lbl, euTextTint(isSel ? euInk() : euRgba(200, 208, 220, 128)));
        }

        char hint[96];
        snprintf(hint, sizeof(hint), pt ? "%s: Iniciar Disco   |   %s: Cancelar" : "%s: Boot Disc   |   %s: Cancel",
                 (gSelectButton == KEY_CIRCLE) ? "O" : "X",
                 (gSelectButton == KEY_CIRCLE) ? "X" : "O");
        int hw = fntCalcDimensions(FNT_DEFAULT, hint);
        modernUILabel(FNT_DEFAULT, (640 - hw) / 2, 450, 600, hint, euTextTint(euMuted()));
        rmEndFrame();
    }
}

#define MAX_EMBER_CHEATS 48

void emberUIEditGameCheats(const char *emberDir, const char *sep, const char *gameFolder, const char *title)
{
    if (!emberDir || !gameFolder)
        return;
    int pt = euIsPt();
    char s = (sep && sep[0]) ? sep[0] : '/';
    char cpath[256];
    char *raw = (char *)malloc(16384);
    if (!raw)
        return;

    snprintf(cpath, sizeof(cpath), "%s%cgames%c%s%cCheats.txt", emberDir, s, s, gameFolder, s);
    if (euReadAllText(cpath, raw, 16384) < 0) {
        snprintf(cpath, sizeof(cpath), "%s%cgames%c%s%ccheats.txt", emberDir, s, s, gameFolder, s);
        if (euReadAllText(cpath, raw, 16384) < 0) {
            free(raw);
            guiMsgBox(pt ? "Cheats.txt não encontrado na pasta deste jogo." : "Cheats.txt not found in this game's folder.", 0, NULL);
            return;
        }
    }

    char names[MAX_EMBER_CHEATS][64];
    int enabled[MAX_EMBER_CHEATS];
    int lineIdx[MAX_EMBER_CHEATS];
    int nCheats = 0;

    /* Count lines & index [Cheat] headers */
    int curLine = 0;
    const char *p = raw;
    while (*p && nCheats < MAX_EMBER_CHEATS) {
        char line[160];
        size_t i = 0;
        while (*p && *p != '\n' && i < sizeof(line) - 1)
            line[i++] = *p++;
        if (*p == '\n') p++;
        line[i] = '\0';
        trimSpaces(line);
        size_t len = strlen(line);
        if (len >= 3 && line[0] == '[' && line[len - 1] == ']') {
            int autoOn = (line[1] == '*');
            const char *nm = line + 1 + autoOn;
            size_t nmLen = len - 2 - (size_t)autoOn;
            if (nmLen >= sizeof(names[0])) nmLen = sizeof(names[0]) - 1;
            memcpy(names[nCheats], nm, nmLen);
            names[nCheats][nmLen] = '\0';
            enabled[nCheats] = autoOn;
            lineIdx[nCheats] = curLine;
            nCheats++;
        }
        curLine++;
    }

    if (nCheats == 0) {
        free(raw);
        guiMsgBox(pt ? "Nenhum código [Cheat] encontrado em Cheats.txt." : "No [Cheat] entries found in Cheats.txt.", 0, NULL);
        return;
    }

    int sel = 0, scroll = 0, maxVis = 7, changed = 0, saveReq = 0;
    int btnOk = (gSelectButton == KEY_CIRCLE) ? KEY_CIRCLE : KEY_CROSS;
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    char head[128];
    snprintf(head, sizeof(head), "Cheats · %.48s", title ? title : gameFolder);

    readPads();
    while (1) {
        readPads();
        if (getKey(KEY_UP)) {
            sel = (sel + nCheats - 1) % nCheats;
            sfxPlay(SFX_CURSOR);
        } else if (getKey(KEY_DOWN)) {
            sel = (sel + 1) % nCheats;
            sfxPlay(SFX_CURSOR);
        } else if (getKeyOn(btnOk) || getKeyOn(KEY_LEFT) || getKeyOn(KEY_RIGHT)) {
            enabled[sel] = !enabled[sel];
            changed = 1;
            sfxPlay(SFX_CONFIRM);
        } else if (getKeyOn(KEY_START)) {
            saveReq = 1;
            sfxPlay(SFX_CONFIRM);
            break;
        } else if (getKeyOn(btnBack)) {
            saveReq = changed;
            sfxPlay(changed ? SFX_CONFIRM : SFX_CANCEL);
            break;
        }

        if (sel < scroll) scroll = sel;
        if (sel >= scroll + maxVis) scroll = sel - maxVis + 1;

        rmStartFrame();
        modernUIBackground();
        modernUIFormFrame(head);
        modernUILabel(FNT_DEFAULT, 24, 92, 592,
                      pt ? "Cheats marcados como LIGADO iniciam ativos automaticamente (* no Cheats.txt)"
                         : "Cheats toggled ON auto-enable at boot (* prefix in Cheats.txt)",
                      euTextTint(euMuted()));

        for (int i = 0; i < maxVis && (scroll + i) < nCheats; i++) {
            int idx = scroll + i;
            int y = 118 + i * 44;
            int isSel = (idx == sel);
            modernUIRow(24, y, 592, 38, isSel, 0);
            modernUILabel(FNT_DEFAULT, 40, y + 9, 460, names[idx], euTextTint(isSel ? euInk() : euRgba(200, 208, 220, 128)));
            modernUIToggle(548, y + 9, enabled[idx]);
        }

        char hint[96];
        snprintf(hint, sizeof(hint), pt ? "%s: Ligar/Desligar   |   %s / START: Salvar e Voltar"
                                        : "%s: Toggle   |   %s / START: Save & Back",
                 (gSelectButton == KEY_CIRCLE) ? "O" : "X",
                 (gSelectButton == KEY_CIRCLE) ? "X" : "O");
        int hw = fntCalcDimensions(FNT_DEFAULT, hint);
        modernUILabel(FNT_DEFAULT, (640 - hw) / 2, 450, 600, hint, euTextTint(euMuted()));
        rmEndFrame();
    }

    if (saveReq && changed) {
        char *out = (char *)malloc(16384);
        if (out) {
            size_t opos = 0;
            int ln = 0;
            const char *q = raw;
            while (*q && opos < 16200) {
                char line[160];
                size_t i = 0;
                while (*q && *q != '\n' && i < sizeof(line) - 1)
                    line[i++] = *q++;
                if (*q == '\n') q++;
                line[i] = '\0';
                /* Strip trailing CR */
                if (i > 0 && line[i - 1] == '\r') line[--i] = '\0';

                int foundIdx = -1;
                for (int c = 0; c < nCheats; c++) {
                    if (lineIdx[c] == ln) { foundIdx = c; break; }
                }
                if (foundIdx >= 0) {
                    opos += (size_t)snprintf(out + opos, 16384 - opos, "[%s%s]\n",
                                             enabled[foundIdx] ? "*" : "", names[foundIdx]);
                } else {
                    opos += (size_t)snprintf(out + opos, 16384 - opos, "%s\n", line);
                }
                ln++;
            }
            if (euWriteAllText(cpath, out, opos) == 0)
                modernUISetToastMsg(pt ? "Cheats do Ember salvos!" : "Ember cheats saved!", 1);
            else
                modernUISetToastMsg(pt ? "Erro ao salvar Cheats.txt (somente leitura?)" : "Failed to save Cheats.txt (read-only?)", 0);
            free(out);
        }
    }
    free(raw);
    readPads();
}

int emberUIDetectStatus(char *outSummary, size_t outSz)
{
    static int cachedDone = 0;
    static int cachedCount = 0;
    static char cachedText[48] = "--";
    if (!cachedDone) {
        cachedDone = 1;
        char dirs[4][128];
        char seps[4];
        cachedCount = euCollectEmberDirs(dirs, seps);
        int hasUsb = 0, hasSmb = 0, hasOther = 0;
        for (int i = 0; i < cachedCount; i++) {
            if (strncmp(dirs[i], "mass", 4) == 0) hasUsb = 1;
            else if (strncmp(dirs[i], "smb", 3) == 0) hasSmb = 1;
            else hasOther = 1;
        }
        if (hasUsb && hasSmb) snprintf(cachedText, sizeof(cachedText), "USB + SMB");
        else if (hasUsb)      snprintf(cachedText, sizeof(cachedText), "USB");
        else if (hasSmb)      snprintf(cachedText, sizeof(cachedText), "SMB");
        else if (hasOther)    snprintf(cachedText, sizeof(cachedText), "HDD / MC");
        else                  snprintf(cachedText, sizeof(cachedText), "--");
    }
    if (outSummary && outSz)
        snprintf(outSummary, outSz, "%s", cachedText);
    return cachedCount;
}

int ouroborosGetMc1FreeKB(void)
{
    if (gMc1FreeCached == -2) {
        int mcType = 0, mcFree = 0, mcFormat = 0, mcRet = 0;
        gMc1FreeCached = -1;
        if (mcGetInfo(0, 0, &mcType, &mcFree, &mcFormat) >= 0) {
            mcSync(0, NULL, &mcRet);
            if (mcRet >= -2 && mcType == 2 && mcFree >= 0)
                gMc1FreeCached = mcFree;
        }
    }
    return gMc1FreeCached;
}
