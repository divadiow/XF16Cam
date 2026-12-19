#ifndef XF16CAM_MEDIA_H
#define XF16CAM_MEDIA_H

#include <stdint.h>

typedef struct {
	uint32_t frames;
	uint32_t largest_jpeg;
	uint32_t capture_errors;
	uint32_t jpeg_capacity;
	_Atomic uint32_t last_frame_ms;
} XF16CamMediaInfo;

#define XF16CAM_MAX_PARALLEL_CLIENTS (3U)
#define XF16CAM_CAPTURE_STALL_MS     (30U * 1000U)

/* A newer frame can appear between clock and timestamp reads. Only
 * differences in the forward half of the 32-bit clock are elapsed time. */
static inline int xf16cam_capture_stalled(uint32_t now, uint32_t last)
{
	uint32_t elapsed = now - last;

	return elapsed >= XF16CAM_CAPTURE_STALL_MS && elapsed <= INT32_MAX;
}

int xf16cam_mjpeg_start(int fd);
int xf16cam_media_client_connected(int fd);
int xf16cam_media_quiesce_for_update(uint32_t timeout_ms);
uint32_t xf16cam_media_active_clients(void);
/* Sessions currently holding the camera (0 while it is powered down). */
uint32_t xf16cam_media_capturing(void);
const XF16CamMediaInfo *xf16cam_media_info(void);

#endif
