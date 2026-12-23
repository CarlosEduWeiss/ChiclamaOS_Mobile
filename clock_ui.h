#ifndef CHICLAMA_CLOCK_UI_H
#define CHICLAMA_CLOCK_UI_H

/* Original low-memory circuit pattern; coordinates in 120 x 160 units.
   Scaled to 240 x 320 on the inner screen; centered on the outer screen. */
static void gui_clock_frame(void) {
    static const uint8_t traces[][4] = {
        {0,3,20,2},{0,3,2,15},{2,16,7,2},{8,14,3,6},
        {100,3,20,2},{118,3,2,15},{111,16,7,2},{109,14,3,6},
        {0,134,19,2},{17,134,2,12},{19,144,20,2},{37,144,2,12},
        {101,134,19,2},{101,134,2,12},{81,144,20,2},{81,144,2,12},
        {47,133,26,2},{47,135,2,18},{71,135,2,18},{47,153,26,2},
        {52,138,16,11}
    };
    unsigned s=gui_ch==1?2:1, x=gui_ch==1?0:4;
    for(unsigned i=0;i<sizeof(traces)/sizeof(traces[0]);i++) {
        const uint8_t *a=traces[i];
        gui_fill(x+a[0]*s,a[1]*s,a[2]*s,a[3]*s,
                 i<8?0x855f:i<16?0x3d78:i<20?MAGENTA:CYAN);
    }
    gui_fill(x,48*s,120*s,79*s,ROW_BG);
    gui_fill(x,48*s,120*s,s,MAGENTA);
    gui_fill(x,126*s,120*s,s,CYAN);
    gui_text(x+60*s-24*(s+1),10*s,"CHICLAMA",s+1,CYAN,BG);
    gui_text(x+60*s-54,30*s,"OS MOBILE",2,WHITE,BG);
}

static void gui_clock(void) {
    static const char days[7][8]={
        "DOMINGO","SEGUNDA","TERCA","QUARTA","QUINTA","SEXTA","SABADO"
    };
    const char *day=days[clock_weekday];
    unsigned n=0;
    while(day[n]) n++;
    unsigned inner=gui_ch==1,s=1+inner;
    unsigned center=inner?120:64,scale=2*(s+1);
    unsigned y=inner?177:94;
    gui_text(center-15*scale,inner?122:57,clock_text,scale,WHITE,ROW_BG);
    gui_fill(inner?12:4,y,inner?216:120,8*s,ROW_BG);
    gui_text(center-3*s*n,y,day,s,CYAN,ROW_BG);
    gui_text(center-30*(s+1),inner?204:107,date_text,s+1,WHITE,ROW_BG);
}
#endif
