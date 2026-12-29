/* Ouroboros 2.0 — Model B: Monolith Modular (Top Tabs L1/R1 + Full-Width Modular Cards)
 * Releases 100% of the 640px horizontal width by moving category navigation to a
 * crisp L1/R1 top bar, with live P1/P2 status & modular cards below.
 */
static int categoryGame = -1, categoryIndex;
static float tabAnimX = -1.0f, tabAnimW = 0.0f;
static int tabLastGroup = -1, tabLastGame = -1;
static float tabSlideOffset = 0.0f;
static float listFocusY = -1.0f;

static int categoryPortuguese(void) { return strstr(_l(_STR_BACK), "Voltar") != NULL; }

static const char *categoryName(int game, int group)
{
    static const char *mainPt[5] = {"Interface", "Áudio", "Controles", "Rede", "Sistema"};
    static const char *mainEn[5] = {"Interface", "Audio", "Controllers", "Network", "System"};
    static const char *gamePt[5] = {"Compat.", "Vídeo", "VMC", "Jogadores", "Mais"};
    static const char *gameEn[5] = {"Compat.", "Video", "VMC", "Players", "More"};
    if (group < 0 || group >= 5) group = 0;
    return game ? (categoryPortuguese() ? gamePt[group] : gameEn[group])
                : (categoryPortuguese() ? mainPt[group] : mainEn[group]);
}

void modernUISetCategory(int game, int group)
{
    categoryGame = game;
    categoryIndex = group;
}

int modernUIHasCategory(void) { return categoryGame >= 0; }

static void monolithTopBar(int game, int group)
{
    static int ready;
    if (!ready) {
        if (barFont == FNT_DEFAULT) {
            int f = fntLoadFile(NULL, 15);
            if (f >= 0) barFont = f;
        }
        ready = 1;
    }

    /* Full-width top bar (0..640, y=0..52) */
    solid(0, 0, 640, 52, railColor());
    solid(0, 52, 640, 1, hairlineColor());

    /* Ouroboros emblem on left */
    ouroborosDrawBadge(24, 26, 22, 128);

    /* Measure all 5 tabs to center cleanly between [L1] and [R1] */
    const char *names[5];
    int widths[5], totalW = 0;
    for (int i = 0; i < 5; i++) {
        names[i] = categoryName(game, i);
        widths[i] = barWidth(names[i]) + 22;
        totalW += widths[i] + 6;
    }
    int blockW = totalW + 64; /* L1 + R1 badges */
    int x = 44 + (580 - blockW) / 2;
    if (x < 46) x = 46;

    /* [L1] pill */
    panel(x, 16, 26, 20, 5, rowSurfaceColor());
    fntRenderString(barFont, x + 13, 18, ALIGN_HCENTER, 0, 0, "L1", textTint(mutedInkColor()));
    x += 34;

    int tabXs[5];
    int curX = x;
    for (int i = 0; i < 5; i++) {
        tabXs[i] = curX;
        curX += widths[i] + 6;
    }

    /* Smooth 60fps sliding indicator for active tab */
    if (tabLastGame != game || tabAnimX < 0.0f) {
        tabAnimX = (float)tabXs[group];
        tabAnimW = (float)widths[group];
        tabSlideOffset = 10.0f;
        listFocusY = -1.0f;
    } else {
        if (tabLastGroup != group) {
            tabSlideOffset = 12.0f;
            listFocusY = -1.0f;
        }
        tabAnimX += ((float)tabXs[group] - tabAnimX) * 0.28f;
        tabAnimW += ((float)widths[group] - tabAnimW) * 0.28f;
    }
    tabSlideOffset *= 0.78f;
    if (fabsf(tabSlideOffset) < 0.35f) tabSlideOffset = 0.0f;
    tabLastGroup = group;
    tabLastGame = game;

    int ax = (int)(tabAnimX + 0.5f);
    int aw = (int)(tabAnimW + 0.5f);
    panel(ax, 10, aw, 32, 7, focusColor());
    solid(ax + 8, 50, aw - 16, 2, accentColor());

    for (int i = 0; i < 5; i++) {
        int active = (i == group);
        fntRenderString(barFont, tabXs[i] + widths[i] / 2, 18, ALIGN_HCENTER, 0, 0, names[i],
                        textTint(active ? inkColor() : mutedInkColor()));
    }

    /* [R1] pill */
    panel(curX + 2, 16, 26, 20, 5, rowSurfaceColor());
    fntRenderString(barFont, curX + 15, 18, ALIGN_HCENTER, 0, 0, "R1", textTint(mutedInkColor()));

    /* Unified full-width bottom action bar (0..640, y=440..480) */
    solid(0, 440, 640, 40, railColor());
    solid(0, 440, 640, 1, hairlineColor());
}

