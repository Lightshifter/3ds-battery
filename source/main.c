#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <math.h>
#include "fonts.h"

typedef uint32_t Color;
#define BG       0x0A1422
#define PANEL    0x122238
#define PANEL2   0x192D45
#define BORDER   0x263D55
#define WHITE    0xF4F8FC
#define MUTED    0xA9BED0
#define DIM      0x7890A6
#define TEAL     0x38DDC0
#define EMERALD  0x22D985
#define GOLD     0xFFC653
#define CORAL    0xFF716F
#define BLUE     0x72B7FF
#define HISTORY  200

typedef struct { int w; Color px[400*240]; } Canvas;
static Canvas top = { .w=400 }, bottom = { .w=320 };

static int clampi(int v,int a,int b){return v<a?a:(v>b?b:v);}
static float clampf(float v,float a,float b){return v<a?a:(v>b?b:v);}
static Color mix(Color a,Color b,int alpha){
    if(alpha<=0)return a;
    if(alpha>=255)return b;
    int r=(((a>>16)&255)*(255-alpha)+((b>>16)&255)*alpha+127)/255;
    int g=(((a>>8)&255)*(255-alpha)+((b>>8)&255)*alpha+127)/255;
    int bl=((a&255)*(255-alpha)+(b&255)*alpha+127)/255;
    return (Color)((r<<16)|(g<<8)|bl);
}
static void blend(Canvas *c,int x,int y,Color col,int a){
    if(x<0||y<0||x>=c->w||y>=240)return;
    Color *p=&c->px[y*400+x];
    *p=mix(*p,col,a);
}
static void rect(Canvas *c,int x,int y,int w,int h,Color col){
    int x0=clampi(x,0,c->w),x1=clampi(x+w,0,c->w);
    int y0=clampi(y,0,240),y1=clampi(y+h,0,240);
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++)c->px[j*400+i]=col;
}
static void roundrect(Canvas *c,int x,int y,int w,int h,int r,Color col){
    if(w<=0||h<=0)return;
    if(r*2>w)r=w/2;
    if(r*2>h)r=h/2;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        float dx=0,dy=0;
        if(i<r)dx=r-(i+.5f);else if(i>=w-r)dx=i+.5f-(w-r);
        if(j<r)dy=r-(j+.5f);else if(j>=h-r)dy=j+.5f-(h-r);
        if(dx==0&&dy==0)blend(c,x+i,y+j,col,255);
        else {
            float dist=sqrtf(dx*dx+dy*dy);
            float cov=clampf(r-dist+.5f,0,1);
            if(cov>0)blend(c,x+i,y+j,col,(int)(cov*255));
        }
    }
}
static void card(Canvas *c,int x,int y,int w,int h){
    roundrect(c,x,y,w,h,7,BORDER);
    roundrect(c,x+1,y+1,w-2,h-2,6,PANEL);
}
static const Glyph *glyph(int f,unsigned char ch){
    if(ch<32||ch>126)ch='?';
    return &fonts[f].glyphs[ch-32];
}
static int textw(int f,const char *s){
    int w=0;for(;*s;s++)w+=glyph(f,(unsigned char)*s)->advance;return w;
}
/* y is the top of capital letters, giving consistent visual alignment. */
static void text(Canvas *c,int f,int x,int y,Color col,const char *s){
    int baseline=y-glyph(f,'H')->y;
    for(;*s;s++){
        const Glyph *g=glyph(f,(unsigned char)*s);
        for(int j=0;j<g->h;j++)for(int i=0;i<g->w;i++){
            int a=font_pixels[g->offset+j*g->w+i];
            if(a)blend(c,x+g->x+i,baseline+g->y+j,col,a);
        }
        x+=g->advance;
    }
}
static void right(Canvas *c,int f,int x,int y,Color col,const char *s){text(c,f,x-textw(f,s),y,col,s);}
static void center(Canvas *c,int f,int x,int y,Color col,const char *s){text(c,f,x-textw(f,s)/2,y,col,s);}
static void line(Canvas *c,int x0,int y0,int x1,int y1,Color col,bool thick){
    int dx=abs(x1-x0),sx=x0<x1?1:-1;
    int dy=-abs(y1-y0),sy=y0<y1?1:-1;
    int err=dx+dy;
    for(;;){
        blend(c,x0,y0,col,255);
        if(thick)blend(c,x0,y0+1,col,150);
        if(x0==x1&&y0==y1)break;
        int e=2*err;
        if(e>=dy){err+=dy;x0+=sx;}
        if(e<=dx){err+=dx;y0+=sy;}
    }
}
static void fmt(char *out,size_t n,const char *f,...){
    va_list ap;va_start(ap,f);vsnprintf(out,n,f,ap);va_end(ap);
}
#define FMT(buf,...) fmt(buf,sizeof(buf),__VA_ARGS__)

