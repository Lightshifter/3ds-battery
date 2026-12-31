#include "source/main.c"
#include <assert.h>

static void save(Canvas *c,const char *name){
    FILE *f=fopen(name,"wb");assert(f);
    fprintf(f,"P6\n%d 240\n255\n",c->w);
    for(int y=0;y<240;y++)for(int x=0;x<c->w;x++){
        Color p=c->px[y*400+x];
        fputc((p>>16)&255,f);fputc((p>>8)&255,f);fputc(p&255,f);
    }
    fclose(f);
}
static void output(const char *name){
    char b[128];render();
    snprintf(b,sizeof b,"build/%s-top.ppm",name);save(&top,b);
    snprintf(b,sizeof b,"build/%s-bottom.ppm",name);save(&bottom,b);
}
int main(void){
    t=(Telemetry){.pct=78,.source=SRC_MCU,.rawVoltage=201,.voltageOk=true,
      .chargeOk=true,.adapterOk=true,.wifiOk=true,.wifi=true,.consoleOk=true,.new3ds=true,.slider=.65f};
    nowMs=0;t.mode=powerMode();resetSession();
    Estimate e=estimate();assert(e.minutes>0&&!e.live);
    output("launch");
    for(int i=1;i<200;i++){
        nowMs=(uint64_t)i*1000;
        t.rawVoltage=201-(i/70)+(i%37==0?1:0);
        updateTracking();
    }
    output("battery");
    nowMs=0;t.pct=42;t.charging=true;t.adapter=true;t.rawVoltage=199;
    t.mode=powerMode();resetSession();
    e=estimate();assert(e.minutes>0&&!e.live);
    for(int i=1;i<200;i++){
        nowMs=(uint64_t)i*3000;
        t.pct=42+i/65;t.rawVoltage=199+i/60;
        updateTracking();
    }
    e=estimate();assert(e.live);
    output("charging");
    t.pct=100;t.charging=false;t.mode=powerMode();assert(t.mode==MODE_FULL);
    output("full");
    t.pct=12;t.adapter=false;t.rawVoltage=174;t.mode=powerMode();resetSession();output("low");
    t.pct=30;t.mode=powerMode();resetSession();output("medium");
    t.source=SRC_PTM;t.ptmLevel=3;t.pct=60;t.voltageOk=false;t.mode=powerMode();resetSession();output("fallback");
    t.source=SRC_NONE;t.mode=powerMode();resetSession();output("unavailable");
    assert(fabsf(chargeMinutes(0)-210)<.01f);
    assert(hitButton(20,220)==1&&hitButton(200,220)==2&&hitButton(159,220)==0);
    puts("Preview and estimation checks passed.");
    return 0;
}
