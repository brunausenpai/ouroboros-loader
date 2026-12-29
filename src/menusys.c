/*
  Copyright 2009, Ifcaro & volca
  Licenced under Academic Free License version 3.0
  Review OpenUsbLd README & LICENSE files for further details.
*/

#include "include/opl.h"
#include "include/usb_players.h"
#include "include/modern_ui.h"
#include "include/keepcase_box3d.h"
#include "include/menu_categories.h"
#include "include/texcache.h"
#include "include/menusys.h"
#include "include/iosupport.h"
#include "include/renderman.h"
#include "include/fntsys.h"
#include "include/lang.h"
#include "include/themes.h"
#include "include/pad.h"
#include "include/gui.h"
#include "include/guigame.h"
#include "include/system.h"
#include "include/ethsupport.h"
#include "include/popssupport.h"
#include "include/ember_ui.h"
#include "include/ioman.h"
#include "include/sound.h"
#include <assert.h>

enum MENU_IDs {
    MENU_SETTINGS = 0,
    MENU_GFX_SETTINGS,
    MENU_AUDIO_SETTINGS,
    MENU_CONTROLLER_SETTINGS,
    MENU_OSD_LANGUAGE_SETTINGS,
    MENU_PARENTAL_LOCK,
    MENU_NET_CONFIG,
    MENU_NET_RECONNECT,
    MENU_NET_UPDATE,
    MENU_START_NBD,
    MENU_EMBER_SETTINGS,
    MENU_UPDATE_BOOT_ELF,
    MENU_ABOUT,
    MENU_SAVE_CHANGES,
    MENU_EXIT,
    MENU_POWER_OFF
};

enum GAME_MENU_IDs {
    GAME_COMPAT_SETTINGS = 0,
    GAME_CHEAT_SETTINGS,
    GAME_GSM_SETTINGS,
    GAME_VMC_SETTINGS,
#ifdef PADEMU
    GAME_PADEMU_SETTINGS,
    GAME_PADMACRO_SETTINGS,
#endif
    GAME_OSD_LANGUAGE_SETTINGS,
    GAME_TOGGLE_FAVORITE,
    GAME_SAVE_CHANGES,
    GAME_TEST_CHANGES,
    GAME_REMOVE_CHANGES,
    GAME_RENAME_GAME,
    GAME_DELETE_GAME,
};

#include "include/menu_categories_impl.h"

// global menu variables
static menu_list_t *menu;
static menu_list_t *selected_item;

static int actionStatus;
static int itemSaveResult;
static int quietConfigSave;
static int verifyStatus,verifyTypes,verifyResult;
static int verifySavedConfig(config_set_t *expected)
{
    if(!expected || !expected->filename)return 0;
    config_set_t *disk=configAlloc(0,NULL,expected->filename);
    int loaded=configRead(disk),ok=1,keys=0;
    const char *value;
    for(struct config_value_t *p=expected->head;p;p=p->next) {
        if(!p->key[0] || p->key[0]=='#')continue;
        keys++;
        if(!loaded || !configGetStr(disk,p->key,&value) || strcmp(value,p->val))ok=0;
    }
    if(loaded)for(struct config_value_t *p=disk->head;p;p=p->next) {
        if(!p->key[0] || p->key[0]=='#')continue;
        if(!configGetStr(expected,p->key,&value) || strcmp(value,p->val))ok=0;
    }
    if(!loaded && !keys)ok=1;
    configFree(disk);
    if(!ok)expected->modified=1;
    return ok;
}
static void verifyConfigFiles(void)
{
    int ok=1;
    for(int bit=1;bit<=CONFIG_GAME;bit<<=1)
        if((verifyTypes&bit) && !verifySavedConfig(configGetByType(bit)))ok=0;
    verifyResult=ok;
    verifyStatus=0;
}
static int verifyAfterSave(int types)
{
    verifyTypes=types;verifyStatus=1;verifyResult=0;
    guiHandleDeferedIO(&verifyStatus,_l(_STR_SAVING_SETTINGS),IO_CUSTOM_SIMPLEACTION,&verifyConfigFiles);
    return verifyResult;
}
static int itemConfigId;
static config_set_t *itemConfig;

static u8 parentalLockCheckEnabled = 1;

// "main menu submenu"
static submenu_list_t *mainMenu;
// active item in the main menu
static submenu_list_t *mainMenuCurrent;

// "game settings submenu"
static submenu_list_t *gameMenu;
// active item in game settings
static submenu_list_t *gameMenuCurrent;

static submenu_list_t *appMenu;
static submenu_list_t *appMenuCurrent;

static s32 menuSemaId;
static s32 menuListSemaId = -1;
static ee_sema_t menuSema;

static void menuRenameGame(submenu_list_t **submenu)
{
    if (!selected_item->item->current) {
        return;
    }

    if (!gEnableWrite)
        return;

    item_list_t *support = selected_item->item->userdata;

    if (support) {
        if (support->itemRename) {
            if (menuCheckParentalLock() == 0) {
                sfxPlay(SFX_MESSAGE);
                int nameLength = support->itemGetNameLength(support, selected_item->item->current->item.id);
                char newName[nameLength];
                strncpy(newName, selected_item->item->current->item.text, nameLength);
                if (guiShowKeyboard(newName, nameLength)) {
                    guiSwitchScreen(GUI_SCREEN_MAIN);
                    submenuDestroy(submenu);

                    // Only rename the file if the name changed; trying to rename a file with a file name that hasn't changed can cause the file
                    // to be deleted on certain file systems.
                    if (strcmp(newName, selected_item->item->current->item.text) != 0) {
                        support->itemRename(support, selected_item->item->current->item.id, newName);
                        ioPutRequest(IO_MENU_UPDATE_DEFFERED, &support->mode);
                    }
                }
            }
        }
    } else
        guiMsgBox("NULL Support object. Please report", 0, NULL);
}

static void menuDeleteGame(submenu_list_t **submenu)
{
    if (!selected_item->item->current)
        return;

    if (!gEnableWrite)
        return;

    item_list_t *support = selected_item->item->userdata;

    if (support) {
        if (support->itemDelete) {
            if (menuCheckParentalLock() == 0) {
                if (guiMsgBox(_l(_STR_DELETE_WARNING), 1, NULL)) {
                    guiSwitchScreen(GUI_SCREEN_MAIN);
                    submenuDestroy(submenu);
                    support->itemDelete(support, selected_item->item->current->item.id);
                    ioPutRequest(IO_MENU_UPDATE_DEFFERED, &support->mode);
                }
            }
        }
    } else
        guiMsgBox("NULL Support object. Please report", 0, NULL);
}

static void _menuLoadConfig()
{
    WaitSema(menuSemaId);
    if (!itemConfig) {
        item_list_t *list = selected_item->item->userdata;
        itemConfig = list->itemGetConfig(list, itemConfigId);
    }
    actionStatus = 0;
    SignalSema(menuSemaId);
}

static void _menuSaveConfig()
{
    int result;

    WaitSema(menuSemaId);
    result = configWrite(itemConfig);
    if(result)result=verifySavedConfig(itemConfig);
    itemSaveResult=result;
    if(result)itemConfigId = -1; // invalidate only after a verified write
    actionStatus = 0;
    SignalSema(menuSemaId);

    if (!result && !quietConfigSave)
        setErrorMessage(_STR_ERROR_SAVING_SETTINGS);
}

static void _menuRequestConfig()
{
    WaitSema(menuSemaId);
    if (selected_item->item->current != NULL && itemConfigId != selected_item->item->current->item.id) {
        if (itemConfig) {
            configFree(itemConfig);
            itemConfig = NULL;
        }
        item_list_t *list = selected_item->item->userdata;
        if (itemConfigId == -1 || guiInactiveFrames >= list->delay) {
            itemConfigId = selected_item->item->current->item.id;
            ioPutRequest(IO_CUSTOM_SIMPLEACTION, &_menuLoadConfig);
        }
    } else if (itemConfig)
        actionStatus = 0;

    SignalSema(menuSemaId);
}

