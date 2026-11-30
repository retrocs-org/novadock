#!/usr/bin/env python3
"""Exercise production health queries, snapshots and retry routing."""
from pathlib import Path
import os,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[1]
s=(ROOT/'src/dock_reload.c').read_text()
a=s.index('else if(m->action==ND_CONTROL_PLUGIN_HEALTH_LIST');b=s.index('            else if (m->action == ND_CONTROL_QUIT)',a)
branch=s[a:b].replace('else if','if',1)
import re
max_items=re.search(r'#define ND_MAX_ITEMS (\d+)',(ROOT/'include/nd_config.h').read_text()).group(1)
code=r'''
#define ND_MAX_ITEMS '''+max_items+r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef unsigned short UWORD;
#include "nd_health_snapshot.h"
#define ND_CONTROL_PLUGIN_HEALTH 13
#define ND_CONTROL_PLUGIN_HEALTH_LIST 19
#define ND_CONTROL_PLUGIN_RETRY 18
#define ND_CONTROL_INVALID -1
#define ND_CONTROL_OK 0
#define ND_ITEM_PLUGIN 4
struct NDControlMessage{int action,result;struct{unsigned int mn_Length;}msg;};
struct NDControlPluginHealthMessage{struct NDControlMessage control;char id[20],value[32];UWORD online,stale;};
struct NDControlHealthList{struct NDControlMessage control;struct NDHealthSnapshot snapshot;};
struct NDItem{int kind,enabled,online;char id[20],value[32];};
struct Dock{struct{int count;struct NDItem items[ND_MAX_ITEMS];}conf;};
static int retried=-1;
static int retry_failed_plugin(struct Dock *dock,int index)
{if(dock->conf.items[index].online)return 0;retried=index;return 1;}
static void query(struct Dock *dock,struct NDControlMessage *m){m->result=ND_CONTROL_INVALID;
'''+branch+r'''
}
int main(void){struct Dock dock,before;struct NDControlPluginHealthMessage q;struct NDControlHealthList list;int i;
 memset(&dock,0,sizeof(dock));dock.conf.count=ND_MAX_ITEMS;
 for(i=0;i<ND_MAX_ITEMS;++i){struct NDItem *p=&dock.conf.items[i];p->kind=ND_ITEM_PLUGIN;p->enabled=1;p->online=1;sprintf(p->id,"HASS_%d",i);strcpy(p->value,"off");}
 strcpy(dock.conf.items[39].value,"NOT RESPONDING");before=dock;
 for(i=0;i<ND_MAX_ITEMS;++i){memset(&q,0,sizeof(q));q.control.action=ND_CONTROL_PLUGIN_HEALTH;q.control.msg.mn_Length=sizeof(q);sprintf(q.id,"HASS_%d",i);query(&dock,&q.control);
  assert(q.control.result==ND_CONTROL_OK&&q.online);assert(q.stale==(i==39));assert(!strcmp(q.value,i==39 ? "NOT RESPONDING":"off"));assert(!memcmp(&before,&dock,sizeof(dock)));}
 memset(&q,0,sizeof(q));q.control.action=ND_CONTROL_PLUGIN_HEALTH;q.control.msg.mn_Length=sizeof(q)-1;strcpy(q.value,"sentinel");query(&dock,&q.control);assert(q.control.result==ND_CONTROL_INVALID&&!strcmp(q.value,"sentinel"));
 q.control.msg.mn_Length=sizeof(q);strcpy(q.id,"missing");query(&dock,&q.control);assert(q.control.result==ND_CONTROL_INVALID);
 strcpy(q.id,"HASS_4");dock.conf.items[4].enabled=0;query(&dock,&q.control);assert(q.control.result==ND_CONTROL_INVALID);
 memset(&list,0,sizeof(list));list.control.action=ND_CONTROL_PLUGIN_HEALTH_LIST;
 list.control.msg.mn_Length=sizeof(list)-1;query(&dock,&list.control);
 assert(list.control.result==ND_CONTROL_INVALID);
 list.control.msg.mn_Length=sizeof(list);query(&dock,&list.control);
 assert(list.control.result==ND_CONTROL_OK&&list.snapshot.count==ND_MAX_ITEMS-1);
 assert(!strcmp(list.snapshot.rows[38].id,"HASS_39")&&list.snapshot.rows[38].stale);
 dock.conf.items[4].enabled=1;query(&dock,&list.control);
 assert(list.snapshot.count==ND_HEALTH_ROWS);
 q.control.action=ND_CONTROL_PLUGIN_RETRY;strcpy(q.id,"HASS_4");query(&dock,&q.control);
 assert(q.control.result==ND_CONTROL_INVALID&&retried==-1);
 dock.conf.items[4].online=0;query(&dock,&q.control);
 assert(q.control.result==ND_CONTROL_OK&&retried==4);
 printf("Plugin health IPC: all %d slots,",ND_MAX_ITEMS);puts(" exact instance selection, short requests and disabled/missing items passed.");return 0;}
'''
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'health.c').write_text(code)
 subprocess.run([os.environ.get('CC','cc'),'-std=c89','-Wall','-Wextra','-I'+str(ROOT/'include'),str(p/'health.c'),'-o',str(p/'health')],check=True)
 subprocess.run([str(p/'health')],check=True)