enum { SRC_NONE=0, SRC_MCU=1, SRC_PTM=2 };
enum { MODE_BATTERY=0, MODE_CHARGING=1, MODE_FULL=2, MODE_PLUGGED=3 };
typedef struct {
    int pct, source, ptmLevel, rawVoltage;
    bool voltageOk, chargeOk, adapterOk, charging, adapter;
    bool wifiOk, wifi, consoleOk, new3ds;
    float slider;
    int mode;
} Telemetry;
typedef struct { int pct; float voltage; bool voltageOk; uint64_t time; } Sample;
static Telemetry t;
static Sample history[HISTORY];
static int histStart,histCount;
static uint64_t nowMs,sessionStart;
static bool haveStart;
static int startPct,startSource;
static bool haveSegment;
static int segPct,segMode,segSource,lastPct;
static uint64_t segTime,lastChangeTime;
static int pressed=0; /* 1 reset, 2 exit */

static float voltage(void){return t.rawVoltage*5.0f/256.0f;}
static Sample *sample(int i){return &history[(histStart+i)%HISTORY];}

static float chargeMinutes(float pct){
    /* 210 minutes from empty to full; the final 15% charges more slowly. */
    const float a=210.0f/(85.0f+15.0f*1.4f);
    pct=clampf(pct,0,100);
    if(pct<85)return (85-pct)*a+15*1.4f*a;
    return (100-pct)*1.4f*a;
}
static float fullPlayHours(void){
    float s=clampf(t.slider,0,1);
    return 5.5f - s - ((t.wifiOk&&t.wifi)?1.0f:0.0f);
}
static int powerMode(void){
    if(t.source!=SRC_NONE&&t.pct>=100)return MODE_FULL;
    if(t.chargeOk&&t.charging)return MODE_CHARGING;
    if(t.adapterOk&&t.adapter){
        if(t.chargeOk&&t.source!=SRC_NONE&&t.pct>=95)return MODE_FULL;
        return MODE_PLUGGED;
    }
    return MODE_BATTERY;
}
static void resetSegment(void){
    haveSegment=t.source!=SRC_NONE;
    segPct=lastPct=t.pct;
    segMode=t.mode;segSource=t.source;
    segTime=lastChangeTime=nowMs;
}
static void addSample(void){
    int idx=(histStart+histCount)%HISTORY;
    if(histCount==HISTORY){idx=histStart;histStart=(histStart+1)%HISTORY;}
    else histCount++;
    history[idx]=(Sample){.pct=t.source==SRC_NONE?-1:t.pct,.voltage=voltage(),.voltageOk=t.voltageOk,.time=nowMs};
}
static void resetSession(void){
    histStart=histCount=0;
    sessionStart=nowMs;
    haveStart=t.source!=SRC_NONE;
    startPct=t.pct;startSource=t.source;
    resetSegment();
    addSample();
}
static void updateTracking(void){
    t.mode=powerMode();
    if(!haveStart&&t.source!=SRC_NONE){
        haveStart=true;startPct=t.pct;startSource=t.source;
    }
    if(t.source!=SRC_NONE){
        if(!haveSegment||segMode!=t.mode||segSource!=t.source)resetSegment();
        else if(t.pct!=lastPct){
            /* A reversal starts a new measurement segment. */
            if((t.mode==MODE_CHARGING&&t.pct<lastPct)||
               (t.mode==MODE_BATTERY&&t.pct>lastPct))resetSegment();
            else {lastPct=t.pct;lastChangeTime=nowMs;}
        }
    }
    addSample();
}

