#ifndef KEEPCASE_BOX3D_H
#define KEEPCASE_BOX3D_H

#include "include/menusys.h"

void keepcaseBox3DOpen(menu_list_t *selectedMenu);
void keepcaseBox3DClose(void);
void keepcaseBox3DHandleInput(void);
void keepcaseBox3DRender(void);
int  keepcaseBox3DIsLaunching(void);
void keepcaseBox3DRenderLoading(void);
void keepcaseBox3DBeginDirectLaunchItem(struct menu_item *curMenu);
void keepcaseBox3DEndDirectLaunch(void);

#endif