config_set_t *menuLoadConfig()
{
    actionStatus = 1;
    itemConfigId = -1;
    guiHandleDeferedIO(&actionStatus, _l(_STR_LOADING_SETTINGS), IO_CUSTOM_SIMPLEACTION, &_menuRequestConfig);
    return itemConfig;
}

// we don't want a pop up when transitioning to or refreshing Game Menu gui.
config_set_t *gameMenuLoadConfig(struct UIItem *ui)
{
    actionStatus = 1;
    itemConfigId = -1;
    guiGameHandleDeferedIO(&actionStatus, ui, IO_CUSTOM_SIMPLEACTION, &_menuRequestConfig);
    return itemConfig;
}

int menuSaveConfig(void)
{
    actionStatus = 1;
    guiHandleDeferedIO(&actionStatus, _l(_STR_SAVING_SETTINGS), IO_CUSTOM_SIMPLEACTION, &_menuSaveConfig);
    return itemSaveResult;
}
static void menuAutoSaveGlobal(void)
{
    diaAutoSavePending=0;
    guiGameSaveOSDLanguageGlobalConfig(configGetByType(CONFIG_GAME));
#ifdef PADEMU
    guiGameSavePadEmuGlobalConfig(configGetByType(CONFIG_GAME));
    guiGameSavePadMacroGlobalConfig(configGetByType(CONFIG_GAME));
#endif
    int ok=saveConfig(CONFIG_OPL|CONFIG_NETWORK|CONFIG_GAME,0)==3;
    if(ok && !saveConfigChanged())return;
    if(ok)ok=verifyAfterSave(CONFIG_OPL|CONFIG_NETWORK|CONFIG_GAME);
    modernUISetToast(ok);
}
static int menuAutoSaveGame(void)
{
    diaAutoSavePending=0;
    if(!itemConfig || !selected_item || !selected_item->item->userdata){modernUISetToast(0);return 0;}
    guiGameSaveConfig(itemConfig,selected_item->item->userdata);
    if(!itemConfig->modified && !configGetByType(CONFIG_GAME)->modified)return 1;
    configSetInt(itemConfig,CONFIG_ITEM_CONFIGSOURCE,CONFIG_SOURCE_USER);
    quietConfigSave=1;
    int ok=menuSaveConfig();
    quietConfigSave=0;
    if(saveConfig(CONFIG_GAME,0)!=1)ok=0;
    if(ok)ok=verifyAfterSave(CONFIG_GAME);
    modernUISetToast(ok);
    return ok;
}

static void menuInitMainMenu(void)
{
    if (mainMenu)
        submenuDestroy(&mainMenu);

    // initialize the menu
    submenuAppendItem(&mainMenu, -1, NULL, MENU_SETTINGS, _STR_SETTINGS);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_GFX_SETTINGS, _STR_GFX_SETTINGS);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_AUDIO_SETTINGS, _STR_AUDIO_SETTINGS);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_CONTROLLER_SETTINGS, _STR_CONTROLLER_SETTINGS);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_OSD_LANGUAGE_SETTINGS, _STR_OSD_SETTINGS);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_PARENTAL_LOCK, _STR_PARENLOCKCONFIG);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_NET_CONFIG, _STR_NETCONFIG);
    submenuAppendItem(&mainMenu, -1, strstr(_l(_STR_BACK), "Voltar") ? "Reconectar SMB" : "Reconnect SMB", MENU_NET_RECONNECT, -1);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_NET_UPDATE, _STR_NET_UPDATE);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_START_NBD, _STR_STARTNBD);
    submenuAppendItem(&mainMenu, -1, strstr(_l(_STR_BACK), "Voltar") ? "Configurações do Ember (PS1)" : "Ember Settings (PS1)", MENU_EMBER_SETTINGS, -1);
    submenuAppendItem(&mainMenu, -1, strstr(_l(_STR_BACK), "Voltar") ? "Atualizar BOOT.ELF (MC1)" : "Update BOOT.ELF (MC1)", MENU_UPDATE_BOOT_ELF, -1);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_ABOUT, _STR_ABOUT);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_SAVE_CHANGES, _STR_SAVE_CHANGES);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_EXIT, _STR_EXIT);
    submenuAppendItem(&mainMenu, -1, NULL, MENU_POWER_OFF, _STR_POWEROFF);

    mainMenuCurrent = categoryFirst(mainMenu,0,mainCategory);
}

void menuReinitMainMenu(void)
{
    menuInitMainMenu();
}

void menuInitGameMenu(void)
{
    if (gameMenu)
        submenuDestroy(&gameMenu);

    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    // initialize the menu
    submenuAppendItem(&gameMenu, -1, NULL, GAME_COMPAT_SETTINGS, _STR_COMPAT_SETTINGS);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_CHEAT_SETTINGS, _STR_CHEAT_SETTINGS);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_GSM_SETTINGS, _STR_GSCONFIG);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_VMC_SETTINGS, _STR_VMC_SCREEN);
#ifdef PADEMU
    submenuAppendItem(&gameMenu, -1, pt ? "Jogadores (P1 / P2)" : "Players (P1 / P2)", GAME_USB_PLAYERS_SETTINGS, -1);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_PADEMU_SETTINGS, _STR_PADEMU_SETTINGS);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_PADMACRO_SETTINGS, _STR_PADMACRO_SETTINGS);
#endif
    submenuAppendItem(&gameMenu, -1, pt ? "Favoritar / Desfavoritar" : "Add / Remove Favorite", GAME_TOGGLE_FAVORITE, -1);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_OSD_LANGUAGE_SETTINGS, _STR_OSD_SETTINGS);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_SAVE_CHANGES, _STR_SAVE_CHANGES);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_TEST_CHANGES, _STR_TEST);
    submenuAppendItem(&gameMenu, -1, NULL, GAME_REMOVE_CHANGES, _STR_REMOVE_ALL_SETTINGS);
    if (gEnableWrite) {
        submenuAppendItem(&gameMenu, -1, NULL, GAME_RENAME_GAME, _STR_RENAME);
        submenuAppendItem(&gameMenu, -1, NULL, GAME_DELETE_GAME, _STR_DELETE);
    }

    gameMenuCurrent = gameMenu;
}

void menuInitAppMenu(void)
{
    if (appMenu)
        submenuDestroy(&appMenu);

    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    if (selected_item && selected_item->item && selected_item->item->current) {
        item_list_t *sup = selected_item->item->userdata;
        if (sup && sup->mode == POPS_MODE && popsIsItemEmber(selected_item->item->current->item.id)) {
            int hasCheats = 0;
            popsGetEmberGameInfo(selected_item->item->current->item.id, NULL, 0, NULL, 0, NULL, NULL, 0, NULL, &hasCheats);
            submenuAppendItem(&appMenu, -1, pt ? "Configurações do Ember (Este Jogo)" : "Ember Settings (This Game)", 3, -1);
            if (hasCheats)
                submenuAppendItem(&appMenu, -1, pt ? "Cheats do Ember (Cheats.txt)" : "Ember Cheats (Cheats.txt)", 4, -1);
        }
    }
    submenuAppendItem(&appMenu, -1, pt ? "Favoritar / Desfavoritar" : "Add / Remove Favorite", 2, -1);
    if (gEnableWrite) {
        submenuAppendItem(&appMenu, -1, NULL, 0, _STR_RENAME);
        submenuAppendItem(&appMenu, -1, NULL, 1, _STR_DELETE);
    }

    appMenuCurrent = appMenu;
}

// -------------------------------------------------------------------------------------------
// ---------------------------------------- Menu manipulation --------------------------------
// -------------------------------------------------------------------------------------------
void menuInit()
{
    menu = NULL;
    selected_item = NULL;
    itemConfigId = -1;
    itemConfig = NULL;
    mainMenu = NULL;
    mainMenuCurrent = NULL;
    gameMenu = NULL;
    gameMenuCurrent = NULL;
    appMenu = NULL;
    appMenuCurrent = NULL;
    menuInitMainMenu();

    menuSema.init_count = 1;
    menuSema.max_count = 1;
    menuSema.option = 0;
    menuSemaId = CreateSema(&menuSema);
    if (menuListSemaId < 0) {
        menuListSemaId = sbCreateSemaphore();
    }
}