typedef struct {
    float minutes, rate; /* rate: signed percentage points per hour */
    bool live, measuredRate;
} Estimate;
static Estimate estimate(void){
    Estimate e={0};
    if(t.source==SRC_NONE)return e;
    float model=0;
    if(t.mode==MODE_CHARGING){
        model=chargeMinutes((float)t.pct);
        e.rate=60.0f/(210.0f/106.0f)*(t.pct>=85?1.0f/1.4f:1.0f);
    }else if(t.mode==MODE_BATTERY){
        float hours=fullPlayHours();
        model=hours*60.0f*t.pct/100.0f;
        e.rate=-100.0f/hours;
    }else if(t.mode==MODE_PLUGGED){
        model=chargeMinutes((float)t.pct);
    }
    e.minutes=model;
    int delta=t.pct-segPct;
    if(haveSegment&&t.source==SRC_MCU&&abs(delta)>=1&&lastChangeTime>segTime){
        uint64_t elapsed=lastChangeTime-segTime;
        /* Include unusually long stalls so a stalled reading doesn't look fast. */
        uint64_t total=nowMs-segTime;
        uint64_t avg=elapsed/(uint64_t)abs(delta);
        if(total>elapsed+avg*2)elapsed=total;
        float hours=elapsed/3600000.0f;
        float liveRate=delta/hours;
        if(fabsf(liveRate)>0.01f){
            e.measuredRate=true;
            float live=0;
            bool valid=false;
            if(t.mode==MODE_CHARGING&&delta>0){
                float consumed=chargeMinutes((float)segPct)-chargeMinutes((float)t.pct);
                float observed=(elapsed/60000.0f);
                if(consumed>0){live=model*(observed/consumed);valid=true;}
            }else if(t.mode==MODE_BATTERY&&delta<0){
                live=t.pct/(-liveRate)*60.0f;valid=true;
            }
            if(valid&&abs(delta)>=2){
                float weight=clampf(.60f+.05f*(abs(delta)-2),.60f,.85f);
                e.minutes=model*(1-weight)+live*weight;
                e.rate=e.rate*(1-weight)+liveRate*weight;
                e.live=true;
            }
        }
    }
    return e;
}

static Color batteryColor(void){
    if(t.source==SRC_NONE)return DIM;
    if(t.mode==MODE_CHARGING)return EMERALD;
    if(t.pct<=15)return CORAL;
    if(t.pct<=35)return GOLD;
    return TEAL;
}
static const char *modeName(void){
    switch(t.mode){
        case MODE_CHARGING:return "CHARGING";
        case MODE_FULL:return "FULL";
        case MODE_PLUGGED:return "PLUGGED IN";
        default:return "ON BATTERY";
    }
}
static void duration(char *b,size_t n,float minutes){
    int m=(int)ceilf(fmaxf(0,minutes));
    if(m>=60)fmt(b,n,"~%dh %02dm",m/60,m%60);
    else fmt(b,n,"~%dm",m);
}
static void elapsedString(char *b,size_t n,uint64_t ms){
    unsigned s=(unsigned)(ms/1000);
    fmt(b,n,"%02u:%02u:%02u",s/3600,(s/60)%60,s%60);
}
static void bolt(Canvas *c,int x,int y,int h,Color col){
    /* Scanline-filled lightning bolt. */
    const float px[6]={.58f,0,.43f,.30f,1,.52f};
    const float py[6]={0,.57f,.57f,1,.40f,.40f};
    float w=h*.68f;
    for(int j=0;j<h;j++)for(int i=0;i<(int)ceilf(w);i++){
        int hits=0;
        for(int sy=0;sy<2;sy++)for(int sx=0;sx<2;sx++){
            float xx=(i+(sx+.5f)/2)/w, yy=(j+(sy+.5f)/2)/h;
            bool inside=false;
            for(int a=0,b=5;a<6;b=a++){
                if(((py[a]>yy)!=(py[b]>yy)) &&
                   xx<(px[b]-px[a])*(yy-py[a])/(py[b]-py[a])+px[a])inside=!inside;
            }
            if(inside)hits++;
        }
        if(hits)blend(c,x+i,y+j,col,hits*255/4);
    }
}

