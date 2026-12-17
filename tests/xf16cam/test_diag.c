#include <assert.h>
#define XF16CAM_DIAG_TEST
#include "xf16cam_diag.c"

int main(void)
{
	unsigned i;

	begin_record(1);
	assert(!xf16cam_diag_previous());
	for (i = 0; i < DIAG_COUNT; ++i)
		xf16cam_diag_note(i, UINT32_MAX - i);
	begin_record(1);
	assert(xf16cam_diag_previous());
	for (i = 0; i < DIAG_COUNT; ++i) {
		assert(previous[i] == UINT32_MAX - i);
		assert(record.words[i].value == 0);
	}
	xf16cam_diag_note(DIAG_FEED, 2000);
	assert(previous[DIAG_FEED] == UINT32_MAX);
	begin_record(0);
	assert(!xf16cam_diag_previous());
	record.tag ^= 1;
	begin_record(1);
	assert(!xf16cam_diag_previous());
	record.words[DIAG_PC].value ^= 1;
	begin_record(1);
	assert(!xf16cam_diag_previous());
	begin_record(1);
	assert(xf16cam_diag_previous() && previous[DIAG_PC] == 0);
	uint32_t stack[16] = { [13] = 0x401001, [14] = 0x201200 };
	uintptr_t top = (uintptr_t)(stack + 16);
	note_frame(stack, top, 1U << 4);
	note_frame(stack, top, 1U << 12);
	note_frame(stack, top - 1, 0);
	note_frame(0, top, 0);
	note_frame((uint32_t *)((uintptr_t)stack + 1), top + 1, 0);
	assert(record.words[DIAG_PC].value == 0);
	note_frame(stack, top, 0);
	begin_record(1);
	assert(xf16cam_diag_previous());
	assert(previous[DIAG_PC] == stack[14] && previous[DIAG_LR] == stack[13]);
	return 0;
}