void menuEnd()
{
    // destroy menu
    menu_list_t *cur = menu;

    while (cur) {
        menu_list_t *td = cur;
        cur = cur->next;

        if (td->item)
            submenuDestroy(&(td->item->submenu));

        menuRemoveHints(td->item);

        free(td);
    }

    submenuDestroy(&mainMenu);
    submenuDestroy(&gameMenu);
    submenuDestroy(&appMenu);

    if (itemConfig) {
        configFree(itemConfig);
        itemConfig = NULL;
    }

    DeleteSema(menuSemaId);
    DeleteSema(menuListSemaId);
    menuListSemaId = -1;
}

static menu_list_t *AllocMenuItem(menu_item_t *item)
{
    menu_list_t *it;

    it = malloc(sizeof(menu_list_t));

    it->prev = NULL;
    it->next = NULL;
    it->item = item;

    return it;
}

void menuAppendItem(menu_item_t *item)
{
    assert(item);

    WaitSema(menuListSemaId);

    if (menu == NULL) {
        menu = AllocMenuItem(item);
        selected_item = menu;
    } else {
        menu_list_t *cur = menu;

        // traverse till the end
        while (cur->next)
            cur = cur->next;

        // create new item
        menu_list_t *newitem = AllocMenuItem(item);

        // link
        cur->next = newitem;
        newitem->prev = cur;
    }

    SignalSema(menuListSemaId);
}

static void refreshMenuPosition(void)
{
    // Find the first menu in the list that is visible and set it as the active menu.
    if (menu == NULL)
        return;

    menu_list_t *cur = menu;
    while (cur->item->visible == 0 && cur->next)
        cur = cur->next;

    if (cur->item->visible == 0) {
        // No visible menu was found, just set the current menu to the first one in the list.
        selected_item = menu;
    } else
        selected_item = cur;
}

void submenuRebuildCache(submenu_list_t *submenu)
{
    while (submenu) {
        if (submenu->item.cache_id)
            free(submenu->item.cache_id);
        if (submenu->item.cache_uid)
            free(submenu->item.cache_uid);

        int size = gTheme->gameCacheCount * sizeof(int);
        submenu->item.cache_id = malloc(size);
        memset(submenu->item.cache_id, -1, size);
        submenu->item.cache_uid = malloc(size);
        memset(submenu->item.cache_uid, -1, size);

        submenu = submenu->next;
    }
}

static submenu_list_t *submenuAllocItem(int icon_id, char *text, int id, int text_id)
{
    submenu_list_t *it = (submenu_list_t *)malloc(sizeof(submenu_list_t));

    it->prev = NULL;
    it->next = NULL;
    it->item.icon_id = icon_id;
    it->item.text = text;
    it->item.text_id = text_id;
    it->item.id = id;
    it->item.cache_id = NULL;
    it->item.cache_uid = NULL;
    submenuRebuildCache(it);

    return it;
}

submenu_list_t *submenuAppendItem(submenu_list_t **submenu, int icon_id, char *text, int id, int text_id)
{
    if (*submenu == NULL) {
        *submenu = submenuAllocItem(icon_id, text, id, text_id);
        return *submenu;
    }

    submenu_list_t *cur = *submenu;

    // traverse till the end
    while (cur->next)
        cur = cur->next;

    // create new item
    submenu_list_t *newitem = submenuAllocItem(icon_id, text, id, text_id);

    // link
    cur->next = newitem;
    newitem->prev = cur;

    return newitem;
}

static void submenuDestroyItem(submenu_list_t *submenu)
{
    free(submenu->item.cache_id);
    free(submenu->item.cache_uid);

    free(submenu);
}

void submenuRemoveItem(submenu_list_t **submenu, int id)
{
    submenu_list_t *cur = *submenu;
    submenu_list_t *prev = NULL;

    while (cur) {
        if (cur->item.id == id) {
            submenu_list_t *next = cur->next;

            if (prev)
                prev->next = cur->next;

            if (*submenu == cur)
                *submenu = next;

            submenuDestroyItem(cur);

            cur = next;
        } else {
            prev = cur;
            cur = cur->next;
        }
    }
}

void submenuDestroy(submenu_list_t **submenu)
{
    // destroy sub menu
    submenu_list_t *cur = *submenu;

    while (cur) {
        submenu_list_t *td = cur;
        cur = cur->next;

        submenuDestroyItem(td);
    }

    *submenu = NULL;
}

void menuAddHint(menu_item_t *menu, int text_id, int icon_id)
{
    // allocate a new hint item
    menu_hint_item_t *hint = malloc(sizeof(menu_hint_item_t));

    hint->text_id = text_id;
    hint->icon_id = icon_id;
    hint->next = NULL;

    if (menu->hints) {
        menu_hint_item_t *top = menu->hints;

        // rewind to end
        for (; top->next; top = top->next)
            ;

        top->next = hint;
    } else {
        menu->hints = hint;
    }
}

void menuRemoveHints(menu_item_t *menu)
{
    while (menu->hints) {
        menu_hint_item_t *hint = menu->hints;
        menu->hints = hint->next;
        free(hint);
    }
}

char *menuItemGetText(menu_item_t *it)
{
    if (it->text_id >= 0)
        return _l(it->text_id);
    else
        return it->text;
}

char *submenuItemGetText(submenu_item_t *it)
{
    if (it->text_id >= 0)
        return _l(it->text_id);
    else
        return it->text;
}

static void swap(submenu_list_t *a, submenu_list_t *b)
{
    submenu_list_t *pa, *nb;
    pa = a->prev;
    nb = b->next;

    a->next = nb;
    b->prev = pa;
    b->next = a;
    a->prev = b;

    if (pa)
        pa->next = b;

    if (nb)
        nb->prev = a;
}

// Sorts the given submenu by comparing favorites first (when support is provided), then on-screen titles
void submenuSortEx(submenu_list_t **submenu, item_list_t *support)
{
    submenu_list_t *head;
    int sorted = 0;

    if ((submenu == NULL) || (*submenu == NULL) || ((*submenu)->next == NULL))
        return;

    head = *submenu;

    while (!sorted) {
        sorted = 1;

        submenu_list_t *tip = head;

        while (tip->next) {
            submenu_list_t *nxt = tip->next;

            int sortMode = modernUIGetSortMode();
            int fav1 = 0, fav2 = 0;
            int play1 = 0, play2 = 0;
            if (support && support->itemGetStartup) {
                const char *s1 = support->itemGetStartup(support, tip->item.id);
                const char *s2 = support->itemGetStartup(support, nxt->item.id);
                if (sortMode == 1) {
                    play1 = modernUIGetPlayCount(s1);
                    play2 = modernUIGetPlayCount(s2);
                } else {
                    fav1 = modernUIIsFavorite(s1);
                    fav2 = modernUIIsFavorite(s2);
                }
            }

            int cmp;
            if (sortMode == 1 && play1 != play2) {
                cmp = play2 - play1; /* Most Played floats to top */
            } else if (sortMode != 1 && fav1 != fav2) {
                cmp = fav2 - fav1; /* Favorites (1) float above non-favorites (0) */
            } else {
                char *txt1 = submenuItemGetText(&tip->item);
                char *txt2 = submenuItemGetText(&nxt->item);
                cmp = strcasecmp(txt1 ? txt1 : "", txt2 ? txt2 : "");
            }

            if (cmp > 0) {
                swap(tip, nxt);

                if (tip == head)
                    head = nxt;

                sorted = 0;
            } else {
                tip = tip->next;
            }
        }
    }

    *submenu = head;
}

void submenuSort(submenu_list_t **submenu)
{
    submenuSortEx(submenu, NULL);
}

static void menuNotifyDisabledTabs(void)
{
    int visibleCount = 0;
    for (menu_list_t *m = menu; m; m = m->next) {
        if (m->item && m->item->visible)
            visibleCount++;
    }
    if (visibleCount <= 1 && (!gHDDStartMode || !gETHStartMode || !gAPPStartMode)) {
        int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
        modernUISetToastMsg(pt
            ? "Ative SMB, HDD, APPS ou PS1 em Menu > Sistema"
            : "Enable SMB, HDD, APPS or PS1 in Menu > System", 1);
    }
}