static void drawGraph(Canvas *c){
    card(c,8,151,384,83);
    text(c,F_SMALL,17,158,WHITE,"HISTORY");
    roundrect(c,66,160,10,3,1,TEAL);
    text(c,F_SMALL,80,158,MUTED,"Battery %");
    roundrect(c,133,160,10,3,1,BLUE);
    text(c,F_SMALL,147,158,MUTED,"Voltage");

    char b[64];
    if(histCount>1){
        unsigned secs=(unsigned)((sample(histCount-1)->time-sample(0)->time)/1000);
        FMT(b,"Last %u samples / %us",histCount,secs);
    }else FMT(b,"%d / 200 samples",histCount);
    right(c,F_SMALL,383,158,MUTED,b);

    int gx=40,gy=172,gw=312,gh=52;
    float vmin=3.0f,vmax=4.5f;
    float lo=10,hi=-10;
    for(int i=0;i<histCount;i++)if(sample(i)->voltageOk){
        lo=fminf(lo,sample(i)->voltage);hi=fmaxf(hi,sample(i)->voltage);
    }
    if(hi>=lo){
        float mid=(lo+hi)*.5f;
        float span=fmaxf(.4f,hi-lo+.12f);
        vmin=mid-span*.5f;vmax=mid+span*.5f;
    }
    for(int k=0;k<=2;k++){
        int y=gy+k*gh/2;
        line(c,gx,y,gx+gw,y,BORDER,false);
    }
    right(c,F_SMALL,gx-5,gy-3,TEAL,"100");
    right(c,F_SMALL,gx-5,gy+gh/2-3,MUTED,"50");
    right(c,F_SMALL,gx-5,gy+gh-3,MUTED,"0");
    FMT(b,"%.2fV",vmax);text(c,F_SMALL,gx+gw+6,gy-3,BLUE,b);
    FMT(b,"%.2fV",(vmin+vmax)*.5f);text(c,F_SMALL,gx+gw+6,gy+gh/2-3,BLUE,b);
    FMT(b,"%.2fV",vmin);text(c,F_SMALL,gx+gw+6,gy+gh-3,BLUE,b);

    for(int series=0;series<2;series++){
        bool prev=false;int px=0,py=0;
        for(int i=0;i<histCount;i++){
            Sample *s=sample(i);
            bool ok=series==0?s->pct>=0:s->voltageOk;
            if(!ok){prev=false;continue;}
            float v=series==0?s->pct/100.0f:(s->voltage-vmin)/(vmax-vmin);
            int x=gx+i*gw/(HISTORY-1);
            int y=gy+gh-(int)lroundf(clampf(v,0,1)*gh);
            Color col=series==0?TEAL:BLUE;
            if(prev)line(c,px,py,x,y,col,series==0);
            else roundrect(c,x-1,y-1,3,3,1,col);
            px=x;py=y;prev=true;
        }
    }
}

