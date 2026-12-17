#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "kernel/os/os.h"
#include "driver/chip/hal_adc.h"
#include "driver/chip/hal_gpio.h"
#include "driver/chip/hal_prcm.h"
#include "driver/chip/hal_wdg.h"

#include "xf16cam_board.h"
#include "xf16cam_diag.h"
#include "xf16cam_config.h"
#include "xf16cam_log.h"
#include "xf16cam_media.h"
#include "xf16cam_storage.h"
#include "xf16cam_sensor.h"
#include "xf16cam_ptz.h"

#ifdef NO_PTZ
#define XF16CAM_LED_PIN              GPIO_PIN_21
#define XF16CAM_MODE_BUTTON_PIN      GPIO_PIN_15
#define XF16CAM_RESET_BUTTON_PIN     GPIO_PIN_20
#define XF16CAM_GPIO_PORT            GPIO_PORT_A
#else
#define XF16CAM_LED_PIN              GPIO_PIN_20
#define XF16CAM_IR_LED_PIN           GPIO_PIN_22
#define XF16CAM_MODE_BUTTON_PIN      #error "PTZ version does not have a mode button"
#define XF16CAM_RESET_BUTTON_PIN     GPIO_PIN_19
#define XF16CAM_GPIO_PORT            GPIO_PORT_B

#endif

#define XF16CAM_BUTTON_POLL_MS       (50)
#define XF16CAM_BUTTON_DEBOUNCE_MS   (100)
#define XF16CAM_RESET_HOLD_MS        (3000)
/* Upstream runs this task on 1 KiB. Ours also drains the console mirror
 * (256-byte chunk), flushes it and unmounts the SD card on the watchdog
 * reboot path, none of which is in the measured high-water mark, so keep
 * the 2 KiB and read the System tab's spare-stack figure before trimming. */
#define XF16CAM_BOARD_STACK_SIZE     (2*1024)
#define XF16CAM_BOARD_WDG_STACK_SIZE (512)
#define XF16CAM_CAPTURE_STALL_MS     (30U * 1000U)
#ifndef NO_PTZ
#define XF16CAM_CDS_CHANNEL           ADC_CHANNEL_5
#define XF16CAM_CDS_SAMPLES           (10U)
#define XF16CAM_CDS_DARK_THRESHOLD    (1500U)
#define XF16CAM_CDS_CHECK_MS          (5000U)
#endif

static OS_Thread_t g_board_thread;
static OS_Thread_t g_board_wdg_thread;
static int g_watchdog_ready;
static volatile int g_board_ready;
static volatile int g_board_sleeping;

/* One ADC, two users: the CDS light check (PTZ, every 5 s) and the battery
 * divider (Measure button). The HAL refuses a second HAL_ADC_Init while the
 * first is live ("ADC state: 3"), which is how the battery measurement
 * broke once the CDS check stopped re-initialising per cycle, and its
 * HAL_ADC_DeInit would have pulled the ADC from under the CDS check. Both
 * go through the lock below instead. */
static OS_Mutex_t g_adc_lock;
static int g_adc_lock_ready;
static int g_adc_ready;

__xip_text
int xf16cam_board_adc_acquire(void)
{
	ADC_InitParam param;

	if (!g_adc_lock_ready || OS_MutexLock(&g_adc_lock, OS_WAIT_FOREVER) != OS_OK)
		return -1;
	if (g_adc_ready)
		return 0;
	memset(&param, 0, sizeof(param));
	param.delay = 10;
	param.freq = 500000;
	param.vref_mode = 1;	/* 2.5 V reference, the factory A9 profile */
	param.mode = ADC_CONTI_CONV;
	if (HAL_ADC_Init(&param) != HAL_OK) {
		OS_MutexUnlock(&g_adc_lock);
		return -1;
	}
	g_adc_ready = 1;
	return 0;
}

__xip_text
void xf16cam_board_adc_release(void)
{
#ifdef NO_PTZ
	/* No permanent user on a fixed camera: give the ADC back so the
	 * board behaves as it did before the battery button shared it. */
	if (g_adc_ready) {
		HAL_ADC_DeInit();
		g_adc_ready = 0;
	}
#endif
	OS_MutexUnlock(&g_adc_lock);
}

#ifdef XF16CAM_KEMENT
int xf16cam_board_mode_button_pressed(void) { return 0; }
int xf16cam_board_reset_button_pressed(void) { return 0; }
#else
static int xf16cam_button_pressed(GPIO_Pin pin)
{
	return HAL_GPIO_ReadPin(XF16CAM_GPIO_PORT, pin) == GPIO_PIN_LOW;
}

