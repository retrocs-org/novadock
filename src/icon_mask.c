#include "nd_icon_mask.h"

int nd_icon_remove_border_background(const unsigned char *pens,
                                     unsigned char *opaque,
                                     int width,int height,
                                     unsigned long *queue,
                                     unsigned long queue_count)
{
    unsigned char background[2];
    unsigned long needed,head=0,tail=0,index,next;
    int x,y,dx,dy,matches=0,border=0,removed=0;
    if (!pens || !opaque || !queue || width<3 || height<3) return 0;
    needed=(unsigned long)width*(unsigned long)height;
    if (needed>queue_count) return 0;
    background[0]=pens[0];
    background[1]=pens[1];
    if (pens[width-1]!=background[(width-1)&1] ||
        pens[needed-width]!=background[(height-1)&1] ||
        pens[needed-1]!=background[(width+height-2)&1]) return 0;
    /* A real background agrees with the corners and most of the perimeter.
     * A common outline colour alone is not evidence of transparency. */
    for (y=0;y<height;++y) {
        for (x=0;x<width;++x) {
            if (x!=0 && y!=0 && x!=width-1 && y!=height-1) continue;
            index=(unsigned long)y*(unsigned long)width+(unsigned long)x;
            if (!opaque[index]) return 0;
            ++border;
            if (pens[index]==background[(x+y)&1]) ++matches;
        }
    }
    if (matches*4<border*3) return 0;
    for (y=0;y<height;++y) {
        for (x=0;x<width;++x) {
            if (x!=0 && y!=0 && x!=width-1 && y!=height-1) continue;
            index=(unsigned long)y*(unsigned long)width+(unsigned long)x;
            if (opaque[index] && pens[index]==background[(x+y)&1]) {
                opaque[index]=0;queue[tail++]=index;++removed;
            }
        }
    }
    while (head<tail) {
        index=queue[head++];
        x=(int)(index%(unsigned long)width);
        y=(int)(index/(unsigned long)width);
        for (dy=-1;dy<=1;++dy) for (dx=-1;dx<=1;++dx) {
            if ((!dx && !dy) || (background[0]==background[1] && dx && dy) || x+dx<0 || x+dx>=width ||
                y+dy<0 || y+dy>=height) continue;
            next=(unsigned long)(y+dy)*(unsigned long)width+
                 (unsigned long)(x+dx);
            if (opaque[next] && pens[next]==background[(x+dx+y+dy)&1]) {
                opaque[next]=0;queue[tail++]=next;++removed;
            }
        }
    }
    if (tail==needed) {
        while (tail) opaque[queue[--tail]]=1;
        return 0;
    }
    return removed;
}

void nd_icon_art_box(int tile_width,int tile_height,int tiny,int *width,int *height)
{
    int w=tile_width-(tiny ? 2 : 14),h=tile_height-(tiny ? 2 : 24);
    if(!tiny){if(w>48)w=48;if(h>48)h=48;}
    *width=w>0 ? w : 1;*height=h>0 ? h : 1;
}
int nd_icon_art_top(int tile_y,int tile_height,int image_height,int tiny)
{
    int top;
    if(tiny)return tile_y+(tile_height-image_height)/2;
    top=tile_y+3+(tile_height-24-image_height)/2;
    return top<tile_y+2 ? tile_y+2 : top;
}

/* MagicWB palette: classic .info images do not store RGB values. */
int nd_icon_magicwb_rgb(int pen,unsigned char rgb[3])
{
    static const unsigned char palette[8][3]={
        {149,149,149},{0,0,0},{255,255,255},{59,103,162},
        {123,123,123},{175,175,175},{170,144,124},{255,169,151}
    };
    if(pen<0 || pen>7 || !rgb)return 0;
    rgb[0]=palette[pen][0];rgb[1]=palette[pen][1];rgb[2]=palette[pen][2];
    return 1;
}
