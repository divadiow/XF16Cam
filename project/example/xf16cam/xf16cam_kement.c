/* Kement XR872ET bring-up. Keep unverified peripherals disconnected from
 * the application, including maintenance requests made directly by API. */
#ifdef XF16CAM_KEMENT
#include "xf16cam_audio.h"
#include "xf16cam_power.h"
#include "xf16cam_rail.h"
#include "xf16cam_storage.h"

static const XF16CamAudioInfo audio;
static const XF16CamPowerInfo power;
static const XF16CamStorageInfo storage;

/* No evidence for the A9 PA23 rail sequence on this board. */
int xf16cam_rail_init(void) { return 0; }
int xf16cam_rail_acquire(void) { return 0; }
void xf16cam_rail_release(void) {}

int xf16cam_storage_init(void) { return 0; }
int xf16cam_storage_refresh(void) { return -1; }
int xf16cam_storage_format(void) { return -1; }
int xf16cam_storage_unmount(void) { return 0; }
const XF16CamStorageInfo *xf16cam_storage_info(void) { return &storage; }

int xf16cam_power_measure(void) { return -1; }
const XF16CamPowerInfo *xf16cam_power_info(void) { return &power; }

int xf16cam_audio_start(void) { return 0; }
int xf16cam_audio_acquire(void) { return -1; }
void xf16cam_audio_release(void) {}
int xf16cam_audio_http_start(int fd) { (void)fd; return -1; }
int xf16cam_audio_update_ready(void) { return 1; }
const XF16CamAudioInfo *xf16cam_audio_info(void) { return &audio; }
uint32_t xf16cam_audio_cursor(void) { return 0; }
uint32_t xf16cam_audio_stack_min_free(void) { return 0; }
int xf16cam_audio_read(uint32_t *cursor, uint8_t *pcmu, uint32_t *timestamp)
{
	(void)cursor;
	(void)pcmu;
	(void)timestamp;
	return 0;
}
#endif