#ifdef NO_PTZ
int xf16cam_board_mode_button_pressed(void)
{
	return xf16cam_button_pressed(XF16CAM_MODE_BUTTON_PIN);
}
#endif

int xf16cam_board_reset_button_pressed(void)
{
	return xf16cam_button_pressed(XF16CAM_RESET_BUTTON_PIN);
}
#endif

#ifndef NO_PTZ
__xip_text
static int xf16cam_board_cds_is_dark(void)
{
	uint16_t samples[XF16CAM_CDS_SAMPLES];
	uint32_t sample;
	uint32_t total = 0;
	unsigned int index;

	/* The ADC stays initialised between checks: re-initialising it on
	 * every cycle leaked heap and drained it after a couple of hours. */
	if (xf16cam_board_adc_acquire() != 0)
		return -1;
	for (index = 0; index < XF16CAM_CDS_SAMPLES; ++index) {
		if (HAL_ADC_Conv_Polling(XF16CAM_CDS_CHANNEL, &sample, 100) != HAL_OK) {
			xf16cam_board_adc_release();
			return -1;
		}
		samples[index] = (uint16_t)(sample & 0xfff);
	}
	xf16cam_board_adc_release();
	for (index = 1; index < XF16CAM_CDS_SAMPLES; ++index) {
		uint16_t value = samples[index];
		unsigned int sorted = index;

		while (sorted > 0 && samples[sorted - 1] > value) {
			samples[sorted] = samples[sorted - 1];
			--sorted;
		}
		samples[sorted] = value;
	}
	for (index = 1; index < XF16CAM_CDS_SAMPLES - 1; ++index)
		total += samples[index];
	return total / (XF16CAM_CDS_SAMPLES - 2U) > XF16CAM_CDS_DARK_THRESHOLD;
}
#endif

static void xf16cam_board_reboot(void)
{
	if (xf16cam_update_begin() != 0) {
		printf("xf16cam reboot deferred: firmware update is active\n");
		return;
	}
	if (xf16cam_storage_unmount() != 0)
		printf("xf16cam board: SD eject failed before reboot\n");
	OS_MSleep(250);
	xf16cam_log_flush();	/* the reason printed above must leave the board */
	HAL_PRCM_SetCPUABootFlag(PRCM_CPUA_BOOT_FROM_COLD_RESET);
	HAL_WDG_Reboot();
}

