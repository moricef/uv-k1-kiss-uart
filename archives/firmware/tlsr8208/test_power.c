/* gcc -DPOWER_TEST test_power.c -o /tmp/t && /tmp/t */
#include <assert.h>
#include <stdio.h>
#include "power.c"
u32 now_us; int button, led, slept, writes, linked, mask; volatile u8 isUartTxDone = 1;
int at_busy(void) { return 0; }
u8 at_power(void) { return 0; }
void at_poll(void) {}
void at_paint_stack(void) {}
static void run(u32 ms) { while (ms--) { now_us += 1000; power_poll(); } }
static void boot(u32 t) {
	now_us = t; button = 1; slept = writes = 0;
	down = 1; armed = stopping = window = updating = 0;
	power_init(); run(500); button = 0; run(100);
}
static int try_ota(void) { int n = writes; ota_write(0); return writes > n; }
int main(void) {
	/* second start: the 32-bit timer wraps during the scenario */
	u32 starts[] = {0, 0xffffffffu - 2000000u};
	for (int i = 0; i < 2; i++) {
		boot(starts[i]); assert(led && !slept && !try_ota());        /* waking press */
		button = 1; run(200); assert(!slept); button = 0; run(700); assert(slept && !led); /* short press */
		boot(starts[i]); button = 1; run(10); button = 0; run(700); assert(!slept);        /* bounce */
		boot(starts[i]); button = 1; run(3200); assert(try_ota()); button = 0; run(3000);
		assert(!slept && try_ota()); int lo = 0, hi = 0;
		for (int k = 0; k < 2000; k++) { run(1); led ? hi++ : lo++; } assert(lo > 800 && hi > 800);
		run(118000); assert(!try_ota() && led && !slept);             /* window closes */
		boot(starts[i]); button = 1; run(3200); button = 0; run(100); ota_started();
		run(130000); assert(try_ota()); button = 1; run(200); button = 0; run(900); assert(!slept); /* update protected */
		ota_ended(); assert(!try_ota() && led);
		button = 1; run(200); button = 0; run(700); assert(slept);
		boot(starts[i]); button = 1; run(3200); button = 0; run(100);
		button = 1; run(200); button = 0; run(700); assert(slept && !try_ota()); /* off during window */
	}
	boot(0); assert(mask == SUSPEND_ADV);                                 /* sleep only when idle */
	linked = 1; run(10); assert(mask == SUSPEND_DISABLE); linked = 0; run(10); assert(mask == SUSPEND_ADV);
	isUartTxDone = 0; run(1); assert(mask == SUSPEND_DISABLE); isUartTxDone = 1; run(1); assert(mask == SUSPEND_ADV);
	button = 1; run(1); assert(mask == SUSPEND_DISABLE); run(3200); button = 0; run(100);
	assert(mask == SUSPEND_DISABLE); run(121000); assert(mask == SUSPEND_ADV);
	puts("PASS button: wake, short press, bounce, update window, timeout, protection, timer wrap, sleep");
}
