/*
 * Copyright (C) 2017 XRADIO TECHNOLOGY CO., LTD. All rights reserved.
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions
 *  are met:
 *    1. Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *    2. Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the
 *       distribution.
 *    3. Neither the name of XRADIO TECHNOLOGY CO., LTD. nor the names of
 *       its contributors may be used to endorse or promote products derived
 *       from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 *  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 *  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 *  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 *  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 *  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 *  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 *  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _PRJ_CONFIG_H_
#define _PRJ_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 * project base config
 */

/* main thread priority */
#define PRJCONF_MAIN_THREAD_PRIO        OS_THREAD_PRIO_APP

/* main thread stack size */
#define PRJCONF_MAIN_THREAD_STACK_SIZE  (4* 1024)
/* sys ctrl enable/disable */
#define PRJCONF_SYS_CTRL_EN             1
/* sys ctrl thread priority */
#define PRJCONF_SYS_CTRL_PRIO           OS_THREAD_PRIO_SYS_CTRL
/* sys ctrl stack size */
#define PRJCONF_SYS_CTRL_STACK_SIZE     (2 * 1024)
/* sys ctrl queue length for receiving message */
#define PRJCONF_SYS_CTRL_QUEUE_LEN      6
/*
 * project hardware feature
 */

/* uart enable/disable */
#define PRJCONF_UART_EN                 1

#ifdef XF16CAM_KEMENT
#ifndef NO_PTZ
#error "Kement requires NO_PTZ"
#endif
#define PRJCONF_INTERNAL_SOUNDCARD_EN   0
#define PRJCONF_MMC_EN                  0
#else
/* XR872 internal codec, used for the board's analogue microphone. */
#define PRJCONF_INTERNAL_SOUNDCARD_EN   1

#define PRJCONF_MMC_EN                  1
#define PRJCONF_MMC_DETECT_MODE         CARD_ALWAYS_PRESENT
#endif
/* console enable/disable */
#define PRJCONF_CONSOLE_EN              1

#define XF16CAM_CONFIG_FLASH             0
#ifdef XF16CAM_KEMENT
/* Leave the final 64 KiB containing factory records untouched. */
#define XF16CAM_CONFIG_ADDR              (4024 * 1024)
#define PRJCONF_SYSINFO_ADDR             (4028 * 1024)
#else
#define XF16CAM_CONFIG_ADDR              (1016 * 1024)
#endif
#define XF16CAM_CONFIG_SIZE              (4 * 1024)
#define PRJCONF_SYSINFO_SAVE_TO_FLASH    1

/* Use the factory-programmed, globally unique WLAN address. */
#define PRJCONF_MAC_ADDR_SOURCE          SYSINFO_MAC_ADDR_EFUSE

/* Enable the SDK platform's Wi-Fi/lwIP startup for this example. */
#define PRJCONF_NET_EN                  1

/* lwIP is built with its DNS client and IGMP on, but the camera uses neither,
 * so xf16cam_lwip_stubs.c links them out of the image. Set one to 1 to link
 * the real lwIP code back in; no SDK change or library rebuild is needed. */
#define XF16CAM_LWIP_DNS_EN             0
#define XF16CAM_LWIP_IGMP_EN            0

#define    PRJCONF_CSI_SDC_EN           1

#ifdef __cplusplus
}
#endif

#endif /* _PRJ_CONFIG_H_ */
