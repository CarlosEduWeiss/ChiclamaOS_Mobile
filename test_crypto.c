#include <assert.h>
#include <stdio.h>
#include "entry.c"
static const unsigned char *input;
static unsigned pos;
static int calendar_byte(void) { return input[pos++]; }
int main(void) {
    usbio_t io={0};
    io.recv8=calendar_byte;
    input=(const unsigned char*)"23:5920.12.2026\x00";
    pos=0; assert(read_clock(&io) && pos==CLOCK_PACKET_LEN);
    assert(clock_text[0]=='2' && clock_text[2]==':' && clock_text[4]=='9');
    assert(date_text[0]=='2' && date_text[2]=='.' && date_text[5]=='.' && date_text[9]=='6');
    assert(clock_weekday==0);
    pos=0; assert(!read_clock(&io) && pos==CLOCK_PACKET_LEN);
    input=(const unsigned char*)"00:0021.12.2026\x01";
    pos=0; assert(read_clock(&io) && pos==CLOCK_PACKET_LEN);
    assert(clock_text[0]=='0' && clock_text[4]=='0');
    assert(date_text[1]=='1' && clock_weekday==1);
    puts("PASS: calendar packet receiver, unchanged poll and day rollover");
    assert(gui_selftest(2)==1);
    assert(gui_selftest(3)==1);
    assert(ramtest()==0);
    puts("PASS: RAM scratch and CRC32 123456789");
#ifndef CHICLAMA_NO_SHA
    assert(gui_selftest(4)==1);
    puts("PASS: SHA256 abc");
#else
    assert(gui_selftest(4)==0);
    puts("PASS: SHA256 explicitly unavailable");
#endif
    return 0;
}
