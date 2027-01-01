/* Runs CW FM against a simulated radio and prints its TX events.
 * argv: assets.bin callsign tx_state wpm "t:key,t:key,..." (ms; 19 = released) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../cwfm_app.c"
static uint8_t as[4096]; static size_t asn; static uint64_t us; static const char *call, *script; static int denied;
static config_t saved; static uint8_t initWpm; static int carrier, sq;
static void ev(const char *n, int v){ printf("%llu %s %d\n",(unsigned long long)(us/1000),n,v); }
static uint8_t k(void){ us+=40; if(us>400000000ull){puts("HANG");exit(3);} int key=19; for(const char*p=script;*p;){ char*e; unsigned long t=strtoul(p,&e,10); int v=(int)strtol(e+1,&e,10); if(us/1000>=t) key=v; p=*e?e+1:e; } return (uint8_t)key; }
static void dl(uint32_t m){ us+=m*1000u; }
static uint32_t cy(void){ return (uint32_t)(us*48u+0xFFF00000u); }   /* wraps early */
static uint32_t tk(void){ return (uint32_t)(us/10000u)*10u; }
static void rd(uint16_t o,void*b,uint16_t n){ for(uint16_t i=0;i<n;i++) ((uint8_t*)b)[i]=(size_t)(o+i)<asn?as[o+i]:0xFF; }
static void mute(bool m){ ev("mute",m); } static void car(bool c){ carrier=c; ev("carrier",c); }
static void prep(void){ ev("prepare",0); } static void tone(uint16_t h){ us+=50000; ev("tone",h); } static void end(void){ carrier=0; ev("end",0); }
static uint8_t st(void){ return (uint8_t)denied; }
static void af(uint8_t m){ ev("af",m); } static int la=-1; static void ap(bool o){ if(la!=o) ev("audio",o); la=o; }
static uint16_t rr(uint8_t r){ (void)r; return sq?2:0; }
static uint32_t fq(void){ return 43350000u; }
static void mc(char*b,uint8_t n){ memset(b,0,n); strncpy(b,call,n-1); }
static void cl(uint8_t*b,uint8_t n){ memset(b,0xFF,n); if(initWpm){ config_t c={CFG_MAGIC,initWpm,1,0,7}; memcpy(b,&c,n);} }
static void cs(const uint8_t*b,uint8_t n){ memcpy(&saved,b,n); }
static uint64_t dm(uint32_t a,uint32_t b){ return a/b; }
static int8_t nd(uint8_t key){ return key==11?1:key==12?-1:0; }
static bool ho(const char*n,const void*m,uint8_t l){ (void)m; printf("%llu handoff %s %d\n",(unsigned long long)(us/1000),n,l); return true; }
static void v0(void){} static void pt(const char*s,uint8_t x,uint8_t y,bool a,bool b){(void)x;(void)y;(void)a;(void)b; if(strlen(s)>32){puts("LONG");exit(4);} }
static void pi(const char*s,uint8_t x,uint8_t l,bool a,bool b,uint8_t e){(void)a;(void)b; if(strlen(s)*4+x>130||l>6||e>127){puts("OFFSCREEN");exit(4);} if(l==0) printf("%llu title:%s 0\n",(unsigned long long)(us/1000),s); }
static void df(uint32_t f,uint8_t x,uint8_t l){(void)f;(void)x;(void)l;}
int main(int c,char**v){ (void)c; FILE*f=fopen(v[1],"rb"); asn=fread(as,1,sizeof as,f); fclose(f); call=v[2]; denied=atoi(v[3]); initWpm=(uint8_t)atoi(v[4]); script=v[5]; sq=1;
 static app_api_t a; a.api_size=sizeof a; a.get_key=k;a.delay_ms=(void*)dl;a.cycles_48mhz=cy;a.ticks_ms=tk;a.asset_read=(void*)rd;a.tx_mute=mute;a.tx_carrier=car;a.tx_prepare=prep;a.tx_tone=tone;a.tx_end=end;a.tx_state=st;a.set_af=af;a.audio_path=ap;a.bk_read=rr;a.tx_freq=fq;a.my_call=mc;a.cfg_load=cl;a.cfg_save=cs;a.uidivmod=(void*)dm;a.nav_dir=nd;a.handoff=ho;
 a.display_clear=v0;a.status_clear=v0;a.print_tiny=pt;a.print_inverse=pi;a.draw_battery=v0;a.battery_sample=v0;a.draw_frequency=df;a.blit_status=v0;a.blit_full=v0;a.backlight_on=v0;a.backlight_update=v0;
 app_main(&a); printf("%llu exit %d\ncfg wpm=%d nr=%d spk=%d\n",(unsigned long long)(us/1000),carrier,saved.wpm,saved.nr,saved.spk); return 0; }
