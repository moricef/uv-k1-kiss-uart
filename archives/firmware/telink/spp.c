/* Byte transport only: the K1 already escapes and frames KISS. No RF or AT commands. */
#ifdef BRIDGE_TEST
#include "mock.h"
#else
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "spp.h"
#endif
#include "app_att.h"

extern my_fifo_t spp_rx_fifo;
volatile u8 isUartTxDone=1, bridge_rx_overflow;
static uart_data_t dma_tx __attribute__((aligned(4)));
#ifdef KIT_OTA
static u8 to_uart[768]; /* 16 KB of RAM: leave room for the stack */
#else
static u8 to_uart[1024];
#endif
static u16 head, count, block_offset, last_route;
static u8 fault;

static void clear_session(void) {
    head=count=block_offset=last_route=0;
    bridge_rx_overflow=fault=0;
    spp_rx_fifo.rptr=spp_rx_fifo.wptr;
    bridge_reset();
}

int controller_event_handler(u32 h, u8 *para, int n) {
    (void)para; (void)n;
    if(h & HCI_FLAG_EVENT_TLK_MODULE){
        if((u8)h==BLT_EV_FLAG_CONNECT || (u8)h==BLT_EV_FLAG_TERMINATE)
            clear_session();
    }
    return 0;
}

int bridge_write(void *packet) {
    rf_packet_att_write_t *p=packet;
    u16 route=bridge_route();
    if(fault || !route || p->handle!=route+3 || p->l2capLen<=3 || p->l2capLen>23)
        return 0;
    u16 n=p->l2capLen-3;
    if(count+n>sizeof(to_uart)){
        fault=1; /* No silent splicing after a dropped chunk. */
        return 0;
    }
    const u8 *data=(const u8*)packet+__builtin_offsetof(rf_packet_att_write_t,value);
    for(u16 i=0;i<n;i++)
        to_uart[(head+count++)%sizeof(to_uart)]=data[i];
    return 0;
}

void bridge_poll(void) {
    u16 route=bridge_route();
    if(!route){
        head=count=block_offset=last_route=0;
        spp_rx_fifo.rptr=spp_rx_fifo.wptr;
        bridge_rx_overflow=0;
        return;
    }
    if(fault || bridge_rx_overflow || (last_route && last_route!=route)){
        fault=1;
        bls_ll_terminateConnection(HCI_ERR_REMOTE_USER_TERM_CONN);
        return;
    }
    last_route=route;
    if(count && isUartTxDone){
        unsigned n=count>sizeof(dma_tx.data) ? sizeof(dma_tx.data) : count;
        dma_tx.len=n;
        for(unsigned i=0;i<n;i++){
            dma_tx.data[i]=to_uart[head];
            head=(head+1)%sizeof(to_uart);
        }
        count-=n;
        isUartTxDone=0;
        uart_send_dma(UART_CONVERT((unsigned char*)&dma_tx));
    }

    /* DMA owns the active slot. The completed slot stays queued while the
     * stack is busy. The default ATT MTU is 23, allowing 20 payload bytes. */
    u8 *p=my_fifo_get(&spp_rx_fifo);
    if(!p) return;
    unsigned n=p[0] | (p[1]<<8);
    if(n>spp_rx_fifo.size-4u || n<=block_offset){
        fault=1;
        return;
    }
    unsigned part=n-block_offset;
    if(part>20) part=20;
    if(blc_gatt_pushHandleValueNotify(BLS_CONN_HANDLE,route,p+4+block_offset,part)!=BLE_SUCCESS)
        return;
    block_offset+=part;
    if(block_offset==n){
        block_offset=0;
        my_fifo_pop(&spp_rx_fifo);
    }
}
