/* Run the packaged ARM code on QEMU's Cortex-M0. Only SysTick is needed
 * from the emulated board. The PY32 ADC yields silence, all I/O is mocked. */
#include "../../app_overlay.h"

__asm__(".pushsection .vectors,\"a\"\n.word 0x20004000, reset\n.popsection\n"
        ".pushsection .rodata\n.balign 4\n.global blob\nblob:\n"
        ".incbin \"KISSTNC.app\"\n.popsection");
extern const struct { app_header_t header; uint8_t code[]; } blob;

static void semihost(unsigned op, const void *arg){
    register unsigned r0 asm("r0") = op;
    register const void *r1 asm("r1") = arg;
    asm volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
}
#define CHECK(c) do { if(!(c)){ semihost(4, "FAIL " #c "\n"); semihost(24,(void *)0x20023); } } while(0)
static bool equal(const char *a, const char *b){
    while(*a && *a == *b){ a++; b++; }
    return *a == *b;
}
static void nop(void){}
static void flag(bool b){ (void)b; }
static void af(uint8_t v){ (void)v; }
static void delay(uint32_t v){ (void)v; }
static uint32_t freq(void){ return 14480000; }
static void call(char *s, uint8_t n){ (void)n; s[0]=0; }

static uint16_t assets(uint16_t off, void *b, uint16_t n){
    CHECK(off + n <= blob.header.asset_size);
    for(unsigned i=0; i<n; i++) ((uint8_t *)b)[i]=blob.code[blob.header.code_size+off+i];
    return n;
}

/* Each row is a new invocation after releasing the previous port. */
static const struct {
    uint8_t port, keys[5];
    const char *first_status;
    uint8_t status;
    unsigned baud;
} runs[] = {
    {APP_SERIAL_USB,   {APP_KEY_INVALID, APP_KEY_1, APP_KEY_2, APP_KEY_3, APP_KEY_4}, "USB", APP_SERIAL_OK | APP_SERIAL_HOST, 0},
    {APP_SERIAL_KPLUG, {APP_KEY_2, APP_KEY_5}, "RX UART", APP_SERIAL_OK, 38400},
    {APP_SERIAL_KPLUG, {APP_KEY_2, APP_KEY_3, APP_KEY_4}, "RX UART", APP_SERIAL_OK, 9600},
    {APP_SERIAL_USB,   {APP_KEY_INVALID, APP_KEY_4}, "USB", APP_SERIAL_OK | APP_SERIAL_HOST, 0},
    {APP_SERIAL_KPLUG, {APP_KEY_INVALID, APP_KEY_5}, "K-PLUG", APP_SERIAL_OK, 9600},
    {APP_SERIAL_KPLUG, {APP_KEY_INVALID, APP_KEY_4}, "K-PLUG", APP_SERIAL_OK, 38400},
    {APP_SERIAL_USB,   {APP_KEY_INVALID, APP_KEY_4}, "NO USB", APP_SERIAL_OK, 0},
    {APP_SERIAL_KPLUG, {APP_KEY_INVALID, APP_KEY_4}, "NO UART", 0, 38400},
    {APP_SERIAL_USB,   {APP_KEY_INVALID, APP_KEY_EXIT}, "USB", APP_SERIAL_OK | APP_SERIAL_HOST, 0},
};
static unsigned run, step, writes, reads;
static bool claimed, staged, displayed, speed_shown;
static void text(const char *s, uint8_t x, uint8_t y, uint8_t z){
    (void)x; (void)y;
    if(z==1){
        CHECK(equal(s,runs[run].baud==9600 ? "5 Baud 9600" : "5 Baud 38400"));
        speed_shown=true;
    }
}
static uint8_t cfg[3], msg;
static void load(uint8_t *p, uint8_t n){
    CHECK(n==3);
    p[0]=cfg[0]; p[1]=cfg[1]; p[2]=cfg[2];
}
static void save(const uint8_t *p, uint8_t n){
    CHECK(n==3);
    cfg[0]=p[0]; cfg[1]=p[1]; cfg[2]=p[2];
}
static bool restart(const char *name, const void *p, uint8_t n){
    CHECK(equal(name,blob.header.name) && n==1);
    msg=*(const uint8_t *)p;
    staged=true;
    return true;
}
static int16_t message(void *p, uint8_t n, char *from){
    (void)from;
    if(!staged) return -1;
    CHECK(n==1);
    *(uint8_t *)p=msg;
    staged=false;
    return 1;
}
static uint8_t key(void){
    CHECK(step<5);
    return runs[run].keys[step++];
}
static void caption(const char *s, uint8_t x, uint8_t y, bool sb, bool f, uint8_t e){
    (void)y; (void)sb; (void)f; (void)e;
    if(x==40 && !displayed){
        CHECK(equal(s,runs[run].first_status));
        displayed=true;
    }
}
static uint8_t ctl(uint8_t port, uint32_t baud){
    CHECK(port==runs[run].port && baud==runs[run].baud);
    claimed=true;
    return runs[run].status;
}
static uint16_t input(uint8_t port, void *b, uint16_t n){
    (void)b; (void)n;
    CHECK(claimed && port==runs[run].port);
    reads++;
    return 0;
}
static bool output(uint8_t port, const void *b, uint16_t n){
    const uint8_t *p=b;
    CHECK(claimed && port==runs[run].port);
    CHECK(n==39 && p[0]==0xc0 && p[1]==0 && p[n-1]==0xc0);
    writes++;
    return true;
}
static const app_api_t api={
    .display_clear=nop, .status_clear=nop, .blit_full=nop, .blit_status=nop,
    .print_normal=text, .print_inverse=caption, .rx_freq=freq, .my_call=call,
    .draw_battery=nop, .battery_sample=nop, .backlight_on=nop, .backlight_update=nop,
    .get_key=key, .delay_ms=delay, .audio_path=flag, .set_af=af,
    .cfg_load=load, .cfg_save=save, .handoff=restart, .handoff_read=message,
    .asset_read=assets, .serial_ctl=ctl, .serial_read=input, .serial_write=output
};

void reset(void){
    volatile uint32_t *syst=(volatile uint32_t *)0xe000e010;
    syst[1]=479999; syst[2]=0; syst[0]=5;
    cfg[0]=0; cfg[1]=cfg[2]=0xff; /* v1.1 config */
    unsigned count=sizeof runs/sizeof runs[0];
    for(run=0; run<count; run++){
        step=writes=reads=0;
        claimed=displayed=speed_shown=false;
        uint8_t *ram=(uint8_t *)blob.header.link_vma;
        for(unsigned i=0; i<APP_OVERLAY_MAX; i++) ram[i]=i<blob.header.code_size ? blob.code[i] : 0;
        ((app_entry_t)(blob.header.link_vma+blob.header.entry_off+1))(&api);
        CHECK(displayed && reads && writes==(run<3));
        CHECK(speed_shown==(runs[run].port==APP_SERIAL_KPLUG));
        CHECK(cfg[0]==1 && staged==(run+1<count));
    }
    semihost(4,"PASS ARM overlay: USB / K-plug, 9600/38400, keys 2/4/5, speaker and RX-only\n");
    semihost(24,(void *)0x20026);
}
