#include "mock.h"
#include "app_att.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

my_fifo_t spp_rx_fifo={.size=80,.num=16};
static attribute_t *att;
static unsigned route, received, sent, busy, closed, chunks;
static u8 air[2048], wire[2048];

void bls_att_setAttributeTable(u8 *p) { att=(attribute_t*)p; }
void bls_ll_terminateConnection(int reason) { assert(reason==0x13); closed++; }
int blc_gatt_pushHandleValueNotify(int conn, int handle, u8 *p, int n) {
    assert(conn==1 && handle==(int)route && n>0 && n<=20);
    if(busy){ busy--; return 1; }
    assert(received+n<=sizeof air);
    memcpy(air+received,p,n);
    received+=n;
    chunks++;
    return BLE_SUCCESS;
}
void uart_send_dma(unsigned char *p) {
    uart_data_t *block=(uart_data_t*)p;
    assert(!isUartTxDone && sent+block->len<=sizeof wire);
    memcpy(wire+sent,block->data,block->len);
    sent+=block->len;
}
u8 *my_fifo_get(my_fifo_t *f) {
    if(f->rptr==f->wptr) return NULL;
    return f->data[f->rptr%f->num];
}
void my_fifo_pop(my_fifo_t *f) { f->rptr++; }

static void reset(unsigned rx) {
    controller_event_handler(HCI_FLAG_EVENT_TLK_MODULE|BLT_EV_FLAG_TERMINATE,0,0);
    assert(!bridge_route());
    controller_event_handler(HCI_FLAG_EVENT_TLK_MODULE|BLT_EV_FLAG_CONNECT,0,0);
    received=sent=busy=closed=chunks=0;
    isUartTxDone=1;
    route=rx;
    att[rx+1].pAttrValue[0]=1;
    assert(bridge_route()==route);
}

static void uart_in(const u8 *p, unsigned n) {
    while(n){
        unsigned amount=n>64 ? 64:n;
        u8 *slot=spp_rx_fifo.data[spp_rx_fifo.wptr++%16];
        slot[0]=amount;
        slot[1]=0;
        memcpy(slot+4,p,amount);
        p+=amount;
        n-=amount;
    }
}

static void ble_in(const u8 *p, unsigned n, unsigned tx) {
    while(n){
        unsigned amount=n>20 ? 20:n;
        rf_packet_att_write_t packet={.l2capLen=amount+3,.handle=tx};
        memcpy(packet.value,p,amount);
        att[tx].w(&packet);
        p+=amount;
        n-=amount;
    }
}

static void check_channel(unsigned rx) {
    u8 payload[660];
    for(unsigned i=0;i<sizeof payload;i++) payload[i]=(u8)i;
    reset(rx);
    assert(att[rx+1].attrLen==2 && att[rx+3].w);
    assert(att[rx-1].pAttrValue[1]==rx && att[rx+2].pAttrValue[1]==rx+3);
    for(unsigned trial=0;trial<35;trial++){
        received=sent=0;
        uart_in(payload,sizeof payload);
        busy=3;
        ble_in(payload,sizeof payload,rx+3);
        for(unsigned i=0;i<64;i++){
            bridge_poll();
            if(i%2) isUartTxDone=1;
        }
        assert(!closed && received==sizeof payload && sent==sizeof payload);
        assert(!memcmp(payload,air,received) && !memcmp(payload,wire,sent));
    }
}

int main(void) {
    my_att_init();
    assert(att && att[0].attNum==29);
    for(unsigned h=1;h<=29;h++) assert(att[h].uuidLen==2 || att[h].uuidLen==16);
    check_channel(KISS_RX);
    check_channel(NUS_RX);
    check_channel(RAW_RX);
    puts("PASS BLE KISS / NUS / FF00 bidirectional 660-byte streams, UART busy, BLE retries, wraparound");
    reset(KISS_RX);
    u8 frame[39];
    assert(fread(frame,1,sizeof frame,stdin)==sizeof frame);
    uart_in(frame,sizeof frame);
    bridge_poll(); bridge_poll();
    assert(received==39 && chunks==2 && !memcmp(frame,air,39));
    puts("PASS F4MLV key 2 replay: 39 bytes in 20 + 19");
    reset(KISS_RX);
    ble_in(frame,39,NUS_TX);
    bridge_poll();
    assert(!sent);
    ble_in(frame,39,KISS_TX);
    reset(KISS_RX);
    bridge_poll();
    assert(!sent);
    for(int i=0;i<30;i++) ble_in(frame,39,KISS_TX);
    bridge_poll();
    assert(closed && !sent);
    reset(KISS_RX);
    bridge_rx_overflow=1;
    bridge_poll();
    assert(closed && !received);
    puts("PASS inactive service, disconnect, congestion in both directions");
}

/* The Linux peripheral uses the same UART input and notification path as
 * the tests. Its simulated UART cannot reach a radio. */
int demo_replay(const u8 *frame, unsigned length, u8 *out) {
    if(!length || length>660) return 0;
    my_att_init();
    reset(KISS_RX);
    uart_in(frame,length);
    for(unsigned i=0;i<64;i++) bridge_poll();
    if(received!=length || closed) return 0;
    memcpy(out, air, received);
    return (int)received;
}
