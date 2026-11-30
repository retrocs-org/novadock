#include <string.h>
#include "nd_layout_profiles.h"

int nd_layout_name_valid(const char *name)
{
    unsigned int i,n;
    if (!name) return 0;
    n=(unsigned int)strlen(name);
    if (!n || n>=ND_LAYOUT_NAME_LEN || name[0]==' ' || name[n-1]==' ')
        return 0;
    for (i=0;i<n;++i) {
        char c=name[i];
        if (!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
              (c>='0' && c<='9') || c==' ' || c=='-' || c=='_')) return 0;
    }
    return 1;
}

int nd_layout_profile_path(char *path,unsigned int path_size,
                           const char *root,const char *name)
{
    unsigned int needed;
    if (!path || !path_size || !root || !nd_layout_name_valid(name)) return 0;
    needed=(unsigned int)(strlen(root)+strlen(name)+6);
    if (needed>path_size) return 0;
    strcpy(path,root);
    if (*root && root[strlen(root)-1]!='/' && root[strlen(root)-1]!=':')
        strcat(path,"/");
    strcat(path,name);strcat(path,".cfg");
    return 1;
}

int nd_layout_apply(struct NDConfig *target,const struct NDConfig *saved)
{
    int i;
    if (!target || !saved || saved->count<1 || saved->count>ND_MAX_ITEMS)
        return 0;
    target->side=saved->side;
    target->position=saved->position;target->position_offset=saved->position_offset;
    target->font_mode=saved->font_mode;
    target->label_mode=saved->label_mode;
    target->item_size=saved->item_size;
    /* By ID: an imported theme has no built-in index of its own. */
    if (!nd_config_set_theme(target,nd_config_theme_id(saved)))
        target->theme=saved->theme;
    target->shape=saved->shape;
    target->hover_magnification=saved->hover_magnification;
    target->tile_width=saved->tile_width;
    target->tile_height=saved->tile_height;
    target->gap=saved->gap;
    target->rows=saved->rows;
    target->row_layout=saved->row_layout;
    for (i=0;i<ND_ROWS_MAX;++i) target->row_counts[i]=saved->row_counts[i];
    target->left_click=saved->left_click;
    target->tooltips=saved->tooltips;
    target->always_on_top=saved->always_on_top;
    target->running_apps=saved->running_apps;
    target->refresh_mode=saved->refresh_mode;
    target->auto_hide=saved->auto_hide;
    target->hide_delay=saved->hide_delay;
    target->removable_media=saved->removable_media;
    target->folder_view=saved->folder_view;
    target->folder_sort=saved->folder_sort;
    target->count=saved->count;
    for (i=0;i<saved->count;++i) target->items[i]=saved->items[i];
    /* The items' text offsets refer to the saved configuration's pool. */
    target->text_used=saved->text_used;
    memcpy(target->text_pool,saved->text_pool,sizeof(target->text_pool));
    return 1;
}

int nd_layout_portable(struct NDConfig *target,const struct NDConfig *source)
{
    int i;
    if (!target || !source || target==source) return 0;
    memset(target,0,sizeof(*target));
    target->update_interval_hours=4;
    if (!nd_layout_apply(target,source)) return 0;
    target->colourful_icons=source->colourful_icons;
    target->background_transparency=source->background_transparency;
    target->theme_artwork=source->theme_artwork;
    target->drag_bar=source->drag_bar;
    target->hover_animation=source->hover_animation;
    target->wallpaper_match=source->wallpaper_match;
    for (i=0;i<target->count;++i) {
        struct NDItem *item=&target->items[i];
        const char *command=item->command;
        /* Inline CLI/ARexx commands and URLs can embed credentials. Keep
         * their position as a spacer so manually distributed rows survive. */
        if (strstr(command,"://") ||
            (item->kind==ND_ITEM_LAUNCH &&
             (item->launch_mode==ND_LAUNCH_CLI ||
              item->launch_mode==ND_LAUNCH_AREXX ||
              (item->launch_mode==ND_LAUNCH_AUTO &&
               strpbrk(command," \t\r\n\";<>$*?=@"))))) {
            int enabled=item->enabled;
            memset(item,0,sizeof(*item));
            item->kind=ND_ITEM_SPACER;
            item->enabled=enabled;
            strcpy(item->label,"Spacer");
        } else {
            /* These settings may contain arguments or local identities. */
            if (strstr(nd_item_text(target,item,ND_TEXT_ICON),"://"))
                item->text[ND_TEXT_ICON]=0;
            item->text[ND_TEXT_ARGS]=0;
            item->text[ND_TEXT_WORKDIR]=0;
            item->text[ND_TEXT_HOTKEY]=0;
            item->text[ND_TEXT_MATCH_TASK]=0;
            item->text[ND_TEXT_MATCH_WINDOW]=0;
            item->text[ND_TEXT_MATCH_PORT]=0;
            item->tools_menu=0;
        }
    }
    nd_text_pool_compact(target,NULL);
    return 1;
}

static int prefix_length(const char *path,const char *prefix)
{
    int n=0;
    while (prefix[n] && path[n]) {
        unsigned char a=(unsigned char)path[n],b=(unsigned char)prefix[n];
        if (a>='A' && a<='Z') a+='a'-'A';
        if (b>='A' && b<='Z') b+='a'-'A';
        if (a!=b) return 0;
        ++n;
    }
    if (!n || prefix[n]) return 0;
    if (prefix[n-1]==':' || prefix[n-1]=='/' || !path[n] || path[n]=='/')
        return n;
    return 0;
}

int nd_layout_remap(struct NDConfig *cfg,const char *from,const char *to)
{
    unsigned int length;
    int pass,i,changed=0;
    if (!cfg || !from || !to || !strchr(from,':') || !strchr(to,':') ||
        strstr(from,"://") || strstr(to,"://") ||
        strpbrk(from,"|\r\n") || strpbrk(to,"|\r\n")) return -1;
    length=(unsigned int)strlen(to);
    if (length>=ND_COMMAND_LEN) return -1;
    for (pass=0;pass<2;++pass) for (i=0;i<cfg->count;++i) {
        struct NDItem *item=&cfg->items[i];
        const char *tail;
        int n,slash;
        if (item->kind!=ND_ITEM_LAUNCH && item->kind!=ND_ITEM_DRAWER &&
            item->kind!=ND_ITEM_GROUP) continue;
        n=prefix_length(item->command,from);
        if (!n) continue;
        tail=item->command+n;
        if (*tail=='/') ++tail;
        slash=*tail && to[length-1]!=':' && to[length-1]!='/';
        if (length+slash+strlen(tail)>=sizeof(item->command)) return -1;
        if (pass) {
            memmove(item->command+length+slash,tail,strlen(tail)+1);
            memcpy(item->command,to,length);
            if (slash) item->command[length]='/';
            ++changed;
        }
    }
    return changed;
}
