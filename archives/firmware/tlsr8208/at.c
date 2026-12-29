/* Supported: AT, AT+GMR, AT+NAME?, AT+NAME=x, AT+BAUD?, AT+BAUD=0..9, AT+RFPW?, AT+RFPW=0..39,
 * AT+LBDADDR?, AT+STACK?, AT+RST, AT+RESTORE. Lines end with CR or LF. Codes and answer formats are those
 * of the original firmware. Name, rate and power apply after AT+RST. */
#ifdef POWER_TEST
#include "at_mock.h"
#else
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "vendor/common/blt_common.h"
#endif
#include "app_att.h"
#include "at.h"

#define SETTINGS 0xF000 /* last sector before 0x10000: outside both 60 KB firmware slots */
#define MAGIC 0x3153314Bu
#define RESET_US 400000

typedef struct {
	u32 magic;
	u8 baud, power, name[NAME_MAX];
	u32 sum;
} settings_t;

static const u32 rates[] = {576000, 1000000, 9600, 14400, 19200, 38400, 57600, 115200, 256000, 460800};
static const u8 powers[] = {63, 61, 58, 56, 53, 51, 49, 47, 45, 43, 41, 39, 37, 35, 33, 31, 29, 27, 25, 23,
	191, 189, 187, 185, 182, 180, 178, 176, 174, 172, 169, 168, 164, 163, 162, 160, 158, 156, 154, 152};

static settings_t saved, next; /* in use since the last start, and to use after the next one */
u8 at_name[NAME_MAX], at_scan[NAME_MAX + 2];
static char line[40], out[64];
static u8 line_len, line_ready, out_len, out_pos, resetting;
static u32 reset_tick;

static u32 checksum(const settings_t *s)
{
	const u8 *p = (const u8 *)s;
	u32 sum = 0x5A5A;
	for (u32 i = 0; i < __builtin_offsetof(settings_t, sum); i++)
		sum = sum * 31 + p[i];
	return sum;
}

static void defaults(settings_t *s)
{
	memset(s, 0, sizeof(*s));
	s->magic = MAGIC;
	s->baud = 5;
	s->power = 24;
	memcpy(s->name, KIT_NAME, sizeof(KIT_NAME));
}

static u32 name_len(const u8 *name)
{
	u32 n = 0;
	while (n < NAME_MAX && name[n])
		n++;
	return n;
}

void at_load(void)
{
	flash_read_page(SETTINGS, sizeof(saved), (u8 *)&saved);
	if (saved.magic != MAGIC || saved.sum != checksum(&saved) || saved.baud >= sizeof(rates) / sizeof(rates[0]) ||
	    saved.power >= sizeof(powers) || !name_len(saved.name))
		defaults(&saved);
	memcpy(&next, &saved, sizeof(next));
	memcpy(at_name, saved.name, NAME_MAX);
	u32 n = name_len(saved.name);
	at_scan[0] = n + 1; /* complete local name; the rest of the buffer is empty structures */
	at_scan[1] = 9;
	memcpy(at_scan + 2, saved.name, n);
}

u32 at_baud(void) { return rates[saved.baud]; }
u8 at_power(void) { return powers[saved.power]; }
int at_busy(void) { return line_ready || out_pos < out_len || resetting; }

void at_reset(void)
{
	line_len = line_ready = out_len = out_pos = 0;
}

/* Fill the unused stack with a pattern, to report later how much was never touched. */
#ifdef POWER_TEST
static u8 stack_area[256];
#define STACK_LOW stack_area
#define STACK_TOP (stack_area + sizeof(stack_area))
#else
extern u8 _end_bss_[];
#define STACK_LOW _end_bss_
#define STACK_TOP ((u8 *)&here - 64)
#endif

void at_paint_stack(void)
{
	volatile u32 here = 0;
	(void)here;
	for (volatile u8 *p = STACK_LOW; p < (volatile u8 *)STACK_TOP; p++)
		*p = 0xA5;
}

static u32 stack_free(void)
{
	volatile u32 here = 0;
	const volatile u8 *p = STACK_LOW;
	(void)here;
	while (p < (volatile u8 *)STACK_TOP && *p == 0xA5)
		p++;
	return p - (const volatile u8 *)STACK_LOW;
}

static void put(const char *s)
{
	while (*s && out_len < sizeof(out))
		out[out_len++] = *s++;
}

static void put_num(u32 v)
{
	char b[11];
	u32 i = sizeof(b);
	b[--i] = 0;
	do {
		b[--i] = '0' + v % 10;
		v /= 10;
	} while (v);
	put(b + i);
}

/* Written now, used after a restart. A power cut in between brings the defaults back. */
static int store(void)
{
	settings_t check;
	next.sum = checksum(&next);
	flash_erase_sector(SETTINGS);
	flash_write_page(SETTINGS, sizeof(next), (u8 *)&next);
	flash_read_page(SETTINGS, sizeof(check), (u8 *)&check);
	return !memcmp(&check, &next, sizeof(next));
}

