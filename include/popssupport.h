#ifndef __POPS_SUPPORT_H
#define __POPS_SUPPORT_H

#include "include/iosupport.h"

#define POPS_MODE_UPDATE_DELAY 240

void popsInit(item_list_t *itemList);
item_list_t *popsGetObject(int initOnly);
const char *popsGetItemPrefix(int id);

#endif
