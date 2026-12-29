/* Button, blue LED, power-off and update window for the LT-BT8208B board.
 * Pin roles were read from the original LT807 firmware. */
#ifdef POWER_TEST
#include "power_mock.h"
#else
#include "tl_common.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#endif

#include "at.h"

#ifndef SLEEP
#define SLEEP 1
#endif

#define BUTTON GPIO_PB5 /* pressed = low */
#define LINK GPIO_PB6   /* high while a phone is connected */
#define LED GPIO_PB7    /* blue, on = high */
#define DEBOUNCE_US 20000
#define GOODBYE_US 500000
#define LONG_US 3000000    /* hold: open the update window instead of powering off */
#define WINDOW_S 120

extern volatile u8 isUartTxDone;
static u8 down = 1, armed, stopping; /* the press that woke the kit is not a power-off */
static u32 changed, stop_tick, press_tick;
static u8 window, updating; /* seconds left, update in progress */
static u32 second;

int ota_write(void *packet)
{
	return window || updating ? otaWrite(packet) : 0;
}

void ota_started(void)
{
	updating = 1;
}

void ota_ended(void)
{
	updating = window = 0; /* on success the library then restarts the kit */
	gpio_write(LED, 1);
}

/* The radio forgets its power level while the chip sleeps. */
static void woke(u8 e, u8 *p, int n)
{
	(void)e; (void)p; (void)n;
	rf_set_power_level_index(at_power());
}

void power_init(void)
{
	at_paint_stack();
	gpio_set_func(BUTTON, AS_GPIO);
	gpio_set_output_en(BUTTON, 0);
	gpio_set_input_en(BUTTON, 1);
	gpio_setup_up_down_resistor(BUTTON, PM_PIN_PULLUP_10K);

	gpio_set_func(LINK, AS_GPIO);
	gpio_write(LINK, 0);
	gpio_set_output_en(LINK, 1);

	gpio_set_func(LED, AS_GPIO);
	gpio_write(LED, 1);
	gpio_set_output_en(LED, 1);
	changed = clock_time();

#if SLEEP
	blc_ll_initPowerManagement_module();
	bls_app_registerEventCallback(BLT_EV_FLAG_SUSPEND_EXIT, woke);
	cpu_set_gpio_wakeup(BUTTON, Level_Low, 1);
#endif
}

static void power_off(void)
{
	/* No pull-ups on the UART: they would leak into the radio. */
	gpio_setup_up_down_resistor(UART_TX_PIN, PM_PIN_UP_DOWN_FLOAT);
	gpio_setup_up_down_resistor(UART_RX_PIN, PM_PIN_UP_DOWN_FLOAT);
	cpu_set_gpio_wakeup(BUTTON, Level_Low, 1);
	irq_disable();
	cpu_sleep_wakeup(DEEPSLEEP_MODE, PM_WAKEUP_PAD, 0); /* waking restarts the firmware */
	start_reboot();
}

/* Sleep between advertisements only: once connected, the UART must keep listening to the
 * K1, which sends without warning. Before that, its frames have nowhere to go anyway. */
static void set_sleep(u8 now)
{
	if (!SLEEP || now || down || stopping || window || updating || !isUartTxDone || at_busy() ||
	    blc_ll_getCurrentState() == BLS_LINK_STATE_CONN) {
		bls_pm_setSuspendMask(SUSPEND_DISABLE);
	} else {
		bls_pm_setSuspendMask(SUSPEND_ADV);
		bls_pm_setWakeupSource(PM_WAKEUP_PAD);
	}
}

void power_poll(void)
{
	u8 now = !gpio_read(BUTTON);

	gpio_write(LINK, blc_ll_getCurrentState() == BLS_LINK_STATE_CONN);
	if (now == down) {
		changed = clock_time();
	} else if (clock_time_exceed(changed, DEBOUNCE_US)) {
		down = now;
		if (down) {
			press_tick = clock_time();
		} else if (!armed) {
			armed = 1;
		} else if (!stopping && !updating) {
			stopping = 1;
			window = 0;
			stop_tick = clock_time() | 1;
			gpio_write(LED, 0);
			bls_ll_setAdvEnable(BLC_ADV_DISABLE);
			bls_ll_terminateConnection(HCI_ERR_REMOTE_USER_TERM_CONN);
		}
	}
	if (down && armed && !stopping && !updating && clock_time_exceed(press_tick, LONG_US)) {
		armed = 0; /* releasing this press must not power off */
		window = WINDOW_S;
		second = clock_time();
	}
	if (window && !stopping) {
		if (clock_time_exceed(second, 1000000)) {
			second += 1000000 * SYSTEM_TIMER_TICK_1US;
			window--;
		}
		gpio_write(LED, !window || clock_time_exceed(second, 500000)); /* slow blink */
	}
	/* Sleep only once released, otherwise the button would wake it at once. */
	if (stopping && clock_time_exceed(stop_tick, GOODBYE_US)) {
		stop_tick = clock_time() - GOODBYE_US * 17; /* stay expired across timer wrap */
		if (!down && !now)
			power_off();
	}
	at_poll();
	set_sleep(now);
}