static void drawTop(void){
    Canvas *c=&top;char b[96],d[32];
    rect(c,0,0,400,240,BG);
    roundrect(c,10,7,15,10,2,TEAL);
    rect(c,25,10,2,4,TEAL);
    rect(c,12,9,11,6,BG);rect(c,13,10,7,4,TEAL);
    text(c,F_BOLD,33,6,WHITE,"3DS BATTERY");
    const char *src=t.source==SRC_MCU?"MCU EXACT %":t.source==SRC_PTM?"PTM FALLBACK (APPROX.)":"BATTERY UNAVAILABLE";
    Color sc=t.source==SRC_MCU?TEAL:GOLD;
    int sw=textw(F_SMALL,src);
    roundrect(c,392-sw-20,4,sw+20,16,8,PANEL2);
    roundrect(c,392-sw-13,10,4,4,2,sc);
    text(c,F_SMALL,392-sw-5,8,sc,src);

    Color col=batteryColor();
    card(c,8,25,190,98);
    /* Large battery outline with a separate, high-contrast percentage. */
    roundrect(c,18,33,162,82,9,0x7890A6);
    roundrect(c,20,35,158,78,7,0x0D1B2D);
    roundrect(c,181,61,8,26,3,0x7890A6);
    if(t.source==SRC_NONE)FMT(b,"--");
    else if(t.source==SRC_PTM)FMT(b,"~%d%%",t.pct);
    else FMT(b,"%d%%",t.pct);
    int f=F_HUGE;
    if(textw(f,b)>146)f=F_LARGE;
    int nw=textw(f,b);
    text(c,f,99-nw/2,f==F_HUGE?45:51,WHITE,b);
    roundrect(c,28,91,142,14,4,PANEL2);
    if(t.source!=SRC_NONE&&t.pct>0){
        int fill=(int)lroundf(142*t.pct/100.0f);
        roundrect(c,28,91,fill<4?4:fill,14,fill<8?1:4,col);
    }
    if(t.mode==MODE_CHARGING)bolt(c,161,40,13,EMERALD);

    Estimate e=estimate();
    card(c,204,25,188,98);
    roundrect(c,214,34,3,10,1,col);
    const char *title=t.mode==MODE_CHARGING?"TIME TO FULL CHARGE":
                      t.mode==MODE_FULL?"BATTERY STATUS":
                      t.mode==MODE_PLUGGED?"EXTERNAL POWER":"PLAY TIME LEFT";
    text(c,F_SMALL,222,36,MUTED,title);

    if(t.source==SRC_NONE){
        text(c,F_MED,215,59,WHITE,"Unavailable");
        text(c,F_SMALL,215,86,MUTED,"Waiting for battery reading");
    }else if(t.mode==MODE_FULL){
        text(c,F_MED,215,57,EMERALD,"FULLY CHARGED");
        text(c,F_BODY,215,82,WHITE,t.adapterOk&&t.adapter?"AC adapter connected":"Ready to play");
        text(c,F_SMALL,215,105,MUTED,t.adapterOk&&t.adapter?"Battery is ready":"Unplugged");
    }else{
        duration(d,sizeof(d),e.minutes);
        text(c,F_BOLD,215,54,WHITE,t.mode==MODE_CHARGING?"FULL IN":t.mode==MODE_PLUGGED?"CHARGE ESTIMATE":"PLAY LEFT");
        int ef=textw(F_LARGE,d)<=166?F_LARGE:F_MED;
        text(c,ef,215,72,col,d);
        const char *tag=e.live?"LIVE":"EST.";
        int tw=textw(F_SMALL,tag)+12;
        roundrect(c,382-tw,103,tw,14,4,e.live?0x164B40:PANEL2);
        center(c,F_SMALL,382-tw/2,106,e.live?EMERALD:MUTED,tag);
        if(t.mode==MODE_PLUGGED)text(c,F_SMALL,215,106,GOLD,"Not currently charging");
        else if(e.live)FMT(b,"%+.1f%% per hour",e.rate),text(c,F_SMALL,215,106,MUTED,b);
        else text(c,F_SMALL,215,106,MUTED,"New 3DS XL estimate");
    }

    /* Status badges */
    Color mc=t.mode==MODE_FULL?EMERALD:col;
    roundrect(c,8,128,104,18,5,mix(PANEL,mc,42));
    center(c,F_SMALL,60,133,mc,modeName());
    roundrect(c,117,128,111,18,5,PANEL2);
    const char *ac=!t.adapterOk?"AC UNKNOWN":t.adapter?"AC ADAPTER":"NO AC ADAPTER";
    center(c,F_SMALL,172,133,t.adapterOk&&t.adapter?BLUE:MUTED,ac);
    roundrect(c,233,128,69,18,5,PANEL2);
    if(t.voltageOk)FMT(b,"%.2f V",voltage());else FMT(b,"-- V");
    center(c,F_SMALL,267,133,WHITE,b);
    roundrect(c,307,128,85,18,5,PANEL2);
    if(t.source==SRC_NONE)FMT(b,"--");
    else if(t.mode==MODE_FULL)FMT(b,"100%% ready");
    else {duration(d,sizeof(d),e.minutes);FMT(b,"%s",d);}
    if(t.source!=SRC_NONE&&t.mode==MODE_FULL&&t.pct<100)FMT(b,"Full");
    center(c,F_SMALL,349,133,WHITE,b);
    drawGraph(c);
}

static void infoCard(int col,int row,const char *label,const char *value,Color vc){
    int x=6+col*156,y=23+row*38;
    card(&bottom,x,y,152,34);
    text(&bottom,F_SMALL,x+9,y+13,MUTED,label);
    right(&bottom,F_BOLD,x+143,y+12,vc,value);
}

#define BTN_Y 207
#define BTN_H 28
#define RESET_X 6
#define EXIT_X 163
#define BTN_W 151

static int hitButton(int x,int y){
    if(y<BTN_Y||y>=BTN_Y+BTN_H)return 0;
    if(x>=RESET_X&&x<RESET_X+BTN_W)return 1;
    if(x>=EXIT_X&&x<EXIT_X+BTN_W)return 2;
    return 0;
}