static int menuItemMatchesFav(submenu_list_t *node)
{
    if (!modernUIGetFavFilter()) return 1;
    if (!node || !selected_item || !selected_item->item) return 0;
    item_list_t *sup = selected_item->item->userdata;
    if (!sup || !sup->itemGetStartup) return 0;
    const char *sid = sup->itemGetStartup(sup, node->item.id);
    return (sid && modernUIIsFavorite(sid));
}

static void menuEnsureValidFavSelection(void)
{
    if (!modernUIGetFavFilter() || !selected_item || !selected_item->item) return;
    if (selected_item->item->current && menuItemMatchesFav(selected_item->item->current)) return;
    for (submenu_list_t *p = selected_item->item->submenu; p; p = p->next) {
        if (menuItemMatchesFav(p)) {
            selected_item->item->current = p;
            selected_item->item->pagestart = p;
            return;
        }
    }
    /* No favorites on this device -> automatically exit Favorites-Only filter */
    modernUISetFavFilter(0);
}

static void menuToggleFavFilter(void)
{
    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    if (!selected_item || !selected_item->item || !selected_item->item->submenu)
        return;
    item_list_t *sup = selected_item->item->userdata;
    if (!sup || !sup->itemGetStartup)
        return;

    int curMode = modernUIGetSortMode();
    int playedCount = 0, favCount = 0;
    submenu_list_t *firstFav = NULL;
    for (submenu_list_t *p = selected_item->item->submenu; p; p = p->next) {
        const char *sid = sup->itemGetStartup(sup, p->item.id);
        if (sid && modernUIGetPlayCount(sid) > 0)
            playedCount++;
        if (sid && modernUIIsFavorite(sid)) {
            if (!firstFav) firstFav = p;
            favCount++;
        }
    }

    int nextMode = 0;
    if (curMode == 0) {
        if (playedCount > 0) nextMode = 1;
        else if (favCount > 0) nextMode = 2;
        else {
            sfxPlay(SFX_CANCEL);
            modernUISetToastMsg(pt ? "Sem favoritos ou partidas registradas (L3 favorita)"
                                   : "No favorites or play history yet (L3 favorites)", 0);
            return;
        }
    } else if (curMode == 1) {
        nextMode = (favCount > 0) ? 2 : 0;
    } else {
        nextMode = 0;
    }

    modernUISetSortMode(nextMode);
    if (selected_item->item->submenu) {
        submenuSortEx(&selected_item->item->submenu, sup);
        if (nextMode == 1) {
            selected_item->item->current = selected_item->item->submenu;
            selected_item->item->pagestart = selected_item->item->submenu;
        } else if (nextMode == 2 && !menuItemMatchesFav(selected_item->item->current) && firstFav) {
            selected_item->item->current = firstFav;
            selected_item->item->pagestart = firstFav;
        }
    }

    sfxPlay(SFX_CONFIRM);
    char msg[64];
    if (nextMode == 1)
        snprintf(msg, sizeof(msg), pt ? "Ordenação: Mais Jogados (%d)" : "Sort: Most Played (%d)", playedCount);
    else if (nextMode == 2)
        snprintf(msg, sizeof(msg), pt ? "Filtro: Somente Favoritos (%d)" : "Filter: Favorites Only (%d)", favCount);
    else
        snprintf(msg, sizeof(msg), "%s", pt ? "Ordenação: Todos (A–Z)" : "Sort: All Games (A–Z)");
    modernUISetToastMsg(msg, 1);
}

static void menuToggleCurrentFavorite(void)
{
    if (!selected_item || !selected_item->item || !selected_item->item->current)
        return;
    item_list_t *support = selected_item->item->userdata;
    if (!support || !support->itemGetStartup)
        return;
    submenu_list_t *cur = selected_item->item->current;
    const char *startup = support->itemGetStartup(support, cur->item.id);
    if (!startup || !*startup)
        return;

    int nowFav = modernUIToggleFavorite(startup);
    if (gAutosort && selected_item->item->submenu) {
        submenuSortEx(&selected_item->item->submenu, support);
        selected_item->item->current = cur;
        selected_item->item->pagestart = cur;
    }
    if (!nowFav && modernUIGetFavFilter())
        menuEnsureValidFavSelection();
    sfxPlay(SFX_CONFIRM);
    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    modernUISetToastMsg(nowFav
        ? (pt ? "Adicionado aos Favoritos" : "Added to Favorites")
        : (pt ? "Removido dos Favoritos" : "Removed from Favorites"), 1);
}

static void menuNextH()
{
    if (!selected_item)
        return;
    struct menu_list *next = selected_item->next;
    while (next != NULL && next->item->visible == 0)
        next = next->next;

    // If we found a valid menu transition to it.
    if (next != NULL) {
        selected_item = next;
        itemConfigId = -1;
        modernUIClearSearchBadge();
        menuEnsureValidFavSelection();
        sfxPlay(SFX_CURSOR);
    } else {
        menuNotifyDisabledTabs();
    }
}

static void menuPrevH()
{
    if (!selected_item)
        return;
    struct menu_list *prev = selected_item->prev;
    while (prev != NULL && prev->item->visible == 0)
        prev = prev->prev;

    if (prev != NULL) {
        selected_item = prev;
        itemConfigId = -1;
        modernUIClearSearchBadge();
        menuEnsureValidFavSelection();
        sfxPlay(SFX_CURSOR);
    } else {
        menuNotifyDisabledTabs();
    }
}

static void menuFirstPage()
{
    submenu_list_t *cur = selected_item->item->current;
    if (cur) {
        if (cur->prev) {
            sfxPlay(SFX_CURSOR);
        }

        selected_item->item->current = selected_item->item->submenu;
        selected_item->item->pagestart = selected_item->item->current;
    }
}

static void menuLastPage()
{
    submenu_list_t *cur = selected_item->item->current;
    if (cur) {
        if (cur->next) {
            sfxPlay(SFX_CURSOR);
        }
        while (cur->next)
            cur = cur->next; // go to end

        selected_item->item->current = cur;

        int itms = ((items_list_t *)gTheme->itemsList->extended)->displayedItems;
        while (--itms && cur->prev) // and move back to have a full page
            cur = cur->prev;

        selected_item->item->pagestart = cur;
    }
}

static void menuNextV()
{
    submenu_list_t *cur = selected_item->item->current;

    if (modernUIGetFavFilter()) {
        submenu_list_t *p = cur ? cur->next : selected_item->item->submenu;
        while (p && !menuItemMatchesFav(p)) p = p->next;
        if (!p) {
            for (p = selected_item->item->submenu; p && p != cur; p = p->next) {
                if (menuItemMatchesFav(p)) break;
            }
        }
        if (p && p != cur && menuItemMatchesFav(p)) {
            selected_item->item->current = p;
            selected_item->item->pagestart = p;
            sfxPlay(SFX_CURSOR);
        }
        return;
    }

    if (cur && cur->next) {
        selected_item->item->current = cur->next;
        sfxPlay(SFX_CURSOR);

        // if the current item is beyond the page start, move the page start one page down
        cur = selected_item->item->pagestart;
        int itms = ((items_list_t *)gTheme->itemsList->extended)->displayedItems + 1;
        while (--itms && cur)
            if (selected_item->item->current == cur)
                return;
            else
                cur = cur->next;

        selected_item->item->pagestart = selected_item->item->current;
    } else { // wrap to start
        menuFirstPage();
    }
}

static void menuPrevV()
{
    submenu_list_t *cur = selected_item->item->current;

    if (modernUIGetFavFilter()) {
        submenu_list_t *p = cur ? cur->prev : NULL;
        while (p && !menuItemMatchesFav(p)) p = p->prev;
        if (!p) {
            submenu_list_t *tail = selected_item->item->submenu;
            while (tail && tail->next) tail = tail->next;
            for (p = tail; p && p != cur; p = p->prev) {
                if (menuItemMatchesFav(p)) break;
            }
        }
        if (p && p != cur && menuItemMatchesFav(p)) {
            selected_item->item->current = p;
            selected_item->item->pagestart = p;
            sfxPlay(SFX_CURSOR);
        }
        return;
    }

    if (cur && cur->prev) {
        selected_item->item->current = cur->prev;
        sfxPlay(SFX_CURSOR);

        // if the current item is on the page start, move the page start one page up
        if (selected_item->item->pagestart == cur) {
            int itms = ((items_list_t *)gTheme->itemsList->extended)->displayedItems + 1; // +1 because the selection will move as well
            while (--itms && selected_item->item->pagestart->prev)
                selected_item->item->pagestart = selected_item->item->pagestart->prev;
        }
    } else { // wrap to end
        menuLastPage();
    }
}