int modernUIFormFrame(const char *title)
{
    modernUIBackground();
    if (categoryGame < 0) {
        modernUIFrame(title);
        return 40;
    }
    monolithTopBar(categoryGame, categoryIndex);
    /* Form sub-header strip (y=60..84) */
    if (title && *title) {
        modernUILabel(FNT_DEFAULT, 24, 62, 592, title, textTint(inkColor()));
    }
    solid(24, 86, 592, 1, hairlineColor());
    return 40;
}

void modernUICategories(const char *title, const char *subtitle, submenu_list_t *first,
                        submenu_list_t *selected, menu_category_fn category, int game)
{
    int group = selected ? category(selected->item.id) : 0;
    modernUISetCategory(game, group);
    modernUIBackground();
    monolithTopBar(game, group);

    /* Context subtitle strip for Game Options (game name + source) */
    int topY = 72;
    if (game && title) {
        modernUILabel(FNT_DEFAULT, 24, 64, 380, title, textTint(inkColor()));
        if (subtitle) {
            int sw = barWidth(subtitle);
            fntRenderString(barFont, 616 - sw, 66, ALIGN_NONE, 0, 0, subtitle, textTint(mutedInkColor()));
        }
        solid(24, 90, 592, 1, hairlineColor());
        topY = 104;
    } else if (!game && group == 4) {
        /* Compact System Diagnostics Strip (MC1 Free Space · Ember Status · Build v1.2) */
        int pt = categoryPortuguese();
        int mcFree = ouroborosGetMc1FreeKB();
        char emberSt[48];
        int hasEmber = emberUIDetectStatus(emberSt, sizeof(emberSt));

        int px = 24;
        const char *verTxt = "Ouroboros v1.2";
        int vw = barWidth(verTxt) + 16;
        panel(px, 60, vw, 24, 6, focusColor());
        fntRenderString(barFont, px + vw / 2, 64, ALIGN_HCENTER, 0, 0, verTxt, textTint(accentColor()));
        px += vw + 8;

        char mcTxt[48];
        if (mcFree >= 0)
            snprintf(mcTxt, sizeof(mcTxt), pt ? "MC1: %d.%d MB livre" : "MC1: %d.%d MB free", mcFree / 1024, (mcFree % 1024) * 10 / 1024);
        else
            snprintf(mcTxt, sizeof(mcTxt), pt ? "MC1: --" : "MC1: --");
        int mw = barWidth(mcTxt) + 16;
        u64 mcBg = (mcFree >= 2048) ? rgba(16, 42, 28, 128) : ((mcFree >= 0) ? rgba(48, 36, 14, 128) : rowSurfaceColor());
        u64 mcInk = (mcFree >= 2048) ? rgba(178, 244, 202, 128) : ((mcFree >= 0) ? rgba(248, 218, 120, 128) : mutedInkColor());
        panel(px, 60, mw, 24, 6, mcBg);
        fntRenderString(barFont, px + mw / 2, 64, ALIGN_HCENTER, 0, 0, mcTxt, textTint(mcInk));
        px += mw + 8;

        char embTxt[64];
        snprintf(embTxt, sizeof(embTxt), "Ember PS1: %s", emberSt);
        int ew = barWidth(embTxt) + 16;
        panel(px, 60, ew, 24, 6, hasEmber ? rgba(16, 42, 28, 128) : rowSurfaceColor());
        fntRenderString(barFont, px + ew / 2, 64, ALIGN_HCENTER, 0, 0, embTxt,
                        textTint(hasEmber ? rgba(178, 244, 202, 128) : mutedInkColor()));

        solid(24, 90, 592, 1, hairlineColor());
        topY = 98;
    }

    int total = 0, index = 0;
    for (submenu_list_t *p = first; p; p = p->next) {
        if (category(p->item.id) == group) {
            if (p == selected) index = total;
            total++;
        }
    }

    /* Special Hero Modular Card when a category has a single flagship entry (Interface / Audio / Controllers) */
    if (total == 1 && !game) {
        submenu_list_t *only = selected;
        const char *flagTitle = (group == 0)
            ? (categoryPortuguese() ? "Configurações de Tela e Interface" : "Display & Interface Settings")
            : (group == 2)
                ? (categoryPortuguese() ? "Controles e Jogadores" : "Controllers & Players")
                : submenuItemGetText(&only->item);
        const char *flagDesc = (group == 0)
            ? (categoryPortuguese() ? "Idioma, cor de destaque, capas, notificações e proporção de tela." : "Language, accent color, cover art, notifications and aspect ratio.")
            : (group == 2)
                ? (categoryPortuguese() ? "Gerencie Jogador 1 / Jogador 2 (USB ou PS2), rolagem e sensibilidade." : "Manage Player 1 / Player 2 (USB or PS2), scrolling and sensitivity.")
                : (categoryPortuguese() ? "Ajuste efeitos sonoros, música de fundo e volume do sistema." : "Adjust sound effects, background music and system audio.");

        int slide = (int)(tabSlideOffset + 0.5f);
        /* Hero Modular Card (x=24, y=72+slide, w=592, h=124) */
        panel(24, 72 + slide, 592, 124, 10, accentColor());
        panel(25, 73 + slide, 590, 122, 9, focusColor());
        solid(25, 86 + slide, 3, 96, accentColor());
        modernUILabel(barFont, 44, 84 + slide, 360, categoryName(game, group), textTint(accentColor()));
        modernUILabel(FNT_DEFAULT, 44, 106 + slide, 424, flagTitle, textTint(inkColor()));
        modernUIWrappedLabel(barFont, 44, 134 + slide, 424, flagDesc, textTint(mutedInkColor()), 1);

        /* Right CTA pill inside Hero Card */
        panel(486, 114 + slide, 112, 34, 8, accentColor());
        {
            u64 a = accentColor();
            int lum = ((a & 255) * 299 + ((a >> 8) & 255) * 587 + ((a >> 16) & 255) * 114) / 1000;
            u64 ctaInk = lum > 148 ? rgba(10, 12, 16, 128) : rgba(248, 250, 252, 128);
            fntRenderString(barFont, 542, 123 + slide, ALIGN_HCENTER, 0, 0,
                            categoryPortuguese() ? "Configurar >" : "Configure >", textTint(ctaInk));
        }

        /* Modular Live Cards below Hero Card */
        int subY = 212 + slide;
        if (group == 0) {
            static const char *colorsPt[12] = {"Azul", "Lilás", "Rosa", "Menta", "Turquesa", "Coral",
                                               "Pêssego", "Vermelho", "Índigo", "Grafite", "Prata", "Dourado"};
            static const char *colorsEn[12] = {"Blue", "Lilac", "Rose", "Mint", "Teal", "Coral",
                                               "Peach", "Red", "Indigo", "Graphite", "Silver", "Gold"};
            int accent = (gModernAccent >= 0 && gModernAccent < 12) ? gModernAccent : 7;

            modernUIPanel(24, subY, 288, 92);
            modernUILabel(barFont, 40, subY + 14, 256, categoryPortuguese() ? "COR DE DESTAQUE" : "ACCENT COLOR", textTint(mutedInkColor()));
            panel(40, subY + 46, rmWideScale(20), 20, 5, accentColor());
            modernUILabel(FNT_DEFAULT, 68, subY + 46, 220, categoryPortuguese() ? colorsPt[accent] : colorsEn[accent], textTint(inkColor()));

            modernUIPanel(328, subY, 288, 92);
            modernUILabel(barFont, 344, subY + 14, 256, categoryPortuguese() ? "TELA / AJUSTE CRT" : "SCREEN / CRT ADJUST", textTint(mutedInkColor()));
            {
                char scrLine[64];
                snprintf(scrLine, sizeof(scrLine), "%s · X:%+d Y:%+d",
                         gWideScreen ? "16:9" : "4:3", gXOff, gYOff);
                modernUILabel(FNT_DEFAULT, 344, subY + 40, 256, scrLine, textTint(inkColor()));
                char overLine[48];
                snprintf(overLine, sizeof(overLine), "Overscan: %d.%d%%", gOverscan / 10, gOverscan % 10);
                modernUILabel(barFont, 344, subY + 66, 256, overLine, textTint(mutedInkColor()));
            }
        } else if (group == 2) {
            /* Live P1 / P2 status cards directly inside Controllers tab */
            usb_player_info devs[6];
            int dcnt = usbPlayersCollect(devs), p1 = -1, p2 = -1;
            unsigned shown = gUsbPlayerPreference ? gUsbPlayerPreference : usbPlayersAutoPreference();
            for (int k = 0; k < dcnt; k++) {
                if (devs[k].preference == usbPlayerFirst(shown)) p1 = k;
                if (devs[k].preference == usbPlayerSecond(shown)) p2 = k;
            }
            for (int pl = 0; pl < 2; pl++) {
                int cx = 24 + pl * 304, idx = pl ? p2 : p1;
                modernUIPanel(cx, subY, 288, 92);
                if (idx >= 0) solid(cx, subY + 10, 3, 72, accentColor());
                modernUILabel(barFont, cx + 16, subY + 14, 256, pl ? (categoryPortuguese() ? "JOGADOR 2" : "PLAYER 2") : (categoryPortuguese() ? "JOGADOR 1" : "PLAYER 1"),
                              textTint(idx >= 0 ? accentColor() : mutedInkColor()));
                const char *nm = idx < 0 ? (categoryPortuguese() ? "Vazio" : "Empty")
                                         : usbPlayerName(devs[idx].vid, devs[idx].pid);
                modernUILabel(FNT_DEFAULT, cx + 16, subY + 44, 256, nm, textTint(idx >= 0 ? inkColor() : mutedInkColor()));
            }
        }
        return;
    }

    /* Multi-item categories: clean full-width modular cards with smooth animated focus */
    int slide = (int)(tabSlideOffset + 0.5f);
    int maxVis = (game || group == 4) ? 6 : 7;
    int start = index >= maxVis ? index - (maxVis - 1) : 0;
    int targetFocusY = topY + slide + (index - start) * 48;
    if (listFocusY < 0.0f) listFocusY = (float)targetFocusY;
    else listFocusY += ((float)targetFocusY - listFocusY) * 0.30f;

    /* Draw inactive card shells first */
    int i = 0;
    for (submenu_list_t *p = first; p; p = p->next) {
        if (category(p->item.id) == group) {
            if (i >= start && i < start + maxVis) {
                int y = topY + slide + (i - start) * 48;
                modernUIPanel(24, y, 592, 40);
            }
            i++;
        }
    }
    /* Draw smooth sliding highlight card */
    {
        int fy = (int)(listFocusY + 0.5f);
        panel(24, fy, 592, 40, 8, accentColor());
        panel(25, fy + 1, 590, 38, 7, focusColor());
        solid(26, fy + 8, 3, 24, accentColor());
    }
    /* Draw labels on top */
    i = 0;
    for (submenu_list_t *p = first; p; p = p->next) {
        if (category(p->item.id) == group) {
            if (i >= start && i < start + maxVis) {
                int y = topY + slide + (i - start) * 48;
                int sel = (p == selected);
                const char *label = (!game && p == first)
                    ? (categoryPortuguese() ? "Dispositivos e início" : "Devices and startup")
                    : submenuItemGetText(&p->item);
                modernUILabel(FNT_DEFAULT, 42, y + 10, 520, label, textTint(sel ? inkColor() : rgba(206, 214, 226, 128)));
                modernUILabel(barFont, 592, y + 12, 16, ">", textTint(sel ? accentColor() : mutedInkColor()));
            }
            i++;
        }
    }
    if (start > 0) modernUILabel(barFont, 622, topY, 12, "^", textTint(accentColor()));
    if (start + maxVis < total) modernUILabel(barFont, 622, topY + maxVis * 48 - 18, 12, "v", textTint(accentColor()));

    /* Live SMB Step-by-Step Network Diagnostics Card on the Network tab (group == 3) */
    if (!game && group == 3) {
        int cardY = topY + slide + total * 48 + 8;
        if (cardY + 114 <= 434) {
            int pt = categoryPortuguese();
            int smbOk = (gNetworkStartup == 0);
            int smbDisabled = (gETHStartMode == START_MODE_DISABLED);
            u64 stCol = smbOk ? rgba(48, 204, 114, 128) : rgba(224, 68, 72, 128);
            modernUIPanel(24, cardY, 592, 112);
            solid(24, cardY + 10, 3, 92, stCol);

            modernUILabel(barFont, 40, cardY + 10, 220, pt ? "DIAGNÓSTICO DE REDE / SMB" : "NETWORK / SMB DIAGNOSTICS", textTint(mutedInkColor()));

            char stTxt[64];
            if (smbOk)
                snprintf(stTxt, sizeof(stTxt), "%s", pt ? "Conectado" : "Connected");
            else if (smbDisabled)
                snprintf(stTxt, sizeof(stTxt), "%s", pt ? "SMB desativado" : "SMB disabled");
            else {
                const char *reason = NULL;
                switch (gNetworkStartup) {
                    case ERROR_ETH_LINK_FAIL:     reason = pt ? "Sem cabo de rede" : "No Ethernet link"; break;
                    case ERROR_ETH_DHCP_FAIL:     reason = pt ? "Falha DHCP" : "DHCP failed"; break;
                    case ERROR_ETH_SMB_CONN:      reason = pt ? "Servidor inacessível" : "Server unreachable"; break;
                    case ERROR_ETH_SMB_LOGON:     reason = pt ? "Login/senha inválidos" : "Invalid login"; break;
                    case ERROR_ETH_SMB_OPENSHARE: reason = pt ? "Pasta não encontrada" : "Share not found"; break;
                    case ERROR_ETH_SMB_LISTGAMES: reason = pt ? "Erro ao listar jogos" : "List games failed"; break;
                    case ERROR_ETH_NOT_STARTED:   reason = pt ? "Não iniciado" : "Not started"; break;
                    default: break;
                }
                if (reason)
                    snprintf(stTxt, sizeof(stTxt), "%s (%d)", reason, gNetworkStartup);
                else
                    snprintf(stTxt, sizeof(stTxt), "%s (%d)", pt ? "Desconectado" : "Disconnected", gNetworkStartup);
            }

            int sw = barWidth(stTxt) + 18;
            panel(600 - sw, cardY + 8, sw, 22, 6, smbOk ? rgba(16, 42, 28, 128) : rgba(48, 18, 22, 128));
            fntRenderString(barFont, 600 - sw / 2, cardY + 11, ALIGN_HCENTER, 0, 0, stTxt,
                            textTint(smbOk ? rgba(196, 246, 214, 128) : rgba(248, 196, 198, 128)));

            /* Step-by-step SMB pipeline: 0=pending, 1=ok, -1=failed */
            int stStep[5] = {0, 0, 0, 0, 0}; /* Link, IP/DHCP, SMB, Login, Share */
            if (smbOk) {
                stStep[0] = stStep[1] = stStep[2] = stStep[3] = stStep[4] = 1;
            } else if (!smbDisabled && gNetworkStartup != ERROR_ETH_NOT_STARTED) {
                switch (gNetworkStartup) {
                    case ERROR_ETH_LINK_FAIL:
                        stStep[0] = -1; break;
                    case ERROR_ETH_DHCP_FAIL:
                        stStep[0] = 1; stStep[1] = -1; break;
                    case ERROR_ETH_SMB_CONN:
                        stStep[0] = 1; stStep[1] = 1; stStep[2] = -1; break;
                    case ERROR_ETH_SMB_LOGON:
                    case ERROR_ETH_SMB_ECHO:
                        stStep[0] = 1; stStep[1] = 1; stStep[2] = 1; stStep[3] = -1; break;
                    case ERROR_ETH_SMB_OPENSHARE:
                    case ERROR_ETH_SMB_LISTSHARES:
                    case ERROR_ETH_SMB_LISTGAMES:
                        stStep[0] = 1; stStep[1] = 1; stStep[2] = 1; stStep[3] = 1; stStep[4] = -1; break;
                    default:
                        stStep[0] = -1; break;
                }
            }

            const char *stepNamesPt[5] = {"Cabo", "IP/DHCP", "SMB", "Login", "Pasta"};
            const char *stepNamesEn[5] = {"Link", "IP/DHCP", "SMB", "Login", "Share"};
            int sx = 40;
            for (int s = 0; s < 5; s++) {
                char pillTxt[28];
                const char *mark = (stStep[s] > 0) ? " OK" : ((stStep[s] < 0) ? " X" : " -");
                snprintf(pillTxt, sizeof(pillTxt), "%s%s", pt ? stepNamesPt[s] : stepNamesEn[s], mark);
                int pw = barWidth(pillTxt) + 14;
                u64 pBg  = (stStep[s] > 0) ? rgba(16, 42, 28, 128) : ((stStep[s] < 0) ? rgba(52, 18, 22, 128) : rowSurfaceColor());
                u64 pInk = (stStep[s] > 0) ? rgba(178, 244, 202, 128) : ((stStep[s] < 0) ? rgba(250, 186, 190, 128) : mutedInkColor());
                panel(sx, cardY + 36, pw, 22, 5, pBg);
                fntRenderString(barFont, sx + pw / 2, cardY + 39, ALIGN_HCENTER, 0, 0, pillTxt, textTint(pInk));
                sx += pw + 4;
                if (s < 4) {
                    fntRenderString(barFont, sx + 2, cardY + 39, ALIGN_NONE, 0, 0, ">", textTint(mutedInkColor()));
                    sx += 14;
                }
            }

            char line1[96], line2[96];
            if (ps2_ip_use_dhcp) {
                u8 liveIp[4] = {0, 0, 0, 0};
                ethGetCachedIP(liveIp);
                if (liveIp[0] || liveIp[1] || liveIp[2] || liveIp[3])
                    snprintf(line1, sizeof(line1), "PS2: DHCP (%u.%u.%u.%u)", liveIp[0], liveIp[1], liveIp[2], liveIp[3]);
                else
                    snprintf(line1, sizeof(line1), "PS2: DHCP (%s)", pt ? "aguardando IP" : "waiting IP");
            } else
                snprintf(line1, sizeof(line1), "PS2: %u.%u.%u.%u", ps2_ip[0], ps2_ip[1], ps2_ip[2], ps2_ip[3]);

            if (gPCShareAddressIsNetBIOS && gPCShareNBAddress[0])
                snprintf(line2, sizeof(line2), "SMB: \\\\%s\\%s", gPCShareNBAddress, gPCShareName[0] ? gPCShareName : "PS2SMB");
            else
                snprintf(line2, sizeof(line2), "SMB: \\\\%u.%u.%u.%u:%d\\%s", pc_ip[0], pc_ip[1], pc_ip[2], pc_ip[3], gPCPort, gPCShareName[0] ? gPCShareName : "PS2SMB");

            modernUILabel(barFont, 40, cardY + 66, 552, line1, textTint(inkColor()));
            modernUILabel(barFont, 40, cardY + 86, 552, line2, textTint(mutedInkColor()));
        }
    }
}

