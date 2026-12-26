#ifndef OUROBOROS_MENU_CATEGORIES_H
#define OUROBOROS_MENU_CATEGORIES_H
#include "include/menusys.h"
typedef int (*menu_category_fn)(int id);
submenu_list_t *categoryFirst(submenu_list_t *first,int group,menu_category_fn category);
submenu_list_t *categoryMove(submenu_list_t *first,submenu_list_t *current,int direction,menu_category_fn category);
submenu_list_t *categoryChange(submenu_list_t *first,submenu_list_t *current,int direction,int groups,menu_category_fn category);
int categoryCount(submenu_list_t *first,int group,menu_category_fn category);
#endif