static void menuNextPage()
{
    submenu_list_t *cur = selected_item->item->pagestart;

    if (cur && cur->next) {
        int itms = ((items_list_t *)gTheme->itemsList->extended)->displayedItems + 1;
        sfxPlay(SFX_CURSOR);

        while (--itms && cur->next)
            cur = cur->next;

        selected_item->item->current = cur;
        selected_item->item->pagestart = selected_item->item->current;
    } else { // wrap to start
        menuFirstPage();
    }
}

static void menuPrevPage()
{
    submenu_list_t *cur = selected_item->item->pagestart;

    if (cur && cur->prev) {
        int itms = ((items_list_t *)gTheme->itemsList->extended)->displayedItems + 1;
        sfxPlay(SFX_CURSOR);

        while (--itms && cur->prev)
            cur = cur->prev;

        selected_item->item->current = cur;
        selected_item->item->pagestart = selected_item->item->current;
    } else { // wrap to end
        menuLastPage();
    }
}

static char itemInitialChar(submenu_list_t *node)
{
    if (!node) return '#';
    const char *s = submenuItemGetText(&node->item);
    if (!s || !*s) return '#';
    unsigned char c = (unsigned char)s[0];
    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return (char)c;
    return '#';
}

static void menuJumpLetter(int dir)
{
    submenu_list_t *cur = selected_item->item->current;
    if (!cur) return;
    char curCh = itemInitialChar(cur);
    submenu_list_t *p = dir > 0 ? cur->next : cur->prev;
    while (p && (!menuItemMatchesFav(p) || itemInitialChar(p) == curCh))
        p = dir > 0 ? p->next : p->prev;
    if (!p) {
        /* Wrap around */
        p = selected_item->item->submenu;
        if (dir > 0) {
            while (p && !menuItemMatchesFav(p)) p = p->next;
        } else if (p) {
            while (p->next) p = p->next;
            while (p && !menuItemMatchesFav(p)) p = p->prev;
            if (p) {
                char lastCh = itemInitialChar(p);
                submenu_list_t *firstMatch = p;
                for (submenu_list_t *q = p->prev; q; q = q->prev) {
                    if (!menuItemMatchesFav(q)) continue;
                    if (itemInitialChar(q) != lastCh) break;
                    firstMatch = q;
                }
                p = firstMatch;
            }
        }
    } else if (dir < 0) {
        /* Jump to first matching item of that previous letter */
        char targetCh = itemInitialChar(p);
        submenu_list_t *firstMatch = p;
        for (submenu_list_t *q = p->prev; q; q = q->prev) {
            if (!menuItemMatchesFav(q)) continue;
            if (itemInitialChar(q) != targetCh) break;
            firstMatch = q;
        }
        p = firstMatch;
    }
    if (p && p != cur && menuItemMatchesFav(p)) {
        selected_item->item->current = p;
        selected_item->item->pagestart = p;
        modernUISetLetterBadge(itemInitialChar(p));
        sfxPlay(SFX_CURSOR);
    } else if (!modernUIGetFavFilter()) {
        if (dir > 0) menuNextPage();
        else menuPrevPage();
    }
}

static int strContainsCI(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0;
        while (i < nlen && h[i]) {
            unsigned char a = (unsigned char)h[i];
            unsigned char b = (unsigned char)needle[i];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
            i++;
        }
        if (i == nlen) return 1;
    }
    return 0;
}

static char gActiveSearchQuery[32] = "";

static void menuSearchJumpNext(int showToast)
{
    if (!selected_item || !selected_item->item || !selected_item->item->submenu || !gActiveSearchQuery[0])
        return;
    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    submenu_list_t *start = selected_item->item->current ? selected_item->item->current->next : selected_item->item->submenu;
    submenu_list_t *found = NULL;
    int matches = 0, matchIdx = 0;

    for (submenu_list_t *p = selected_item->item->submenu; p; p = p->next) {
        if (strContainsCI(submenuItemGetText(&p->item), gActiveSearchQuery))
            matches++;
    }
    for (submenu_list_t *p = start; p; p = p->next) {
        if (strContainsCI(submenuItemGetText(&p->item), gActiveSearchQuery)) {
            found = p;
            break;
        }
    }
    if (!found) {
        for (submenu_list_t *p = selected_item->item->submenu; p && p != start; p = p->next) {
            if (strContainsCI(submenuItemGetText(&p->item), gActiveSearchQuery)) {
                found = p;
                break;
            }
        }
    }

    if (found) {
        int curMatch = 0;
        for (submenu_list_t *p = selected_item->item->submenu; p; p = p->next) {
            if (strContainsCI(submenuItemGetText(&p->item), gActiveSearchQuery)) {
                curMatch++;
                if (p == found) {
                    matchIdx = curMatch;
                    break;
                }
            }
        }
        selected_item->item->current = found;
        selected_item->item->pagestart = found;
        modernUISetSearchBadge(gActiveSearchQuery, matchIdx, matches);
        sfxPlay(showToast ? SFX_CONFIRM : SFX_CURSOR);
        if (showToast) {
            char msg[96];
            snprintf(msg, sizeof(msg), pt ? "%d encontrado(s) para \"%s\"" : "%d match(es) for \"%s\"", matches, gActiveSearchQuery);
            modernUISetToastMsg(msg, 1);
        }
    } else {
        gActiveSearchQuery[0] = '\0';
        modernUIClearSearchBadge();
        sfxPlay(SFX_CANCEL);
        modernUISetToastMsg(pt ? "Nenhum jogo encontrado" : "No matching game found", 0);
    }
}

static void menuSearchGame(void)
{
    static char lastQuery[32] = "";
    if (!selected_item || !selected_item->item || !selected_item->item->submenu)
        return;

    /* If an active search badge with multiple matches is shown, R3 cycles to next match immediately! */
    if (modernUIHasSearchBadge() && gActiveSearchQuery[0]) {
        int matches = 0;
        for (submenu_list_t *p = selected_item->item->submenu; p; p = p->next) {
            if (strContainsCI(submenuItemGetText(&p->item), gActiveSearchQuery))
                matches++;
        }
        if (matches > 1) {
            menuSearchJumpNext(0);
            return;
        }
    }

    int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
    char query[32];
    strncpy(query, lastQuery, sizeof(query) - 1);
    query[sizeof(query) - 1] = '\0';
    if (!diaShowKeyb(query, sizeof(query), 0, pt ? "Buscar jogo" : "Search game"))
        return;
    if (!query[0]) {
        gActiveSearchQuery[0] = '\0';
        modernUIClearSearchBadge();
        return;
    }
    strncpy(lastQuery, query, sizeof(lastQuery) - 1);
    lastQuery[sizeof(lastQuery) - 1] = '\0';
    strncpy(gActiveSearchQuery, query, sizeof(gActiveSearchQuery) - 1);
    gActiveSearchQuery[sizeof(gActiveSearchQuery) - 1] = '\0';
    menuSearchJumpNext(1);
}

void menuSetSelectedItem(menu_item_t *item)
{
    menu_list_t *itm = menu;

    while (itm) {
        if (itm->item == item) {
            selected_item = itm;
            return;
        }

        itm = itm->next;
    }
}

void menuRenderMenu()
{
    guiDrawBGPlasma();

    if (!mainMenu)
        return;

    // draw the animated menu
    if (!mainMenuCurrent)
        mainMenuCurrent = mainMenu;

    modernUICategories(_l(_STR_MENU),NULL,mainMenu,mainMenuCurrent,mainCategory,0);

    // hints
    modernUICategoryHints();
}

