#include <assert.h>
#include <stdio.h>
#include "clock_host.h"
#define BG 0x0843
#define CYAN 0x07ff
#define MAGENTA 0xf81f
#define WHITE 0xffff
#define ROW_BG 0x10a6
static unsigned gui_ch,clock_weekday,rects;
static char clock_text[]="21:45",date_text[]="20.12.2026";
static void gui_fill(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t c) {
    (void)c;
    assert(w&&h);
    assert(x+w<=(gui_ch==1?240:128));
    assert(y+h<=(gui_ch==1?320:160));
    rects++;
}
static void gui_text(unsigned x,unsigned y,const char *s,unsigned scale,
                     uint16_t fg,uint16_t bg) {
    assert(fg!=bg);
    gui_fill(x,y,strlen(s)*6*scale,8*scale,fg);
}
#include "clock_ui.h"
int main(void) {
    uint8_t packet[CLOCK_PACKET_LEN];
    struct tm t={.tm_year=126,.tm_mon=11,.tm_mday=20,.tm_hour=21,
                 .tm_min=45,.tm_wday=0};
    assert(encode_clock_packet(&t,packet));
    assert(!memcmp(packet,"21:4520.12.2026",15) && packet[15]==0);
    t.tm_year=128;t.tm_mon=1;t.tm_mday=29;t.tm_hour=0;t.tm_min=0;t.tm_wday=2;
    assert(encode_clock_packet(&t,packet));
    assert(!memcmp(packet,"00:0029.02.2028",15) && packet[15]==2);
    t.tm_wday=7;
    assert(!encode_clock_packet(&t,packet));
    for(gui_ch=1;gui_ch<=2;gui_ch++) {
        for(clock_weekday=0;clock_weekday<7;clock_weekday++) {
            rects=0;
            gui_clock_frame();
            gui_clock();
            assert(rects>=28);
        }
    }
    puts("PASS: USB calendar format, midnight/leap date, clock elements fit both screens");
}
