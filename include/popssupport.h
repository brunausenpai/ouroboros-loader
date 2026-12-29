#ifndef __POPS_SUPPORT_H
#define __POPS_SUPPORT_H

#include "include/iosupport.h"

#define POPS_MODE_UPDATE_DELAY 240

void popsInit(item_list_t *itemList);
item_list_t *popsGetObject(int initOnly);
const char *popsGetItemPrefix(int id);
int popsIsItemEmber(int id);
int popsGetEmberGameInfo(int id, char *outEmberDir, size_t dirSz, char *outSep, size_t sepSz,
                         int *outOwnerMode, char *outGameFolder, size_t folderSz,
                         int *outHasMultiDisc, int *outHasCheats);

#endif
