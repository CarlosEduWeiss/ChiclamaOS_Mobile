#ifndef CHICLAMA_CLOCK_PACKET_H
#define CHICLAMA_CLOCK_PACKET_H
/* 5 ASCII HH:MM, 10 ASCII DD.MM.YYYY, one numeric weekday (0=Sunday).
   GUI start includes a mode byte first; GUI polls omit mode. */
enum { CLOCK_TIME_LEN=5, CLOCK_DATE_LEN=10, CLOCK_PACKET_LEN=16 };
#endif
