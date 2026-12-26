/* Approved refined PNGs. Decoded once per theme/icon without runtime redraw. */
#include "include/opl.h"
#include "include/modern_ui.h"
#include "include/textures.h"
#include <malloc.h>
#include <zlib.h>
#include "include/modern_ui_refined_icons.h"

static GSTEXTURE icons[8];
GSTEXTURE *modernUIIcon(unsigned int id)
{
    const int ids[8]={TRIANGLE_ICON,CIRCLE_ICON,CROSS_ICON,SQUARE_ICON,SELECT_ICON,START_ICON,LEFT_ICON,RIGHT_ICON};
    int kind=-1;
    for(int i=0;i<8;i++)if(id==(unsigned int)ids[i])kind=i;
    if(kind<0)return NULL;
    GSTEXTURE *t=&icons[kind];
    if(t->Mem)return t;
    memset(t,0,sizeof(*t));
    const refined_icon_data *asset=&refined_icons[kind];
    t->Width=asset->width;t->Height=asset->height;
    t->PSM=GS_PSM_CT32;t->Filter=GS_FILTER_LINEAR;t->Delayed=1;
    uLongf size=t->Width*t->Height*4;
    t->Mem=memalign(128,size);
    if(!t->Mem)return NULL;
    if(uncompress((Bytef *)t->Mem,&size,asset->data,asset->size)!=Z_OK || size!=(uLongf)t->Width*t->Height*4) {
        free(t->Mem);t->Mem=NULL;
        return NULL;
    }
    return t;
}
