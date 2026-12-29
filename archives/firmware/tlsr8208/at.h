/* AT commands on FF22 (answers on FF21), as on the original firmware, and saved settings. */
#pragma once
#define NAME_MAX 18
extern unsigned char at_name[NAME_MAX], at_scan[NAME_MAX + 2];
void at_load(void);
void at_reset(void);
void at_poll(void);
int at_busy(void);
void at_paint_stack(void);
int at_write(void *packet);
unsigned int at_baud(void);
unsigned char at_power(void);