void modernUICategoryHints(void)
{
    if (categoryGame == 0 && categoryIndex == 0) {
        /* Direct shortcut to Interactive CRT Screen Adjust on the Interface tab */
        buttonHint(SQUARE_ICON, categoryPortuguese() ? "Ajustar CRT" : "CRT Adjust", 82, 448, 168);
        buttonHint(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, _l(_STR_SELECT), 268, 448, 146);
        buttonHint(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _l(_STR_GAMES_LIST), 428, 448, 168);
        return;
    }
    if (categoryGame == 0 && categoryIndex == 2) {
        /* Direct shortcut to Players on the Controllers tab */
        buttonHint(SQUARE_ICON, categoryPortuguese() ? "Jogadores" : "Players", 92, 448, 148);
        buttonHint(gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON, _l(_STR_SELECT), 260, 448, 152);
        buttonHint(gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON, _l(_STR_GAMES_LIST), 428, 448, 168);
        return;
    }
    int labels[2] = {_STR_SELECT, _STR_GAMES_LIST};
    int icons[2] = {gSelectButton == KEY_CIRCLE ? CIRCLE_ICON : CROSS_ICON,
                    gSelectButton == KEY_CIRCLE ? CROSS_ICON : CIRCLE_ICON};
    int x = guiAlignSubMenuHints(2, labels, icons, FNT_DEFAULT, 28, 1);
    x = guiDrawIconAndText(icons[0], labels[0], FNT_DEFAULT, x, 448, textTint(inkColor()));
    guiDrawIconAndText(icons[1], labels[1], FNT_DEFAULT, x + 28, 448, textTint(inkColor()));
}