static void xf16cam_board_task(void *arg)
{
#ifndef XF16CAM_KEMENT
	unsigned int mode_held_ms = 0;
	unsigned int reset_held_ms = 0;
	unsigned int blink_ms = 0;
#ifndef NO_PTZ
	unsigned int cds_elapsed_ms = 0;
#endif
	int mode_handled = 0;
	int reset_handled = 0;
	int led = 0;
#endif

	(void)arg;
	while (1) {
#ifndef XF16CAM_KEMENT
		#ifdef NO_PTZ
		int mode_pressed = xf16cam_board_mode_button_pressed();
		#else
		if(g_ptz_ready && g_last_ptz_time != 0 &&
			OS_TicksToMSecs(OS_GetTicks()) - g_last_ptz_time > PTZ_IDLE_TIMEOUT_MS) {
			g_last_ptz_time = 0;
			xf16cam_ptz_power_down();
		}
		int mode_pressed = 0;
		#endif
		int reset_pressed = xf16cam_board_reset_button_pressed();
#endif

		xf16cam_diag_note(DIAG_BOARD, OS_TicksToMSecs(OS_GetTicks()));
		xf16cam_log_poll();	/* one UDP datagram of console output, if any */

		// if (OS_TicksToMSecs(OS_GetTicks()) > 2U * 60U * 60U * 1000U) {
		// 	printf("xf16cam board: rebooting after 6 hours uptime\n");
		// 	xf16cam_board_reboot();
		// }

		// Fallback recovery if capture stalls before the 2-hour mark.
		// Only sessions that hold the camera count: last_frame_ms is
		// re-stamped when the camera is acquired, so a client that is
		// connected but not yet playing cannot trip this.
		if (xf16cam_media_capturing() > 0) {
			uint32_t now = OS_TicksToMSecs(OS_GetTicks());
			uint32_t last = xf16cam_media_info()->last_frame_ms;

			if (last == 0)
				last = now;
			if (now - last >= XF16CAM_CAPTURE_STALL_MS) {
				printf("xf16cam board: no camera frames for %lus with clients connected; rebooting\n",
				       (unsigned long)((now - last) / 1000U));
				xf16cam_board_reboot();
			}
		}

#ifndef XF16CAM_KEMENT
		if (g_board_sleeping) {
			if (led) {
				led = 0;
				HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, GPIO_PIN_LOW);
			}
			OS_MSleep(XF16CAM_BUTTON_POLL_MS);
			continue;
		}
		if (!g_board_ready) {
			blink_ms += XF16CAM_BUTTON_POLL_MS;
			if (blink_ms >= 250) {
				blink_ms = 0;
				led = !led;
				HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN,
				                  led ? GPIO_PIN_HIGH : GPIO_PIN_LOW);
			}
		}

		if (!g_board_ready) {
			mode_held_ms = 0;
			reset_held_ms = 0;
			OS_MSleep(XF16CAM_BUTTON_POLL_MS);
			continue;
		}
		#ifndef NO_PTZ
		if (led) {
			led = 0;
			// PTZ version: LED is luming LED, so turn it off when ready
			HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, GPIO_PIN_LOW);
		}
		cds_elapsed_ms += XF16CAM_BUTTON_POLL_MS;
		if (cds_elapsed_ms >= XF16CAM_CDS_CHECK_MS) {
			int dark = xf16cam_board_cds_is_dark();
			cds_elapsed_ms = 0;
			if (dark >= 0 && dark != xf16cam_board_get_ir_led_on())
				xf16cam_board_set_ir_led(dark);
		}
		#else
		if (!led) {
			led = 1;
			// non-PTZ version: LED is status LED, so turn it on when ready
			HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, GPIO_PIN_HIGH);
		}
		#endif

		if (mode_pressed) {
			mode_held_ms += XF16CAM_BUTTON_POLL_MS;
		} else {
			if (!mode_handled && mode_held_ms >= XF16CAM_BUTTON_DEBOUNCE_MS) {
				XF16CamMediaMode next = xf16cam_config_get()->media_mode == XF16CAM_MEDIA_WEB ?
				                          XF16CAM_MEDIA_RTSP : XF16CAM_MEDIA_WEB;
				printf("xf16cam PA15: switching media mode to %s\n",
				       next == XF16CAM_MEDIA_WEB ? "WEB" : "RTSP");
				if (xf16cam_config_save_media(next) == 0)
					xf16cam_board_reboot();
			}
			mode_held_ms = 0;
			mode_handled = 0;
		}

		if (reset_pressed) {
			reset_held_ms += XF16CAM_BUTTON_POLL_MS;
			if (!reset_handled && reset_held_ms >= XF16CAM_RESET_HOLD_MS) {
				reset_handled = 1;
				printf("xf16cam PA20: restoring setup AP\n");
				if (xf16cam_config_save_ap() == 0)
					xf16cam_board_reboot();
			}
		} else {
			reset_held_ms = 0;
			reset_handled = 0;
		}

#endif
		OS_MSleep(XF16CAM_BUTTON_POLL_MS);
	}
}


// Pass the port prefix and numeric pin as adjacent printf arguments.
#define GPIO_PORT_TEXT(port) \
	(((port) == GPIO_PORT_A) ? "PA" : \
	 ((port) == GPIO_PORT_B) ? "PB" : "P?")
#define GPIO_TXT(port, pin) GPIO_PORT_TEXT(port), (unsigned int)(pin)

int xf16cam_board_init(void)
{
#ifndef XF16CAM_KEMENT
	if (!g_adc_lock_ready && OS_MutexCreate(&g_adc_lock) == OS_OK)
		g_adc_lock_ready = 1;
	GPIO_InitParam input = {
		.mode = GPIOx_Pn_F0_INPUT,
		.driving = GPIO_DRIVING_LEVEL_1,
		.pull = GPIO_PULL_UP,
	};
	GPIO_InitParam output = {
		.mode = GPIOx_Pn_F1_OUTPUT,
		.driving = GPIO_DRIVING_LEVEL_1,
		.pull = GPIO_PULL_NONE,
	};

	#ifdef NO_PTZ
	HAL_GPIO_Init(XF16CAM_GPIO_PORT, XF16CAM_MODE_BUTTON_PIN, &input);
	#else
	xf16cam_ptz_init();
	HAL_GPIO_Init(GPIO_PORT_A, XF16CAM_IR_LED_PIN, &output);
	HAL_GPIO_WritePin(GPIO_PORT_A, XF16CAM_IR_LED_PIN, GPIO_PIN_LOW);
	#endif
	HAL_GPIO_Init(XF16CAM_GPIO_PORT, XF16CAM_RESET_BUTTON_PIN, &input);
	HAL_GPIO_Init(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, &output);
	HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, GPIO_PIN_LOW);
	printf("xf16cam board: PA15 mode=%s PA20 reset=%s %s%u status LED\n",
		#ifdef NO_PTZ
	       xf16cam_board_mode_button_pressed() ? "pressed" : "released",
		#else
	       "N/A",
		#endif
		xf16cam_board_reset_button_pressed() ? "pressed" : "released",
		GPIO_TXT(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN)
	);

