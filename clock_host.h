#ifndef CHICLAMA_CLOCK_HOST_H
#define CHICLAMA_CLOCK_HOST_H
#include <time.h>
#include <stdint.h>
#include <string.h>
#include "clock_packet.h"
static int encode_clock_packet(const struct tm *local,uint8_t *out) {
    char t[CLOCK_TIME_LEN+1],d[CLOCK_DATE_LEN+1];
    if(local->tm_wday<0 || local->tm_wday>6 ||
       strftime(t,sizeof(t),"%H:%M",local)!=CLOCK_TIME_LEN ||
       strftime(d,sizeof(d),"%d.%m.%Y",local)!=CLOCK_DATE_LEN)
        return 0;
    memcpy(out,t,CLOCK_TIME_LEN);
    memcpy(out+CLOCK_TIME_LEN,d,CLOCK_DATE_LEN);
    out[CLOCK_PACKET_LEN-1]=(uint8_t)local->tm_wday;
    return 1;
}
#endif
