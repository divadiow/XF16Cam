#ifndef XF16CAM_DIAG_H
#define XF16CAM_DIAG_H

#include <stdint.h>

enum xf16cam_diag_field {
	DIAG_FEED, DIAG_BOARD, DIAG_CAPTURE, DIAG_FRAME, DIAG_CLIENTS,
	DIAG_CANARY, DIAG_EXCEPTION, DIAG_PC, DIAG_LR, DIAG_CFSR, DIAG_COUNT
};

void xf16cam_diag_init(void);
void xf16cam_diag_note(enum xf16cam_diag_field field, uint32_t value);
const uint32_t *xf16cam_diag_previous(void);

#endif
