/* Reference profile for Telink development boards, not a BT425 board definition. */
#pragma once
#define KIT_NAME "K1 KISS"
#define KIT_NAME_BYTES 'K','1',' ','K','I','S','S'
#define KISS_UUID(n) 0xbb,0x68,0x1f,0x96,0xb0,0x01,0x49,0xae,0xc9,0x46,0x2a,0xba,n,0,0,0
#define NUS_UUID(n)  0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,n,0,0x40,0x6e
#define RAW_UUID(n) n,0xff

enum { KISS_RX=14, KISS_TX=17, NUS_RX=20, NUS_TX=23, RAW_RX=26, RAW_TX=29 };
#ifdef KIT_OTA
enum { AT_RX=31, AT_TX=34, OTA_VALUE=37 };
int at_enabled(void);
#endif
extern volatile unsigned char bridge_rx_overflow;
void my_att_init(void);
void bridge_poll(void);
void bridge_reset(void);
unsigned short bridge_route(void);
int bridge_write(void *packet);
