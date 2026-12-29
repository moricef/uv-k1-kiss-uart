/* Standard BLE KISS (hessu/aprs-specs), Nordic UART and a raw FF00 data pair.
 * Handles use the phone's perspective: RX is a notification, TX is a write. */
#ifdef BRIDGE_TEST
#include "mock.h"
#else
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#endif
#include "app_att.h"
#ifdef KIT_OTA
#include "at.h"
#endif

static const u16 primary=0x2800, decl=0x2803, ccc=0x2902;
static const u16 gap=0x1800, name_id=0x2a00, appearance_id=0x2a01, interval_id=0x2a04;
static const u16 gatt=0x1801, change_id=0x2a05;
static const u8 name[]=KIT_NAME, name_decl[]={2,3,0,0,0x2a}, app_decl[]={2,5,0,1,0x2a};
static const u8 int_decl[]={2,7,0,4,0x2a}, change_decl[]={0x20,10,0,5,0x2a};
static u16 appearance, intervals[]={12,24,0,400}, changed[2], change_enabled;
static u8 input[20], output[20];

#define PROFILE(p, id, first, rx, tx) \
    static const u8 p##_svc[]={id(first)}, p##_rx[]={id(3)}, p##_tx[]={id(2)}; \
    static const u8 p##_notify[]={0x12,rx,0,id(3)}, p##_write[]={0x0c,tx,0,id(2)}; \
    static u8 p##_enabled[2]

PROFILE(kiss, KISS_UUID, 1, KISS_RX, KISS_TX);
PROFILE(nus, NUS_UUID, 1, NUS_RX, NUS_TX);
/* FF00 uses FF01 (not FF03) for notifications. */
#define VENDOR_ID(n) RAW_UUID((n)==3 ? 1 : (n))
PROFILE(raw, VENDOR_ID, 0, RAW_RX, RAW_TX);

#ifdef KIT_OTA
/* Telink OTA service. power.c opens it for a short time after a long press. */
static const u8 ota_svc[]={TELINK_OTA_UUID_SERVICE}, ota_id[]={TELINK_SPP_DATA_OTA};
static const u8 ota_decl[]={6,OTA_VALUE,0,TELINK_SPP_DATA_OTA};
static u8 ota_value;
int ota_write(void *packet);
/* AT command pair inside the FF00 service. */
static const u8 at_rx[]={0x21,0xff}, at_tx[]={0x22,0xff};
static const u8 at_notify[]={0x12,AT_RX,0,0x21,0xff}, at_decl[]={0x0c,AT_TX,0,0x22,0xff};
static u8 at_ccc[2];
int at_enabled(void) { return at_ccc[0]&1; }
#define RAW_ATTRS 11
#define LAST_ATTR OTA_VALUE
#define NAME_DATA at_name
#define NAME_SIZE sizeof(at_name)
#else
#define RAW_ATTRS 6
#define LAST_ATTR RAW_TX
#define NAME_DATA name
#define NAME_SIZE (sizeof(name)-1)
#endif

#define ATTR(n,perm,id,size,ptr,cb) \
    {n,perm,sizeof(id),size,(u8*)&(id),(u8*)(ptr),cb,0}
#define READ(n,id,val) ATTR(n,1,id,sizeof(val),&(val),0)
#define CLIENT(val) ATTR(0,3,ccc,2,&(val),0)
#define CHANNEL(p,count) \
    READ(count,primary,p##_svc), READ(0,decl,p##_notify), \
    READ(0,p##_rx,output), CLIENT(p##_enabled), READ(0,decl,p##_write), \
    ATTR(0,2,p##_tx,sizeof(input),input,bridge_write)

static const attribute_t table[]={
    {LAST_ATTR,0,0,0,0,0,0,0},
    READ(7,primary,gap), READ(0,decl,name_decl), ATTR(0,1,name_id,NAME_SIZE,NAME_DATA,0),
    READ(0,decl,app_decl), READ(0,appearance_id,appearance),
    READ(0,decl,int_decl), READ(0,interval_id,intervals),
    READ(4,primary,gatt), READ(0,decl,change_decl), READ(0,change_id,changed), CLIENT(change_enabled),
    CHANNEL(kiss,6), CHANNEL(nus,6), CHANNEL(raw,RAW_ATTRS)
#ifdef KIT_OTA
    , READ(0,decl,at_notify), READ(0,at_rx,output), CLIENT(at_ccc)
    , READ(0,decl,at_decl), ATTR(0,2,at_tx,sizeof(input),input,at_write)
    , READ(3,primary,ota_svc), READ(0,decl,ota_decl), ATTR(0,3,ota_id,1,&ota_value,ota_write)
#endif
};
typedef char check_table_size[sizeof(table)/sizeof(table[0])==LAST_ATTR+1 ? 1 : -1];

void my_att_init(void) { bls_att_setAttributeTable((u8 *)table); }
void bridge_reset(void) {
    kiss_enabled[0]=nus_enabled[0]=raw_enabled[0]=0;
#ifdef KIT_OTA
    at_ccc[0]=0;
    at_reset();
#endif
}
u16 bridge_route(void) {
    if(kiss_enabled[0]&1) return KISS_RX;
    if(nus_enabled[0]&1) return NUS_RX;
    if(raw_enabled[0]&1) return RAW_RX;
    return 0;
}