int menuSetParentalLockCheckState(int enabled)
{
    int wasEnabled;

    wasEnabled = parentalLockCheckEnabled;
    parentalLockCheckEnabled = enabled ? 1 : 0;

    return wasEnabled;
}

int menuCheckParentalLock(void)
{
    const char *parentalLockPassword;
    char password[CONFIG_KEY_VALUE_LEN];
    int result;

    result = 0; // Default to unlocked.
    if (parentalLockCheckEnabled) {
        config_set_t *configOPL = configGetByType(CONFIG_OPL);

        // Prompt for password, only if one was set.
        if (configGetStr(configOPL, CONFIG_OPL_PARENTAL_LOCK_PWD, &parentalLockPassword) && (parentalLockPassword[0] != '\0')) {
            password[0] = '\0';
            if (diaShowKeyb(password, CONFIG_KEY_VALUE_LEN, 1, _l(_STR_PARENLOCK_ENTER_PASSWORD_TITLE))) {
                if (strncmp(parentalLockPassword, password, CONFIG_KEY_VALUE_LEN) == 0) {
                    result = 0;
                    parentalLockCheckEnabled = 0; // Stop asking for the password.
                } else if (strncmp(OPL_PARENTAL_LOCK_MASTER_PASS, password, CONFIG_KEY_VALUE_LEN) == 0) {
                    guiMsgBox(_l(_STR_PARENLOCK_DISABLE_WARNING), 0, NULL);

                    configRemoveKey(configOPL, CONFIG_OPL_PARENTAL_LOCK_PWD);
                    saveConfig(CONFIG_OPL, 1);

                    result = 0;
                    parentalLockCheckEnabled = 0; // Stop asking for the password.
                } else {
                    guiMsgBox(_l(_STR_PARENLOCK_PASSWORD_INCORRECT), 0, NULL);
                    result = EACCES;
                }
            } else // User aborted.
                result = EACCES;
        }
    }

    return result;
}

void menuHandleInputMenu()
{
    if (!mainMenu)
        return;

    if (!mainMenuCurrent)
        mainMenuCurrent = mainMenu;

    int tabDir = (getKeyOn(KEY_L1) || getKeyOn(KEY_LEFT)) ? -1 : ((getKeyOn(KEY_R1) || getKeyOn(KEY_RIGHT)) ? 1 : 0);
    if (tabDir) {
        sfxPlay(SFX_CURSOR);
        mainMenuCurrent = categoryChange(mainMenu, mainMenuCurrent, tabDir, 5, mainCategory);
    }
    int direction = getKey(KEY_UP) ? -1 : getKey(KEY_DOWN) ? 1 : 0;
    if (direction) {
        sfxPlay(SFX_CURSOR);
        mainMenuCurrent = categoryMove(mainMenu, mainMenuCurrent, direction, mainCategory);
    }
    modernUISetCategory(0, mainCategory(mainMenuCurrent->item.id));
    if (mainCategory(mainMenuCurrent->item.id) == 0 && getKeyOn(KEY_SQUARE)) {
        sfxPlay(SFX_CONFIRM);
        ouroborosCrtCalibrate();
        readPads();
        return;
    }
#ifdef PADEMU
    if (mainCategory(mainMenuCurrent->item.id) == 2 && getKeyOn(KEY_SQUARE)) {
        sfxPlay(SFX_CONFIRM);
        int previous = gUsbPlayerPreference;
        gUsbPlayerPreference = modernUIUSBPlayers(previous);
        if (previous != gUsbPlayerPreference) menuAutoSaveGlobal();
        readPads();
        return;
    }
#endif
    int back = getKeyOn(KEY_START) || getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE);
    if (back) {
        if (gAPPStartMode || gETHStartMode || gBDMStartMode || gHDDStartMode) {
            guiSwitchScreen(GUI_SCREEN_MAIN);
            refreshMenuPosition();
        }
        readPads();
        return;
    }

    if (getKeyOn(gSelectButton)) {

        // execute the item via looking at the id of it
        int id = mainMenuCurrent->item.id;

        sfxPlay(SFX_CONFIRM);

        if (id == MENU_SETTINGS) {
            if (menuCheckParentalLock() == 0)
                guiShowConfig();
        } else if (id == MENU_GFX_SETTINGS) {
            if (menuCheckParentalLock() == 0) {
                int oldAccent=gModernAccent;
                guiShowUIConfig();
                if(oldAccent!=gModernAccent)diaAutoSavePending=1;
            }
        } else if (id == MENU_AUDIO_SETTINGS) {
            if (menuCheckParentalLock() == 0)
                guiShowAudioConfig();
        } else if (id == MENU_CONTROLLER_SETTINGS) {
            if (menuCheckParentalLock() == 0)
                guiShowControllerConfig();
        } else if (id == MENU_OSD_LANGUAGE_SETTINGS) {
            if (menuCheckParentalLock() == 0)
                guiGameShowOSDLanguageConfig(1);
        } else if (id == MENU_PARENTAL_LOCK) {
            if (menuCheckParentalLock() == 0)
                guiShowParentalLockConfig();
        } else if (id == MENU_NET_CONFIG) {
            if (menuCheckParentalLock() == 0)
                guiShowNetConfig();
        } else if (id == MENU_NET_RECONNECT) {
            if (menuCheckParentalLock() == 0) {
                int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
                if (gETHStartMode != START_MODE_AUTO) {
                    gETHStartMode = START_MODE_AUTO;
                    diaAutoSavePending = 1;
                }
                ethForceReconnect();
                modernUIReset();
                applyConfig(-1, -1, 0);
                modernUISetToastMsg(pt ? "Reconectando ao SMB..." : "Reconnecting SMB...", 1);
                guiSwitchScreen(GUI_SCREEN_MAIN);
                refreshMenuPosition();
            }
        } else if (id == MENU_NET_UPDATE) {
            if (menuCheckParentalLock() == 0)
                guiShowNetCompatUpdate();
        } else if (id == MENU_START_NBD) {
            if (menuCheckParentalLock() == 0)
                handleLwnbdSrv();
        } else if (id == MENU_EMBER_SETTINGS) {
            if (menuCheckParentalLock() == 0)
                emberUIEditGlobalSettings();
        } else if (id == MENU_UPDATE_BOOT_ELF) {
            if (menuCheckParentalLock() == 0)
                ouroborosRunBootUpdater();
        } else if (id == MENU_ABOUT) {
            guiShowAbout();
        } else if (id == MENU_SAVE_CHANGES) {
            if(menuCheckParentalLock()==0) {
                menuAutoSaveGlobal();
                menuSetParentalLockCheckState(1);
            }
        } else if (id == MENU_EXIT) {
            if (guiMsgBox(_l(_STR_CONFIRMATION_EXIT), 1, NULL))
                sysExecExit();
        } else if (id == MENU_POWER_OFF) {
            if (guiMsgBox(_l(_STR_CONFIRMATION_POFF), 1, NULL))
                sysPowerOff();
        }

        if(diaAutoSavePending)menuAutoSaveGlobal();
        // so the exit press wont propagate twice
        readPads();
    }

    if (getKeyOn(KEY_START) || getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
        // Check if there is anything to show the user, at all.
        if (gAPPStartMode || gETHStartMode || gBDMStartMode || gHDDStartMode) {
            guiSwitchScreen(GUI_SCREEN_MAIN);
            refreshMenuPosition();
        }
    }
}

void menuRenderMain(void)
{
    if(!selected_item || !selected_item->item){
        WaitSema(menuSemaId);
        modernUIRender(menu,NULL);
        SignalSema(menuSemaId);
        return;
    }
    item_list_t *list = selected_item->item->userdata;
    /* Do NOT call _menuRequestConfig() here: modernUIRender() never uses itemConfig,
     * and loading .cfg on every game switch blocks menuSemaId + delays USB/SMB artwork!
     * menuRenderInfo() and gameMenuLoadConfig() load itemConfig on demand. */
    WaitSema(menuSemaId);
    gTheme->itemsList = list->mode == APP_MODE ? gTheme->appsItemsList : gTheme->gamesItemsList;
    modernUIRender(menu, selected_item);
    SignalSema(menuSemaId);
}

