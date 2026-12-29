/* Host substitutes for the SDK calls used by power.c. One tick is 1 us. */
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
enum { GPIO_PB5, GPIO_PB6, GPIO_PB7, UART_TX_PIN, UART_RX_PIN };
enum { AS_GPIO, PM_PIN_PULLUP_10K, PM_PIN_UP_DOWN_FLOAT, Level_Low, DEEPSLEEP_MODE, PM_WAKEUP_PAD,
       BLS_LINK_STATE_CONN, BLC_ADV_DISABLE, SUSPEND_DISABLE = 100, SUSPEND_ADV, HCI_ERR_REMOTE_USER_TERM_CONN };
#define SYSTEM_TIMER_TICK_1US 1
extern u32 now_us;
extern int button, led, slept, writes, linked, mask;
static inline u32 clock_time(void) { return now_us; }
static inline int clock_time_exceed(u32 ref, u32 us) { return (u32)(now_us - ref) > us; }
static inline int gpio_read(int p) { (void)p; return !button; }
static inline void gpio_write(int p, int v) { if (p == GPIO_PB7) led = v; }
#define gpio_set_func(...)
#define gpio_set_output_en(...)
#define gpio_set_input_en(...)
#define gpio_setup_up_down_resistor(...)
#define cpu_set_gpio_wakeup(...)
#define irq_disable()
#define start_reboot()
#define bls_ll_setAdvEnable(...)
#define bls_ll_terminateConnection(...)
#define blc_ll_getCurrentState() (linked ? BLS_LINK_STATE_CONN : -1)
#define blc_ll_initPowerManagement_module()
#define bls_pm_setWakeupSource(...)
#define bls_pm_setSuspendMask(m) (mask = (m))
static inline void cpu_sleep_wakeup(int a, int b, int c) { (void)a; (void)b; (void)c; slept++; }
static inline int otaWrite(void *p) { (void)p; writes++; return 0; }
#define rf_set_power_level_index(x) ((void)(x))
#define bls_app_registerEventCallback(e, f) ((void)(f))
