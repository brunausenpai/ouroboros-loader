/* Included by menusys.c; no input hooks or game modules are modified. */
submenu_list_t *categoryFirst(submenu_list_t *first,int group,menu_category_fn category)
{
    for(submenu_list_t *p=first;p;p=p->next)if(category(p->item.id)==group)return p;
    return NULL;
}
int categoryCount(submenu_list_t *first,int group,menu_category_fn category)
{
    int n=0;for(submenu_list_t *p=first;p;p=p->next)if(category(p->item.id)==group)n++;
    return n;
}
submenu_list_t *categoryMove(submenu_list_t *first,submenu_list_t *current,int direction,menu_category_fn category)
{
    if(!current)return first;
    int group=category(current->item.id);submenu_list_t *found=NULL;
    if(direction>0) {
        for(submenu_list_t *p=current->next;p;p=p->next)if(category(p->item.id)==group)return p;
        return categoryFirst(first,group,category);
    }
    for(submenu_list_t *p=first;p && p!=current;p=p->next)if(category(p->item.id)==group)found=p;
    if(found)return found;
    for(submenu_list_t *p=current;p;p=p->next)if(category(p->item.id)==group)found=p;
    return found?found:current;
}
submenu_list_t *categoryChange(submenu_list_t *first,submenu_list_t *current,int direction,int groups,menu_category_fn category)
{
    if(!current)return first;
    if(groups<=0)return current;
    int group=category(current->item.id);
    for(int i=0;i<groups;i++) {
        group=(group+groups+(direction>0?1:-1))%groups;
        submenu_list_t *p=categoryFirst(first,group,category);
        if(p)return p;
    }
    return current;
}
static int mainCategory(int id)
{
    switch(id) {
        case MENU_GFX_SETTINGS:return 0;
        case MENU_AUDIO_SETTINGS:return 1;
        case MENU_CONTROLLER_SETTINGS:return 2;
        case MENU_NET_CONFIG:case MENU_NET_RECONNECT:case MENU_NET_UPDATE:case MENU_START_NBD:return 3;
        default:return 4;
    }
}
static int gameCategory(int id)
{
    switch(id) {
        case GAME_COMPAT_SETTINGS:return 0;
        case GAME_GSM_SETTINGS:return 1;
        case GAME_VMC_SETTINGS:return 2;
        case GAME_USB_PLAYERS_SETTINGS:
#ifdef PADEMU
        case GAME_PADEMU_SETTINGS:
        case GAME_PADMACRO_SETTINGS:
#endif
            return 3;
        default:return 4;
    }
}
