#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "nd_config.h"
#include "nd_layout_profiles.h"

int main(void)
{
    struct NDConfig current,saved;
    char path[100];
    const char *export_path="nd-portable-layout-test.cfg";
    int option_count;
    nd_default_config(&current);
    saved=current;
    assert(nd_layout_name_valid("Work"));
    assert(nd_layout_name_valid("Games and Tools_2"));
    assert(!nd_layout_name_valid(""));
    assert(!nd_layout_name_valid(" leading"));
    assert(!nd_layout_name_valid("trailing "));
    assert(!nd_layout_name_valid("bad/name"));
    assert(!nd_layout_name_valid("bad:device"));
    assert(nd_layout_profile_path(path,sizeof(path),
                                  "ENVARC:NovaDock/Layouts","Work"));
    assert(strcmp(path,"ENVARC:NovaDock/Layouts/Work.cfg")==0);
    assert(!nd_layout_profile_path(path,8,"Layouts","Work"));

    current.theme=ND_THEME_OCEAN;
    current.side=ND_SIDE_LEFT;
    option_count=current.option_count;
    saved.theme=ND_THEME_COPPER;
    saved.side=ND_SIDE_TOP;
    saved.items[0].enabled=0;
    saved.items[1].graph=1;
    { struct NDItem swap=saved.items[0];
      saved.items[0]=saved.items[1];saved.items[1]=swap; }
    assert(nd_layout_apply(&current,&saved));
    assert(current.theme==ND_THEME_COPPER && current.side==ND_SIDE_TOP);
    assert(current.option_count==option_count);
    assert(strcmp(current.items[0].label,saved.items[0].label)==0);
    assert(current.items[0].graph==saved.items[0].graph);
    assert(current.items[1].enabled==saved.items[1].enabled);
    saved.count=0;
    assert(!nd_layout_apply(&current,&saved));
    puts("Named layout validation and application tests passed.");
    /* An imported theme survives a layout profile (by ID, not index). */
    nd_default_config(&saved);nd_default_config(&current);
    assert(nd_config_set_theme(&saved,"MyTheme"));
    assert(nd_config_set_theme(&current,"Ocean"));
    assert(nd_layout_apply(&current,&saved));
    assert(!strcmp(nd_config_theme_id(&current),"MyTheme"));
    assert(nd_config_set_theme(&saved,"Nord"));
    assert(nd_layout_apply(&current,&saved));
    assert(!strcmp(nd_config_theme_id(&current),"Nord"));
    assert(nd_add_launcher(&saved,ND_ITEM_LAUNCH,"Command","login password=private",
                           NULL));
    assert(nd_set_launcher_action(&saved,saved.count-1,ND_LAUNCH_CLI,
                                  "private-argument","SYS:",NULL,1));
    assert(nd_option_define(&saved,"THIRDPARTY","TOKEN","Token","TEXT","",""));
    assert(nd_option_set(&saved,"THIRDPARTY","TOKEN","private-token"));
    saved.hook_count=1;
    strcpy(saved.hooks[0].command,"private-hook");
    strcpy(saved.profile,"Private profile");
    saved.background_transparency=42;
    assert(nd_layout_portable(&current,&saved));
    assert(current.background_transparency==42);
    assert(!current.option_count && !current.def_count && !current.hook_count);
    assert(!current.profile[0] && !current.unknown_count);
    assert(current.items[current.count-1].kind==ND_ITEM_SPACER);
    assert(!current.items[current.count-1].command[0]);
    assert(nd_write_config(&current,export_path));
    assert(nd_load_config(&saved,export_path)==0);
    assert(!nd_option_get(&saved,"THIRDPARTY","TOKEN") && !saved.hook_count);
    current.count=0;
    assert(nd_add_launcher(&current,ND_ITEM_DRAWER,"Games","Work:Games",NULL));
    assert(nd_add_launcher(&current,ND_ITEM_LAUNCH,"Game","Work:Games/My Game",NULL));
    assert(nd_add_launcher(&current,ND_ITEM_DRAWER,"Other","Work:GamesExtra",NULL));
    assert(nd_layout_remap(&current,"work:games","Games:")==2);
    assert(!strcmp(current.items[0].command,"Games:"));
    assert(!strcmp(current.items[1].command,"Games:My Game"));
    assert(!strcmp(current.items[2].command,"Work:GamesExtra"));
    assert(nd_layout_remap(&current,"Games:","Storage:Shared/Games")==2);
    assert(!strcmp(current.items[1].command,"Storage:Shared/Games/My Game"));
    {
        char oversized[ND_COMMAND_LEN];
        memset(oversized,'x',sizeof(oversized)-1);
        oversized[0]='G';oversized[1]=':';
        oversized[sizeof(oversized)-1]=0;
        assert(nd_layout_remap(&current,"Storage:Shared/Games",oversized)==-1);
        assert(!strcmp(current.items[0].command,"Storage:Shared/Games"));
        assert(!strcmp(current.items[1].command,"Storage:Shared/Games/My Game"));
    }
    remove(export_path);
    remove("nd-portable-layout-test.cfg.good");
    return 0;
}