void menuHandleInputMain()
{
    if(!selected_item || !selected_item->item){
        if(getKeyOn(KEY_START)){menuInitMainMenu();guiSwitchScreen(GUI_SCREEN_MENU);}
        DisableCron=1;
        return;
    }
    if(!selected_item->item->current){
        item_list_t *list=selected_item->item->userdata;
        if(getKey(KEY_LEFT))menuPrevH();
        else if(getKey(KEY_RIGHT))menuNextH();
        else if(getKeyOn(KEY_START)){menuInitMainMenu();guiSwitchScreen(GUI_SCREEN_MENU);}
        else if(getKeyOn(KEY_SELECT)){
            modernUIReset();
            if (list && list->mode == ETH_MODE && gNetworkStartup != 0) {
                int pt = strstr(_l(_STR_BACK), "Voltar") != NULL;
                if (gETHStartMode != START_MODE_AUTO)
                    gETHStartMode = START_MODE_AUTO;
                ethForceReconnect();
                applyConfig(-1, -1, 0);
                modernUISetToastMsg(pt ? "Reconectando ao SMB..." : "Reconnecting SMB...", 1);
            } else {
                selected_item->item->refresh(selected_item->item);
            }
        } else if(list && !list->enabled){
            if(getKeyOn(KEY_CROSS))selected_item->item->execCross(selected_item->item);
            else if(getKeyOn(KEY_CIRCLE))selected_item->item->execCircle(selected_item->item);
        }
        DisableCron=1;
        return;
    }
    if (getKey(KEY_LEFT)) {
        menuPrevH();
    } else if (getKey(KEY_RIGHT)) {
        menuNextH();
    } else if (getKey(KEY_UP)) {
        menuPrevV();
    } else if (getKey(KEY_DOWN)) {
        menuNextV();
    } else if (getKeyOn(KEY_CROSS)) {
        item_list_t *list = selected_item->item->userdata;
        if (gSelectButton == KEY_CROSS) {
            int isShareEntry = (list && list->mode == ETH_MODE && list->itemGetStartup &&
                                selected_item->item->current &&
                                strcmp(list->itemGetStartup(list, selected_item->item->current->item.id), "SHARE") == 0);
            if (list && list->mode != APP_MODE && !isShareEntry) {
                keepcaseBox3DOpen(selected_item);
                guiSwitchScreen(GUI_SCREEN_BOX3D);
            } else {
                selected_item->item->execCross(selected_item->item);
            }
        } else if (modernUIHasSearchBadge()) {
            gActiveSearchQuery[0] = '\0';
            modernUIClearSearchBadge();
            sfxPlay(SFX_CANCEL);
        }
    } else if (getKeyOn(KEY_TRIANGLE)) {
        selected_item->item->execTriangle(selected_item->item);
    } else if (getKeyOn(KEY_CIRCLE)) {
        item_list_t *list = selected_item->item->userdata;
        if (gSelectButton == KEY_CIRCLE) {
            int isShareEntry = (list && list->mode == ETH_MODE && list->itemGetStartup &&
                                selected_item->item->current &&
                                strcmp(list->itemGetStartup(list, selected_item->item->current->item.id), "SHARE") == 0);
            if (list && list->mode != APP_MODE && !isShareEntry) {
                keepcaseBox3DOpen(selected_item);
                guiSwitchScreen(GUI_SCREEN_BOX3D);
            } else {
                selected_item->item->execCircle(selected_item->item);
            }
        } else if (modernUIHasSearchBadge()) {
            gActiveSearchQuery[0] = '\0';
            modernUIClearSearchBadge();
            sfxPlay(SFX_CANCEL);
        }
    } else if (getKeyOn(KEY_SQUARE)) {
        modernUIInfoCloseFullscreen();
        selected_item->item->execSquare(selected_item->item);
    } else if (getKeyOn(KEY_START)) {
        // reinit main menu - show/hide items valid in the active context
        menuInitMainMenu();
        guiSwitchScreen(GUI_SCREEN_MENU);
    } else if (getKeyOn(KEY_L3)) {
        if (getKeyPressed(KEY_SELECT))
            ioPutRequest(IO_CUSTOM_SIMPLEACTION, &cacheSaveDiagnostics);
        else
            menuToggleCurrentFavorite();
    } else if (getKeyOn(KEY_R3)) {
        menuSearchGame();
        readPads();
    } else if (getKeyOn(KEY_SELECT)) {
        modernUIReset();
        modernUIClearSearchBadge();
        gActiveSearchQuery[0] = '\0';
        selected_item->item->refresh(selected_item->item);
    } else if (getKey(KEY_L1)) {
        menuJumpLetter(-1);
    } else if (getKey(KEY_R1)) {
        menuJumpLetter(1);
    } else if (getKeyOn(KEY_L2)) { /* Toggle Favorites-Only filter */
        menuToggleFavFilter();
    } else if (getKeyOn(KEY_R2)) { /* Jump to first/last game */
        if (selected_item->item->current && !selected_item->item->current->next)
            menuFirstPage();
        else
            menuLastPage();
    }

    // Last Played Auto Start
    if (RemainSecs < 0) {
        DisableCron = 1; // Disable Counter
        if (gSelectButton == KEY_CIRCLE)
            selected_item->item->execCircle(selected_item->item);
        else
            selected_item->item->execCross(selected_item->item);
    }
}

void menuRenderInfo(void)
{
    item_list_t *list = selected_item->item->userdata;
    _menuRequestConfig();
    WaitSema(menuSemaId);
    modernUIInfo(selected_item, selected_item->item->current, itemConfig);
    SignalSema(menuSemaId);
    gTheme->itemsList = (list && list->mode == APP_MODE) ? gTheme->appsItemsList : gTheme->gamesItemsList;
}

void menuHandleInputInfo()
{
    int btnBack = (gSelectButton == KEY_CIRCLE) ? KEY_CROSS : KEY_CIRCLE;
    if (modernUIInfoGetFullscreen()) {
        if (getKeyOn(KEY_LEFT) || getKeyOn(KEY_L1)) {
            modernUIInfoStepFullscreen(selected_item, -1);
            sfxPlay(SFX_CURSOR);
        } else if (getKeyOn(KEY_RIGHT) || getKeyOn(KEY_R1)) {
            modernUIInfoStepFullscreen(selected_item, 1);
            sfxPlay(SFX_CURSOR);
        } else if (getKeyOn(KEY_SQUARE) || getKeyOn(btnBack)) {
            modernUIInfoCloseFullscreen();
            sfxPlay(SFX_CANCEL);
        }
        return;
    }

    if (getKeyOn(KEY_SQUARE)) {
        modernUIInfoToggleFullscreen(selected_item);
    } else if (getKeyOn(KEY_TRIANGLE)) {
        menuToggleCurrentFavorite();
    } else if (getKeyOn(KEY_CROSS)) {
        if (gSelectButton == KEY_CIRCLE) {
            modernUIInfoCloseFullscreen();
            guiSwitchScreen(GUI_SCREEN_MAIN);
        } else
            selected_item->item->execCross(selected_item->item);
    } else if (getKey(KEY_UP)) {
        menuPrevV();
    } else if (getKey(KEY_DOWN)) {
        menuNextV();
    } else if (getKeyOn(KEY_CIRCLE)) {
        if (gSelectButton == KEY_CROSS) {
            modernUIInfoCloseFullscreen();
            guiSwitchScreen(GUI_SCREEN_MAIN);
        } else
            selected_item->item->execCircle(selected_item->item);
    } else if (getKey(KEY_L1)) {
        menuPrevPage();
    } else if (getKey(KEY_R1)) {
        menuNextPage();
    } else if (getKeyOn(KEY_L2)) {
        menuFirstPage();
    } else if (getKeyOn(KEY_R2)) {
        menuLastPage();
    }
}

