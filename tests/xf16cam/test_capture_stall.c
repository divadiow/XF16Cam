#include <assert.h>
#include "xf16cam_media.h"

int main(void)
{
	/* Observed board/frame pairs from the RTSP and MJPEG resets. */
	assert(!xf16cam_capture_stalled(7670251U, 7670252U));
	assert(!xf16cam_capture_stalled(1824189U, 1824191U));
	assert(!xf16cam_capture_stalled(UINT32_MAX, 0U));
	assert(!xf16cam_capture_stalled(0U, 0U));
	assert(!xf16cam_capture_stalled(29999U, 0U));
	assert(xf16cam_capture_stalled(30000U, 0U));
	assert(xf16cam_capture_stalled(40001U, 10000U));

	/* A genuine timeout can straddle the tick counter rollover. */
	assert(!xf16cam_capture_stalled(9999U, UINT32_MAX - 19999U));
	assert(xf16cam_capture_stalled(10000U, UINT32_MAX - 19999U));
	return 0;
}