#else
	printf("xf16cam Kement: I2C0 PA19/20, sensor control PA22, video only\n");
#endif
	if (OS_ThreadCreate(&g_board_thread, "xf16cam-board", xf16cam_board_task,
	                    NULL, OS_THREAD_PRIO_APP, XF16CAM_BOARD_STACK_SIZE) != OS_OK) {
		printf("xf16cam board thread create failed\n");
		return -1;
	}

	if (xf16cam_board_init_hardware_watchdog() != 0)
		return -1;
	if (OS_ThreadCreate(&g_board_wdg_thread, "xf16cam-wdg", xf16cam_board_wdg_task,
		 				NULL, OS_PRIORITY_IDLE, XF16CAM_BOARD_WDG_STACK_SIZE) != OS_OK) {
		HAL_WDG_Stop();
		printf("xf16cam board watchdog thread create failed\n");
		return -1;
	}
	g_watchdog_ready = 1;

	return 0;
}

void xf16cam_board_set_ready(void)
{
	g_board_ready = 1;
}

void xf16cam_board_prepare_sleep(void)
{
	g_board_sleeping = 1;
	g_board_ready = 0;
#ifndef XF16CAM_KEMENT
	HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN, GPIO_PIN_LOW);
#endif
	#ifndef NO_PTZ
	if (g_ptz_ready) {
		xf16cam_ptz_power_down();
	}
	#endif
}

__xip_text
void xf16cam_board_set_led(int on)
{
#ifdef XF16CAM_KEMENT
	(void)on;
#else
	HAL_GPIO_WritePin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN,
	                  on ? GPIO_PIN_HIGH : GPIO_PIN_LOW);
#endif
}

int xf16cam_board_get_led_on(void)
{
#ifdef XF16CAM_KEMENT
	return 0;
#else
	return HAL_GPIO_ReadPin(XF16CAM_GPIO_PORT, XF16CAM_LED_PIN) == GPIO_PIN_HIGH;
#endif
}

//IR LED control functions for PTZ version
__xip_text
void xf16cam_board_set_ir_led(int on)
{
	#ifdef XF16CAM_IR_LED_PIN
	HAL_GPIO_WritePin(GPIO_PORT_A, XF16CAM_IR_LED_PIN,
	                  on ? GPIO_PIN_HIGH : GPIO_PIN_LOW);
	xf16cam_sensor_switch_cam_sensor_mode(on);
	#endif
}

__xip_text
int xf16cam_board_get_ir_led_on(void)
{
	#ifdef XF16CAM_IR_LED_PIN
	return HAL_GPIO_ReadPin(GPIO_PORT_A, XF16CAM_IR_LED_PIN) == GPIO_PIN_HIGH;
	#else
	return 0;
	#endif
}

__xip_text
uint32_t xf16cam_board_stack_min_free(void)
{
	return OS_ThreadGetStackMinFreeSize(&g_board_thread);
}

int xf16cam_board_init_hardware_watchdog(void)
{
	WDG_InitParam param = { 0 };

	param.hw.event = WDG_EVT_RESET;
	param.hw.timeout = WDG_TIMEOUT_5SEC;
	param.hw.resetCycle = WDG_DEFAULT_RESET_CYCLE;

	if (HAL_WDG_Init(&param) != HAL_OK)
		return -1;
	HAL_WDG_Start();
	return 0;
}

void xf16cam_board_resume_watchdog(void)
{
	if (g_watchdog_ready)
		HAL_WDG_Start();
}

void xf16cam_board_wdg_task(void *pvParameters)
{
    (void)pvParameters;

    while (1) {
        HAL_WDG_Feed();
        xf16cam_diag_note(DIAG_FEED, OS_TicksToMSecs(OS_GetTicks()));
        xf16cam_diag_note(DIAG_CLIENTS, xf16cam_media_active_clients());
        OS_MSleep(2000);
    }
}

/* The ROM owns the FreeRTOS overflow hook. Keep GCC's separate failure
 * path small and avoid dumping arbitrary stack contents on the console. */
void __attribute__((noreturn)) __stack_chk_fail(void)
{
	xf16cam_diag_note(DIAG_CANARY, 1);
	HAL_WDG_Reboot();
	for (;;)
		__NOP();
}

uintptr_t __stack_chk_guard = 0xDEADC0DE;
