#include "xf16cam_diag.h"
#include "xf16cam_version.h"

#ifndef XF16CAM_DIAG_TEST
#include "driver/chip/system_chip.h"
#include "driver/chip/hal_prcm.h"
#endif

/* A separate writer per field. Reject a torn record rather than present
 * a mixture of SRAM debris and diagnostics as a previous boot. */
struct diag_word {
	uint32_t value;
	uint32_t check;
};

static volatile struct {
	uint32_t tag;
	struct diag_word words[DIAG_COUNT];
} record __attribute__((section(".xf16_diag")));
static uint32_t previous[DIAG_COUNT];
static int available;

static uint32_t check(unsigned field, uint32_t value)
{
	return value ^ (0xa97d312bU + field);
}

void xf16cam_diag_note(enum xf16cam_diag_field field, uint32_t value)
{
	record.words[field].value = value;
	record.words[field].check = check(field, value);
}

static void begin_record(int warm)
{
	const char *v = XF16CAM_VERSION;
	uint32_t tag = 0x58460100U + DIAG_COUNT;
	unsigned i;

	while (*v)
		tag = tag * 33U + (unsigned char)*v++;
	available = warm && record.tag == tag;
	record.tag = 0;
	for (i = 0; i < DIAG_COUNT; ++i) {
		previous[i] = record.words[i].value;
		if (record.words[i].check != check(i, previous[i]))
			available = 0;
		xf16cam_diag_note(i, 0);
	}
	record.tag = tag;
}

const uint32_t *xf16cam_diag_previous(void)
{
	return available ? previous : 0;
}

/* The SDK pushes r4-r11 before the 8-word hardware frame. Check
 * MSTKERR and STKERR before touching any stacked registers. */
static void note_frame(const uint32_t *stack, uintptr_t top, uint32_t status)
{
	uintptr_t sp = (uintptr_t)stack;

	if ((status & ((1U << 4) | (1U << 12))) || (sp & 3U) ||
	    sp < 0x200000U || sp > top || top - sp < 16U * sizeof(*stack))
		return;
	xf16cam_diag_note(DIAG_PC, stack[14]);
	xf16cam_diag_note(DIAG_LR, stack[13]);
}

#ifndef XF16CAM_DIAG_TEST
void xf16cam_diag_init(void)
{
	SystemStartupState state = SysGetStartupState();
	begin_record(state == SYS_WATCHDOG_CHIP_RST || state == SYS_WATCHDOG_CPU_RST ||
	             state == SYS_REBOOT || state == SYS_CPU_RST || state == SYS_NVIC_RST);
}

extern int32_t __real_exception_entry(uint32_t *, uint32_t *, uint32_t *);
extern uint32_t _estack;

/* startup.s saves r4-r11 below the Cortex-M frame. Do not dereference
 * an invalid stack or trust the frame after a stacking fault. Keep the
 * ROM handler and its original arguments, even if SRAM does not survive. */
int32_t __wrap_exception_entry(uint32_t *stack, uint32_t *msp, uint32_t *psp)
{
	uint32_t status = SCB->CFSR;

	xf16cam_diag_note(DIAG_EXCEPTION, __get_IPSR());
	xf16cam_diag_note(DIAG_CFSR, status);
	note_frame(stack, (uintptr_t)&_estack, status);
	__DSB();
	return __real_exception_entry(stack, msp, psp);
}
#endif
