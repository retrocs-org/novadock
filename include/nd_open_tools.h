#ifndef ND_OPEN_TOOLS_H
#define ND_OPEN_TOOLS_H

#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>

static int nd_open_tools_preferences(void)
{
    static const char *paths[]={"NovaDockPrefs:NovaDockPrefs","SYS:Prefs/NovaDockPrefs",
                               "NovaDock:NovaDockPrefs",NULL};
    struct Process *process=(struct Process *)FindTask(NULL);
    APTR old=process->pr_WindowPtr;
    BPTR lock,input,output;
    int i,started=0;
    char command[96];

    process->pr_WindowPtr=(APTR)-1;
    for(i=0;paths[i];++i){
        lock=Lock((STRPTR)paths[i],ACCESS_READ);
        if(lock){UnLock(lock);break;}
    }
    process->pr_WindowPtr=old;
    if(!paths[i])return 0;
    sprintf(command,"\"%s\" PAGE=TOOLS",paths[i]);
    input=Open("NIL:",MODE_OLDFILE);output=Open("NIL:",MODE_NEWFILE);
    if(input && output)
        started=SystemTags(command,SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,
                           NP_StackSize,65536UL,TAG_DONE)!=-1;
    if(!started){if(input)Close(input);if(output)Close(output);}
    return started;
}
#endif
