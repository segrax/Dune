/* Port: enhancement, enhance.h. See map_wide.h. The rows follow
   terrain_row (DNVGA 1F25) at each ring's own scale; the three rows
   between two rings blend them at a common longitude, where DNVGA 2023
   stretches the narrower ring. Within the detail viewport the zoomed map
   shows map.c's own backdrop; this fills the planet around it. */
#include "map_wide.h"
#include "init.h"
#include "world.h"

#include <math.h>
#include <stdlib.h>

enum { RINGS=98, CENTRE_X=160, CENTRE_Y=76 };

static int half_width(int lat)
{
    return latitude[abs(lat)][1];
}

/* terrain_row's values at every quarter sample of every ring, for one
   build: at quarter sample Q the previous sample shading into this one
   in signed byte steps. Ring LAT's 4*2*half_width start at AT[LAT+RINGS]. */
static int quarter_values(uint8_t **values,size_t *capacity,size_t at[2*RINGS+1])
{
    size_t total=0;
    for (int lat=-RINGS;lat<=RINGS;++lat) {
        at[lat+RINGS]=total;
        total+=(size_t)8*half_width(lat);
    }
    if (total>*capacity) {
        uint8_t *grown=realloc(*values,total ? total : 1);
        if (!grown) return 0;
        *values=grown;
        *capacity=total;
    }
    for (int lat=-RINGS;lat<=RINGS;++lat) {
        const uint16_t *ring=latitude[abs(lat)];
        const uint8_t *src=map_origin+(lat<0 ? -(int)ring[0] : (int)ring[0]);
        int width=2*ring[1];
        uint8_t *out=*values+at[lat+RINGS];
        for (int s=0;s<width;++s) {
            int previous=(src[s ? s-1 : width-1]&15)*16+8;
            int value=(src[s]&15)*16+8;
            for (int k=0;k<4;++k) out[4*s+k]=(uint8_t)((previous+k*((int8_t)(value-previous)/4))&255);
        }
    }
    return 1;
}

/* Quarter sample Q of a ring of SPAN of them, Q wrapped into the ring. */
static int quarter(const uint8_t *values,int span,int q)
{
    if (q<0) q+=span;
    else if (q>=span) q-=span;
    if (q<0 || q>=span) {
        q%=span;
        if (q<0) q+=span;
    }
    return values[q];
}

/* floor(X) for X within int's range. */
static int floor_int(double x)
{
    int f=(int)x;
    return f>x ? f-1 : f;
}

const uint8_t *map_wide_terrain(uint16_t longitude,int latitude0,
                                int *left,int *top,int *width,int *height)
{
    static uint8_t *terrain, *values;
    static size_t capacity, at[2*RINGS+1];
    static int columns, built=-1;
    static const uint8_t *origin;
    if (!map_origin) return NULL;
    int rows=(2*RINGS+1)*4;
    if (!terrain) {
        columns=8*half_width(0);
        terrain=malloc((size_t)columns*(size_t)rows);
        if (!terrain) return NULL;
    }
    *left=CENTRE_X-columns/2;
    *top=CENTRE_Y+4*(-RINGS-latitude0);
    *width=columns;
    *height=rows;
    if (built==longitude && origin==map_origin) return terrain;
    if (!quarter_values(&values,&capacity,at)) return NULL;
    built=longitude;
    origin=map_origin;
    /* Each row from its rings' tables. */
    for (int r=0;r<rows;++r) {
        int lat=r/4-RINGS, j=r%4;
        int wa=half_width(lat), wb=lat<RINGS ? half_width(lat+1) : wa;
        double w=wa+(wb-wa)*j/4.0;
        int qa=(2*wa*longitude)>>14, qb=(2*wb*longitude)>>14;
        int sa=8*wa, sb=8*wb;
        const uint8_t *va=values+at[lat+RINGS], *vb=lat<RINGS ? values+at[lat+1+RINGS] : va;
        uint8_t *out=terrain+(size_t)columns*(size_t)r;
        for (int c=0;c<columns;++c) {
            int dx=*left+c-CENTRE_X;
            if (dx<-4*w || dx>=4*w) { out[c]=0; continue; }
            int value;
            if (!j) value=quarter(va,sa,qa+dx);
            else {
                int a=quarter(va,sa,qa+floor_int(dx*wa/w+0.5));
                int b=lat<RINGS ? quarter(vb,sb,qb+floor_int(dx*wb/w+0.5)) : a;
                value=a+j*((int8_t)(b-a)/4);
            }
            out[c]=(uint8_t)(16+((value&255)>>4));  /* 1B6C3's 16+(v>>4) */
        }
    }
    return terrain;
}

void map_wide_project(uint16_t lon,int lat,uint16_t longitude,int latitude0,int *x,int *y)
{
    int diff=(int16_t)(lon-longitude);
    int product=diff*8*half_width(lat);
    *x=CENTRE_X+(product>=0 ? product/65536 : -((-product+65535)/65536));
    *y=CENTRE_Y+(lat-latitude0)*4;
}

int map_wide_locate(int x,int y,uint16_t longitude,int latitude0,
                    uint16_t *lon,int *lat)
{
    int dy=y-CENTRE_Y;
    int row=latitude0+(dy>=0 ? dy/4 : -((3-dy)/4));
    if (abs(row)>RINGS) return 0;
    int w=half_width(row), dx=x-CENTRE_X;
    if (!w || dx<-4*w || dx>=4*w) return 0;
    *lon=(uint16_t)(longitude+(int)floor((dx+0.5)*65536.0/(8*w)));
    *lat=row;
    return 1;
}

void map_wide_aim(uint16_t lon,int lat,int x,int y,uint16_t *longitude,int *latitude0)
{
    int dy=y-CENTRE_Y;
    int lat0=lat-(dy>=0 ? dy/4 : -((3-dy)/4));
    *latitude0=lat0<-75 ? -75 : lat0>75 ? 75 : lat0;
    int w=abs(lat)<=RINGS ? half_width(lat) : 0, dx=x-CENTRE_X;
    if (!w) { *longitude=lon; return; }
    if (dx<-4*w) dx=-4*w;
    if (dx>=4*w) dx=4*w-1;
    *longitude=(uint16_t)(lon-(int)floor((dx+0.5)*65536.0/(8*w)));
}