void modernUICompatibilityHelp(int mode, int hint)
{
    static const char *pt[6] = {
        "Altera o comportamento das leituras do disco virtual para compatibilidade.",
        "Usa o modo síncrono nas leituras. Ative apenas quando necessário para o jogo.",
        "Remove os ganchos de chamadas do sistema instalados pelo loader.",
        "Ativa o recurso de pular vídeos do OPL. O resultado depende do jogo.",
        "Ativa a emulação de DVD de dupla camada (DVD-DL).",
        "Desativa o retorno ao loader durante o jogo (IGR)."
    };
    static const char *en[6] = {
        "Changes virtual-disc read behavior for compatibility.",
        "Uses synchronous reads. Enable only when required by the game.",
        "Removes system-call hooks installed by the loader.",
        "Enables OPL video skipping. Results depend on the game.",
        "Enables dual-layer DVD (DVD-DL) emulation.",
        "Disables in-game return to the loader (IGR)."
    };
    if (mode < 0 || mode >= 6) return;
    char heading[192];
    snprintf(heading, sizeof(heading), "%s %d · %s", categoryPortuguese() ? "Modo" : "Mode", mode + 1, _l(hint));
    modernUIPanel(24, 336, 592, 88);
    solid(24, 344, 3, 72, accentColor());
    modernUILabel(barFont, 40, 346, 560, heading, textTint(accentColor()));
    textLinesAligned(40, 370, 560, categoryPortuguese() ? pt[mode] : en[mode], inkColor(), 0, 2, ALIGN_LEFT);
}