void menuRenderGameMenu()
{
    guiDrawBGPlasma();

    if (!gameMenu)
        return;

    // If the device menu that has the selected game suddenly goes invisible (device was removed), switch
    // back to the game list menu.
    if (selected_item->item->visible == 0) {
        guiSwitchScreen(GUI_SCREEN_MAIN);
        return;
    }

    // If we enter the game settings menu and there's no selected item bail out. I'm not entirely sure how we get into
    // this state but it seems to happen on some consoles when transitioning from the game settings menu back to the game
    // list menu.
    if (selected_item->item->current == NULL)
        return;

    // draw the animated menu
    if (!gameMenuCurrent)
        gameMenuCurrent = gameMenu;

    modernUICategories(submenuItemGetText(&selected_item->item->current->item),gameConfigSource(),gameMenu,gameMenuCurrent,gameCategory,1);

    // hints
    modernUICategoryHints();
}

void menuHandleInputGameMenu()
{
    if (!gameMenu)
        return;

    if (!gameMenuCurrent)
        gameMenuCurrent = gameMenu;

    int tabDir = (getKeyOn(KEY_L1) || getKeyOn(KEY_LEFT)) ? -1 : ((getKeyOn(KEY_R1) || getKeyOn(KEY_RIGHT)) ? 1 : 0);
    if (tabDir) {
        sfxPlay(SFX_CURSOR);
        gameMenuCurrent = categoryChange(gameMenu, gameMenuCurrent, tabDir, 5, gameCategory);
    }
    int direction = getKey(KEY_UP) ? -1 : getKey(KEY_DOWN) ? 1 : 0;
    if (direction) {
        sfxPlay(SFX_CURSOR);
        gameMenuCurrent = categoryMove(gameMenu, gameMenuCurrent, direction, gameCategory);
    }
    modernUISetCategory(1, gameCategory(gameMenuCurrent->item.id));
    int back = getKeyOn(KEY_START) || getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE);
    if (back) {
        guiSwitchScreen(GUI_SCREEN_MAIN);
        readPads();
        return;
    }

    if (getKeyOn(gSelectButton)) {

        // execute the item via looking at the id of it
        int menuID = gameMenuCurrent->item.id;

        sfxPlay(SFX_CONFIRM);

        if (menuID == GAME_COMPAT_SETTINGS) {
            char previousID[32],currentID[32];
            diaGetString(diaCompatConfig,COMPAT_GAMEID,previousID,sizeof(previousID));
            guiGameShowCompatConfig(selected_item->item->current->item.id, selected_item->item->userdata, itemConfig);
            diaGetString(diaCompatConfig,COMPAT_GAMEID,currentID,sizeof(currentID));
            if(strcmp(previousID,currentID))diaAutoSavePending=1;
        } else if (menuID == GAME_CHEAT_SETTINGS) {
            guiGameShowCheatConfig();
        } else if (menuID == GAME_GSM_SETTINGS) {
            guiGameShowGSConfig();
        } else if (menuID == GAME_VMC_SETTINGS) {
            char previous[2][32];
            configGetVMC(itemConfig,previous[0],sizeof(previous[0]),0);
            configGetVMC(itemConfig,previous[1],sizeof(previous[1]),1);
            guiGameShowVMCMenu(selected_item->item->current->item.id, selected_item->item->userdata);
            for(struct UIItem *p=diaVMCConfig;p->type!=UI_TERMINATOR;p++) {
                int slot=p->id==COMPAT_VMC1_DEFINE?0:(p->id==COMPAT_VMC2_DEFINE?1:-1);
                if(slot>=0 && p->type==UI_BUTTON && strcmp(previous[slot],p->label.text?p->label.text:""))diaAutoSavePending=1;
            }
#ifdef PADEMU
        } else if (menuID == GAME_USB_PLAYERS_SETTINGS) {
            int previous=gUsbPlayerPreference;
            gUsbPlayerPreference=modernUIUSBPlayers(previous);
            if(previous!=gUsbPlayerPreference) {
                int saved=saveConfig(CONFIG_OPL,0)==1;
                if(saved)saved=verifyAfterSave(CONFIG_OPL);
                modernUISetToast(saved);
            }
        } else if (menuID == GAME_PADEMU_SETTINGS) {
            guiGameShowPadEmuConfig(0);
        } else if (menuID == GAME_PADMACRO_SETTINGS) {
            guiGameShowPadMacroConfig(0);
#endif
        } else if (menuID == GAME_TOGGLE_FAVORITE) {
            menuToggleCurrentFavorite();
        } else if (menuID == GAME_OSD_LANGUAGE_SETTINGS) {
            guiGameShowOSDLanguageConfig(0);
        } else if (menuID == GAME_SAVE_CHANGES) {
            if(menuAutoSaveGame())
                guiGameLoadConfig(selected_item->item->userdata,gameMenuLoadConfig(NULL));
            menuSetParentalLockCheckState(1);
        } else if (menuID == GAME_TEST_CHANGES) {
            guiGameTestSettings(selected_item->item->current->item.id, selected_item->item->userdata, itemConfig);
        } else if (menuID == GAME_REMOVE_CHANGES) {
            if (guiGameShowRemoveSettings(itemConfig, configGetByType(CONFIG_GAME))) {
                guiGameLoadConfig(selected_item->item->userdata, gameMenuLoadConfig(NULL));
            }
        } else if (menuID == GAME_RENAME_GAME) {
            menuRenameGame(&gameMenu);
        } else if (menuID == GAME_DELETE_GAME) {
            menuDeleteGame(&gameMenu);
        }
        if(diaAutoSavePending)menuAutoSaveGame();
        // so the exit press wont propagate twice
        readPads();
    }

    if (getKeyOn(KEY_START) || getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
        guiSwitchScreen(GUI_SCREEN_MAIN);
    }
}

void menuRenderAppMenu()
{
    guiDrawBGPlasma();

    if (!appMenu)
        return;

    // draw the animated menu
    if (!appMenuCurrent)
        appMenuCurrent = appMenu;

    modernUIList(_l(_STR_APPS),submenuItemGetText(&selected_item->item->current->item),appMenu,appMenuCurrent);

    // hints
    guiDrawSubMenuHints();
}

void menuHandleInputAppMenu()
{
    if (!appMenu)
        return;

    if (!appMenuCurrent)
        appMenuCurrent = appMenu;

    if (getKey(KEY_UP)) {
        sfxPlay(SFX_CURSOR);
        if (appMenuCurrent->prev)
            appMenuCurrent = appMenuCurrent->prev;
        else // rewind to the last item
            while (appMenuCurrent->next)
                appMenuCurrent = appMenuCurrent->next;
    }

    if (getKey(KEY_DOWN)) {
        sfxPlay(SFX_CURSOR);
        if (appMenuCurrent->next)
            appMenuCurrent = appMenuCurrent->next;
        else
            appMenuCurrent = appMenu;
    }

    if (getKeyOn(gSelectButton)) {
        // execute the item via looking at the id of it
        int menuID = appMenuCurrent->item.id;

        sfxPlay(SFX_CONFIRM);

        if (menuID == 0) {
            menuRenameGame(&appMenu);
        } else if (menuID == 1) {
            menuDeleteGame(&appMenu);
        } else if (menuID == 2) {
            menuToggleCurrentFavorite();
            guiSwitchScreen(GUI_SCREEN_MAIN);
        } else if (menuID == 3 || menuID == 4) {
            if (selected_item && selected_item->item && selected_item->item->current) {
                char eDir[128], eSep[4], eFolder[128];
                int eMode = 0;
                int gid = selected_item->item->current->item.id;
                const char *title = submenuItemGetText(&selected_item->item->current->item);
                if (popsGetEmberGameInfo(gid, eDir, sizeof(eDir), eSep, sizeof(eSep), &eMode, eFolder, sizeof(eFolder), NULL, NULL)) {
                    if (menuID == 3)
                        emberUIEditGameSettings(eDir, eSep, eMode, eFolder, title);
                    else
                        emberUIEditGameCheats(eDir, eSep, eFolder, title);
                }
            }
            guiSwitchScreen(GUI_SCREEN_MAIN);
        }
        // so the exit press wont propagate twice
        readPads();
    }

    if (getKeyOn(KEY_START) || getKeyOn(gSelectButton == KEY_CIRCLE ? KEY_CROSS : KEY_CIRCLE)) {
        guiSwitchScreen(GUI_SCREEN_MAIN);
    }
}
