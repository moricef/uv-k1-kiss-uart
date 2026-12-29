/* Host substitutes for the SDK calls used by at.c. One tick is 1 us. */
#pragma once
#include <string.h>
#include "mock.h"
#define CFG_ADR_MAC_128K_FLASH 0x1F000
extern u32 now_us;
extern u8 flash[0x20000];
extern int reboots, erases;
static inline u32 clock_time(void) { return now_us; }
static inline int clock_time_exceed(u32 ref, u32 us) { return (u32)(now_us - ref) > us; }
static inline void start_reboot(void) { reboots++; }
static inline void flash_read_page(u32 a, u32 n, u8 *p) { memcpy(p, flash + a, n); }
static inline void flash_erase_sector(u32 a) { memset(flash + a, 255, 4096); erases++; }
static inline void flash_write_page(u32 a, u32 n, u8 *p) { while (n--) flash[a++] &= *p++; }