static void drawBottom(void){
    Canvas *c=&bottom;char b[96],d[32];
    rect(c,0,0,320,240,BG);
    text(c,F_BOLD,8,5,WHITE,"SYSTEM & POWER");
    elapsedString(d,sizeof(d),nowMs-sessionStart);
    FMT(b,"Session %s",d);
    right(c,F_SMALL,312,7,MUTED,b);

    infoCard(0,0,"Console",!t.consoleOk?"Unknown":t.new3ds?"New 3DS":"Old 3DS",WHITE);
    if(t.source==SRC_MCU)FMT(b,"%d%%",t.pct);
    else if(t.source==SRC_PTM)FMT(b,"%d/5 bars",t.ptmLevel);
    else FMT(b,"Unavailable");
    infoCard(1,0,t.source==SRC_PTM?"PTM":"MCU exact",b,batteryColor());

    if(t.voltageOk)FMT(b,"%.2f V",voltage());else FMT(b,"Unavailable");
    infoCard(0,1,"Voltage",b,WHITE);
    const char *power;
    if(!t.chargeOk&&!t.adapterOk)power="Unavailable";
    else if(t.charging&&t.chargeOk)power="Charging";
    else if(t.adapter&&t.adapterOk)power=t.mode==MODE_FULL?"AC / Full":"AC / Idle";
    else power="On battery";
    infoCard(1,1,"Power",power,t.mode==MODE_CHARGING?EMERALD:WHITE);

    infoCard(0,2,"Wi-Fi",!t.wifiOk?"Unavailable":t.wifi?"Connected":"Disconnected",t.wifiOk&&t.wifi?BLUE:WHITE);
    FMT(b,"%d%%",(int)lroundf(clampf(t.slider,0,1)*100));
    infoCard(1,2,"3D slider",b,WHITE);

    Estimate e=estimate();
    card(c,6,139,308,34);
    if(t.source==SRC_NONE){
        text(c,F_BODY,14,145,WHITE,"Battery reading unavailable");
    }else if(t.mode==MODE_FULL){
        text(c,F_BOLD,14,144,EMERALD,"Time to Full Charge: FULLY CHARGED");
    }else{
        duration(d,sizeof(d),e.minutes);
        FMT(b,"%s: %s",t.mode==MODE_CHARGING?"Time to Full Charge":t.mode==MODE_PLUGGED?"Charge estimate":"Play Time Left",d);
        text(c,F_BOLD,14,144,WHITE,b);
        right(c,F_SMALL,306,146,e.live?EMERALD:MUTED,e.live?"LIVE":"EST.");
    }
    char change[24],rate[40];
    if(haveStart&&t.source!=SRC_NONE&&startSource==t.source)FMT(change,"%+d%%",t.pct-startPct);
    else FMT(change,"--");
    if(t.mode==MODE_FULL)FMT(rate,"0.0%%/h");
    else if(t.mode==MODE_PLUGGED)FMT(rate,"Not charging");
    else if(t.source==SRC_NONE)FMT(rate,"Rate unavailable");
    else FMT(rate,"%+.1f%%/h %s",e.rate,e.live?"live":"est.");
    FMT(b,"Change %s    Rate %s",change,rate);
    text(c,F_SMALL,14,161,MUTED,b);
    FMT(b,"AC: %s",!t.adapterOk?"Unknown":t.adapter?"Connected":"Disconnected");
    right(c,F_SMALL,306,161,t.adapterOk&&t.adapter?BLUE:MUTED,b);

    card(c,6,176,308,26);
    text(c,F_SMALL,14,186,MUTED,"VOLTAGE GUIDE");
    text(c,F_SMALL,91,186,CORAL,"3.3V low");
    text(c,F_SMALL,151,186,GOLD,"3.7V nominal");
    right(c,F_SMALL,306,186,TEAL,"4.2V full");

    roundrect(c,RESET_X,BTN_Y,BTN_W,BTN_H,6,pressed==1?0x39718A:0x244763);
    center(c,F_BOLD,RESET_X+BTN_W/2,BTN_Y+9,WHITE,"RESET GRAPH");
    roundrect(c,EXIT_X,BTN_Y,BTN_W,BTN_H,6,pressed==2?0xA64B50:0x71343F);
    center(c,F_BOLD,EXIT_X+BTN_W/2,BTN_Y+9,WHITE,"EXIT (START)");
}

static void render(void){drawTop();drawBottom();}

#ifndef HOST_PREVIEW
#include <3ds.h>

