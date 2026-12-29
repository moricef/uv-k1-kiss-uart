/* gcc -DPOWER_TEST -DKIT_OTA -I../telink test_at.c -o /tmp/t && /tmp/t */
#include <assert.h>
#include <stdio.h>
#include "at.c"
u32 now_us; u8 flash[0x20000]; int reboots, erases;
static int enabled = 1, busy; static char got[256]; static int len;
int at_enabled(void) { return enabled; }
int blc_gatt_pushHandleValueNotify(int c, int h, u8 *p, int n) {
	assert(c == 1 && h == AT_RX && n > 0 && n <= 20);
	if (busy) { busy--; return 1; }
	memcpy(got + len, p, n); len += n; got[len] = 0; return 0;
}
static const char *at(const char *cmd) {
	int n = strlen(cmd); len = 0; got[0] = 0;
	for (int i = 0; i < n; i += 20) {
		rf_packet_att_write_t p = {.l2capLen = 3 + (n - i > 20 ? 20 : n - i)};
		memcpy(p.value, cmd + i, p.l2capLen - 3); at_write(&p);
	}
	for (int i = 0; i < 20; i++) { now_us += 1000; at_poll(); }
	return got;
}
static void restart(void) { at_reset(); resetting = reboots = 0; at_load(); }
#define IS(cmd, want) assert(!strcmp(at(cmd), want))
#define OK "\r\nOK\r\n"
#define ERR "\r\nERROR\r\n"
int main(void) {
	memset(flash, 255, sizeof flash);
	memcpy(flash + 0x1F000, "\x8f\x04\x51\x80\xc0\xa6", 6);
	restart();
	assert(at_baud() == 38400 && at_power() == 182 && !memcmp(at_scan, "\x08\x09K1 KISS", 9));
	IS("AT\r\n", OK); IS("AT+GMR\r\n", "\r\n+VERSION: K1 KISS 1.3\r\n" OK);
	IS("AT+BAUD?\r\n", "\r\n+BAUD: 38400bps\r\n" OK); IS("AT+NAME?\r\n", "\r\n+NAME: K1 KISS\r\n" OK);
	IS("AT+LBDADDR?\r\n", "\r\n+LBDADDR: A6C08051048F\r\n" OK); IS("AT+RFPW?\r\n", "\r\n+RFPW: 24\r\n" OK);
	at_paint_stack(); stack_area[200] = 0; IS("AT+STACK?\r\n", "\r\n+STACK: 200\r\n" OK);
	const char *bad[] = {"X\r\n", "AT+BAUD=\r\n", "AT+BAUD=10\r\n", "AT+BAUD=5x\r\n", "AT+BAUD=99999999999\r\n", "AT+RFPW=40\r\n",
		"AT+NAME=\r\n", "AT+NAME=1234567890123456789\r\n", "AT+NAME=\xc3\xa9\r\n", "AT+OTAEN=1\r\n", "AT+RSTX\r\n",
		"AT+NAME=1234567890123456789012345678901234567890123456789\r\n"};
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) IS(bad[i], ERR);
	assert(!erases);
	IS("AT+BAUD=2\r\n", OK); assert(at_baud() == 38400); IS("AT+NAME=123456789012345678\r\n", OK); IS("AT+RFPW=0\r\n", OK);
	busy = 3; IS("AT+RST\r\n", OK); assert(!reboots && at_busy()); now_us += 500000; at_poll(); assert(reboots);
	restart(); assert(at_baud() == 9600 && at_power() == 63 && at_scan[0] == 19 && !memcmp(at_name, "123456789012345678", 18));
	flash[SETTINGS + 5] ^= 1; restart(); assert(at_baud() == 38400 && at_scan[0] == 8); /* damaged settings */
	IS("AT+BAUD=7\r\n", OK); restart(); assert(at_baud() == 115200);
	IS("AT+RESTORE\r\n", OK); restart(); assert(at_baud() == 38400);
	enabled = 0; IS("AT\r\n", ""); assert(!at_busy()); enabled = 1; IS("AT\r\n", OK);
	at("AT+BA"); at_reset(); IS("AT\r\n", OK); /* disconnected in the middle of a line */
	for (u32 i = 0; i < 0x20000; i++) assert(flash[i] == 255 || (i >= SETTINGS && i < SETTINGS + 40) || (i >= 0x1F000 && i < 0x1F006));
	puts("PASS AT: answers, errors, saved settings, damaged settings, restart, congestion, disconnect");
}