static const char *after(const char *s, const char *prefix)
{
	while (*prefix)
		if (*s++ != *prefix++)
			return 0;
	return s;
}

/* A decimal number below limit, or -1. */
static int number(const char *s, int limit)
{
	int v = 0;
	if (!*s)
		return -1;
	for (; *s; s++) {
		if (*s < '0' || *s > '9' || (v = v * 10 + *s - '0') >= limit)
			return -1;
	}
	return v;
}

static int set_name(const char *s)
{
	u32 n = 0;
	for (; s[n]; n++)
		if (n >= NAME_MAX || s[n] < ' ' || s[n] > '~')
			return 0;
	if (!n)
		return 0;
	memset(next.name, 0, NAME_MAX);
	memcpy(next.name, s, n);
	return store();
}

static int run(const char *cmd)
{
	const char *p;
	int v;

	if (!(cmd = after(cmd, "AT")))
		return 0;
	if (!*cmd)
		return 1;
	if ((p = after(cmd, "+GMR")) && (!*p || *p == '?')) {
		put("\r\n+VERSION: K1 KISS 1.3\r\n");
		return 1;
	}
	if ((p = after(cmd, "+NAME"))) {
		if (*p == '=')
			return set_name(p + 1);
		put("\r\n+NAME: ");
		for (u32 i = 0; i < name_len(next.name); i++) {
			char c[2] = {next.name[i], 0};
			put(c);
		}
		put("\r\n");
		return 1;
	}
	if ((p = after(cmd, "+BAUD"))) {
		if (*p == '=') {
			if ((v = number(p + 1, sizeof(rates) / sizeof(rates[0]))) < 0)
				return 0;
			next.baud = v;
			return store();
		}
		put("\r\n+BAUD: ");
		put_num(rates[next.baud]);
		put("bps\r\n");
		return 1;
	}
	if ((p = after(cmd, "+RFPW"))) {
		if (*p == '=') {
			if ((v = number(p + 1, sizeof(powers))) < 0)
				return 0;
			next.power = v;
			return store();
		}
		put("\r\n+RFPW: ");
		put_num(next.power);
		put("\r\n");
		return 1;
	}
	if (after(cmd, "+STACK")) {
		put("\r\n+STACK: ");
		put_num(stack_free());
		put("\r\n");
		return 1;
	}
	if (after(cmd, "+LBDADDR")) {
		u8 mac[6];
		flash_read_page(CFG_ADR_MAC_128K_FLASH, 6, mac);
		put("\r\n+LBDADDR: ");
		for (int i = 5; i >= 0; i--) {
			char h[3] = {"0123456789ABCDEF"[mac[i] >> 4], "0123456789ABCDEF"[mac[i] & 15], 0};
			put(h);
		}
		put("\r\n");
		return 1;
	}
	if ((p = after(cmd, "+RESTORE")) && !*p) {
		defaults(&next);
		if (!store())
			return 0;
		resetting = 1;
		return 1;
	}
	if ((p = after(cmd, "+RST")) && !*p) {
		resetting = 1;
		return 1;
	}
	return 0;
}

/* Runs inside the BLE stack: only stores the line, flash work is left to at_poll. */
int at_write(void *packet)
{
	rf_packet_att_write_t *p = packet;
	const u8 *data = (const u8 *)packet + __builtin_offsetof(rf_packet_att_write_t, value);
	if (p->l2capLen <= 3 || p->l2capLen > 23)
		return 0;
	for (int i = 0; i < p->l2capLen - 3 && !line_ready; i++) {
		if (data[i] == '\r' || data[i] == '\n') {
			if (line_len)
				line_ready = 1;
		} else if (line_len < sizeof(line) - 1) {
			line[line_len++] = data[i];
		} else {
			line[0] = '?'; /* too long: answered with ERROR */
		}
	}
	return 0;
}

void at_poll(void)
{
	if (line_ready && out_pos == out_len && !resetting) {
		out_len = out_pos = 0;
		line[line_len] = 0;
		int ok = run(line);
		put(ok ? "\r\nOK\r\n" : "\r\nERROR\r\n");
		line_len = line_ready = 0;
		if (resetting)
			reset_tick = clock_time();
	}
	if (out_pos < out_len) {
		u32 n = out_len - out_pos;
		if (n > 20)
			n = 20;
		if (!at_enabled())
			out_pos = out_len;
		else if (blc_gatt_pushHandleValueNotify(BLS_CONN_HANDLE, AT_RX, (u8 *)out + out_pos, n) == BLE_SUCCESS)
			out_pos += n;
	}
	if (resetting && clock_time_exceed(reset_tick, RESET_US))
		start_reboot();
}