static bool mcuReady,ptmReady,acReady;
static uint64_t clockMs(void){
    return (uint64_t)((double)svcGetSystemTick()*1000.0/(double)SYSCLOCK_ARM11);
}
static void poll(void){
    u8 v=0;
    t.source=SRC_NONE;
    if(mcuReady&&R_SUCCEEDED(MCUHWC_GetBatteryLevel(&v))&&v<=100){
        t.pct=v;t.source=SRC_MCU;
    }else if(ptmReady&&R_SUCCEEDED(PTMU_GetBatteryLevel(&v))&&v<=5){
        t.ptmLevel=v;t.pct=v*20;t.source=SRC_PTM;
    }
    t.voltageOk=false;
    if(mcuReady&&R_SUCCEEDED(MCUHWC_GetBatteryVoltage(&v))&&v>0){
        t.rawVoltage=v;t.voltageOk=true;
    }
    t.chargeOk=t.adapterOk=false;
    t.charging=t.adapter=false;
    if(ptmReady){
        if(R_SUCCEEDED(PTMU_GetBatteryChargeState(&v))){t.chargeOk=true;t.charging=v!=0;}
        bool a=false;
        if(R_SUCCEEDED(PTMU_GetAdapterState(&a))){t.adapterOk=true;t.adapter=a;}
    }
    u32 wifi=0;
    t.wifiOk=acReady&&R_SUCCEEDED(ACU_GetWifiStatus(&wifi));
    t.wifi=t.wifiOk&&wifi!=0;
    float s=osGet3DSliderState();
    t.slider=isfinite(s)?clampf(s,0,1):0;
}
static void present(Canvas *c,gfxScreen_t screen){
    u8 *fb=gfxGetFramebuffer(screen,GFX_LEFT,NULL,NULL);
    if(!fb)return;
    for(int x=0;x<c->w;x++){
        u8 *p=fb+x*240*3;
        for(int y=239;y>=0;y--){
            Color col=c->px[y*400+x];
            *p++=(u8)(col&255);
            *p++=(u8)((col>>8)&255);
            *p++=(u8)((col>>16)&255);
        }
    }
}
int main(void){
    gfxInitDefault();
    gfxSet3D(false);
    mcuReady=R_SUCCEEDED(mcuHwcInit());
    ptmReady=R_SUCCEEDED(ptmuInit());
    acReady=R_SUCCEEDED(acInit());
    bool isNew=false;
    t.consoleOk=R_SUCCEEDED(APT_CheckNew3DS(&isNew));
    t.new3ds=isNew;

    nowMs=clockMs();
    poll();t.mode=powerMode();resetSession();
    uint64_t lastPoll=nowMs;
    bool dirty=true,running=true;
    int touchStart=0;

    while(running&&aptMainLoop()){
        hidScanInput();
        u32 down=hidKeysDown(),held=hidKeysHeld(),up=hidKeysUp();
        if(down&KEY_START)break;
        touchPosition pos={0};
        if(held&KEY_TOUCH)hidTouchRead(&pos);
        if(down&KEY_TOUCH){
            touchStart=hitButton(pos.px,pos.py);
            pressed=touchStart;dirty=true;
        }
        if((held&KEY_TOUCH)&&touchStart){
            int p=hitButton(pos.px,pos.py)==touchStart?touchStart:0;
            if(p!=pressed){pressed=p;dirty=true;}
        }
        if(up&KEY_TOUCH){
            int action=pressed;
            touchStart=0;pressed=0;dirty=true;
            if(action==2)running=false;
            if(action==1){
                nowMs=clockMs();
                poll();t.mode=powerMode();resetSession();
                lastPoll=nowMs;
            }
        }
        nowMs=clockMs();
        if(nowMs-lastPoll>=1000){
            poll();updateTracking();
            lastPoll=nowMs;dirty=true;
        }
        if(dirty&&running){
            render();
            present(&top,GFX_TOP);
            present(&bottom,GFX_BOTTOM);
            gfxFlushBuffers();
            gfxSwapBuffers();
            gspWaitForVBlank();
            dirty=false;
        }
        /* Low-power polling; touch and buttons remain responsive. */
        svcSleepThread(30LL*1000LL*1000LL);
    }
    if(acReady)acExit();
    if(ptmReady)ptmuExit();
    if(mcuReady)mcuHwcExit();
    gfxExit();
    return 0;
}
#endif
