#ifndef MODERN_UI_H
#define MODERN_UI_H
#include "include/menusys.h"
#include "include/menu_categories.h"
void modernUISetCategory(int game,int group);
void modernUICategories(const char *title,const char *subtitle,submenu_list_t *first,submenu_list_t *selected,menu_category_fn category,int game);
int modernUIFormFrame(const char *title);
int modernUIHasCategory(void);
void modernUICategoryHints(void);
void modernUICompatibilityHelp(int mode,int hint);
void modernUIRender(menu_list_t *first, menu_list_t *selected);
void modernUIInfo(menu_list_t *selected, submenu_list_t *item, config_set_t *itemConfig);
void modernUIReset(void);
extern int gModernAccent;
void modernUISetColors(void);
void modernUIBackground(void);
GSTEXTURE *modernUIIcon(unsigned int id);
void modernUIGetSelectedArt(menu_list_t *selected, GSTEXTURE **outCov, GSTEXTURE **outBg, GSTEXTURE **outDisc);
void modernUIHighlight(int x,int y,int w,int h,int editing);
void modernUIPanel(int x,int y,int w,int h);
void modernUIRoundedRect(int x,int y,int w,int h,int radius,u64 color);
u64 modernUIAccentColor(int dim);
void modernUIFrame(const char *title);
void modernUIRow(int x,int y,int w,int h,int selected,int editing);
void modernUIToggle(int x,int y,int on);
void modernUILevelBars(int x,int y,int filled,int total);
void modernUIList(const char *title,const char *subtitle,submenu_list_t *first,submenu_list_t *selected);
void modernUIModal(const char *message);
int modernUIWrappedLabel(int font,int x,int y,int width,const char *value,u64 color,int draw);
int modernUILabel(int font,int x,int y,int width,const char *value,u64 color);
void modernUIHelp(const char *value);
void modernUISetToast(int saved);
void modernUISetToastMsg(const char *msg, int ok);
void modernUISetLetterBadge(char letter);
void modernUISetSearchBadge(const char *query, int matchIndex, int matchTotal);
void modernUIClearSearchBadge(void);
int  modernUIHasSearchBadge(void);
void modernUILoadFavorites(void);
int  modernUIIsFavorite(const char *startup);
int  modernUIToggleFavorite(const char *startup);
int  modernUIGetFavFilter(void);
void modernUISetFavFilter(int on);
int  modernUIGetSortMode(void);
void modernUISetSortMode(int mode);
int  modernUIGetPlayCount(const char *startup);
void modernUIRecordPlay(const char *startup);
int  modernUIInfoGetFullscreen(void);
void modernUIInfoToggleFullscreen(menu_list_t *selected);
void modernUIInfoStepFullscreen(menu_list_t *selected, int dir);
void modernUIInfoCloseFullscreen(void);
void modernUIDrawToast(void);
void modernUIClearToast(void);
int modernUIColorPicker(int current);
#endif
