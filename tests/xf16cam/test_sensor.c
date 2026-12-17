/* Exercise the real sensor descriptors and table writer with no hardware. */
#include <assert.h>
#include <string.h>
#include "driver/component/csi_camera/camera.h"
#include "kernel/os/os.h"
#include "xf16cam_sensor.h"

static CSI_T mock_csi;
static unsigned elapsed, writes, reads, scaled;
static uint8_t version, regs[256];
static int fail_reset;
#ifdef XF16CAM_KEMENT
static unsigned pulse, starts, stops;
static int high_only, defaults;
#endif

#undef CSI
#define CSI (&mock_csi)
#define OS_MSleep(ms) (elapsed += (ms))
#include "xf16cam_sensor.c"

#ifdef XF16CAM_KEMENT
static XF16CamConfig config;
const XF16CamConfig *xf16cam_config_get(void) { return &config; }
#endif

void HAL_GPIO_Init(GPIO_Port port, GPIO_Pin pin, const GPIO_InitParam *param)
{
	(void)port; (void)pin; (void)param;
}

void HAL_GPIO_DeInit(GPIO_Port port, GPIO_Pin pin)
{
	(void)port; (void)pin;
}

void HAL_GPIO_WritePin(GPIO_Port port, GPIO_Pin pin, GPIO_PinState state)
{
#ifdef XF16CAM_KEMENT
	assert(port == GPIO_PORT_A && pin == GPIO_PIN_22);
	static const GPIO_PinState sequence[] = {
		GPIO_PIN_HIGH, GPIO_PIN_LOW, GPIO_PIN_LOW, GPIO_PIN_HIGH, GPIO_PIN_LOW
	};
	assert(pulse < 5 && state == sequence[pulse]);
	if (pulse < 2)
		assert(elapsed == 10 * pulse);
	if (pulse == 2) {
		assert(starts == 2 && stops == 1);
		elapsed = 0;
	}
	if (pulse == 3)
		assert(elapsed == 10);
	++pulse;
#else
	(void)port; (void)pin; (void)state;
#endif
}

HAL_Status HAL_I2C_Init(I2C_ID bus, const I2C_InitParam *param)
{
#ifdef XF16CAM_KEMENT
	++starts;
#endif
	assert(bus == I2C0_ID && param->clockFreq == 100000);
	return HAL_OK;
}

HAL_Status HAL_I2C_DeInit(I2C_ID bus)
{
#ifdef XF16CAM_KEMENT
	++stops;
#endif
	assert(bus == I2C0_ID);
	return HAL_OK;
}

int32_t HAL_I2C_SCCB_Master_Receive_IT(I2C_ID bus, uint8_t addr, uint8_t reg, uint8_t *value)
{
	assert(bus == I2C0_ID);
#ifdef XF16CAM_KEMENT
	assert((pulse == 2 || pulse == 4) && elapsed >= 20);
	if (writes && addr == 0x21 && (reg == 0x1e || reg == 0x3a || reg == 0x3d)) {
		assert(writes == 1 && elapsed >= 50);
		if (defaults < 0)
			return 0;
		*value = reg == 0x1e ? defaults : reg == 0x3a ? 0x0c + defaults : 0x88;
		return 1;
	}
	if (pulse == 4)
		assert(addr == 0x21 && (reg == 0x0a || reg == 0x0b));
	if (high_only && pulse == 2)
		return 0;
#endif
	if (addr != 0x21 || (reg != 0x0a && reg != 0x0b))
		return 0;
	if (version == 0)
		return 0;
	*value = reg == 0x0a && version != 0xff ? 0x76 : version;
	reads |= reg == 0x0a ? 1 : 2;
	return 1;
}

int32_t HAL_I2C_SCCB_Master_Transmit_IT(I2C_ID bus, uint8_t addr, uint8_t reg, uint8_t *value)
{
	assert(bus == I2C0_ID);
#ifdef XF16CAM_KEMENT
	if (high_only && pulse == 2) {
		assert(addr != 0x21 || reg != 0x12);
		return 0;
	}
#endif
	if (addr != 0x21 || version == 0x72 || version == 0 || version == 0xff) {
		/* Other probes may select banks, but must not reset an unknown OV. */
		assert(addr != 0x21 || reg != 0x12);
		return 0;
	}
	assert(reads == 3);
	if (!writes) {
		assert(reg == 0x12 && *value == 0x80);
		elapsed = 0;
	} else if (writes == 1 && version == 0x73 && !fail_reset) {
#ifdef XF16CAM_KEMENT
		if (g_ov_profile == XF16CAM_OV_FACTORY_TAG)
			assert(elapsed == 5);
		else
#endif
			assert(elapsed >= 50);
	}
#ifdef XF16CAM_KEMENT
	if (g_ov_profile == XF16CAM_OV_FACTORY_TAG && version == 0x73) {
		const uint8_t *expected = high_only ? xf16cam_factory_high : xf16cam_factory_low;
		assert(2 * writes + 1 < (high_only ? XF16CAM_FACTORY_HIGH_SIZE : XF16CAM_FACTORY_LOW_SIZE));
		assert(reg == expected[2 * writes] && *value == expected[2 * writes + 1]);
	}
#endif
	++writes;
	regs[reg] = *value;
	return !fail_reset;
}

int HAL_CAMERA_IoCtl(CAMERA_IoctrlCmd cmd, uint32_t arg)
{
	if (cmd == CAMERA_SET_JPEG_SCALE)
		scaled = arg;
	return 0;
}

static HAL_Status probe(uint8_t revision)
{
	SENSOR_ConfigParam cfg = {0};
#ifdef XF16CAM_KEMENT
	starts = stops = pulse = elapsed = 0;
	cfg.pwcfg.Pwdn_Pin = GPIO_PIN_22;
#endif
	version = revision;
	reads = writes = scaled = 0;
	memset(regs, 0xff, sizeof(regs));
	return xf16cam_sensor_init(&cfg);
}

int main(void)
{
	assert(probe(0x73) == HAL_OK);
#ifdef XF16CAM_KEMENT
	assert(!strcmp(xf16cam_sensor_name(), "OV 76:73"));
	assert(!strcmp(xf16cam_sensor_ov_profile(), "Standard"));
	assert(writes == XF16CAM_OV7670_TABLE_SIZE / 2 + 2);
	assert(regs[0x56] == 0x39 && regs[0x55] == 0x84 && regs[0x13] == 0xe7);
	uint8_t header[623] = {0}, saved[623];
	const uint8_t dqt[] = {0xff, 0xdb, 0, 67, 1, 14, 14, 14, 19, 17, 19};
	memcpy(header + 89, dqt, sizeof(dqt));
	memset(header + 100, 79, 58);
	memcpy(saved, header, sizeof(saved));
	xf16cam_ov_adjust_jpeg(header, 157);
	assert(!memcmp(header, saved, sizeof(saved)));
	xf16cam_ov_adjust_jpeg(header, sizeof(header));
	assert(!memcmp(header, saved, 94) && !memcmp(header + 158, saved + 158, 465));
	assert(header[94] == 11 && header[157] == 59);
	memcpy(saved, header, sizeof(saved));
	xf16cam_ov_adjust_jpeg(header, sizeof(header));
	assert(!memcmp(header, saved, sizeof(saved)));
	assert(pulse == 2 && regs[0x15] == 0x02);
#else
	assert(!strcmp(xf16cam_sensor_name(), "OV7670"));
	assert(writes == XF16CAM_OV7670_TABLE_SIZE / 2);
	assert(regs[0x15] == 0x00);
#endif
	assert(regs[0x12] == 0 && !(regs[0x3a] & 8) && !(regs[0x3d] & 2));
	assert(regs[0x0c] == 0 && regs[0x3e] == 0);
	assert(xf16cam_sensor_supports_vga());
	assert(!xf16cam_sensor_configure_camera(320, 240) && scaled == 1);
	assert(xf16cam_sensor_width() == 320 && xf16cam_sensor_height() == 240);
	assert(probe(0x73) == HAL_OK);
	assert(!xf16cam_sensor_configure_camera(640, 480) && !scaled);
	assert(xf16cam_sensor_width() == 640 && xf16cam_sensor_height() == 480);
#ifdef XF16CAM_KEMENT
	config.reserved = XF16CAM_OV7675_TAG;
	assert(probe(0x73) == HAL_OK && !strcmp(xf16cam_sensor_ov_profile(), "Tuned"));
	assert(writes == XF16CAM_OV7675_TABLE_SIZE / 2 + 2 && regs[0x56] == 0x39);
	assert(regs[0x12] == 0 && regs[0x15] == 0x02 && regs[0x11] == 0x80);
	assert(regs[0x1e] == 0x07 && regs[0x32] == 0xbf && regs[0x71] == 0x35);
	assert(regs[0x24] == 0x75 && regs[0x25] == 0x63 && regs[0x26] == 0xa5);
	assert(regs[0x3d] == 0xc3 && regs[0x79] == 0x26 && regs[0x95] == 0x12);
	assert(elapsed >= 1000);
	assert(!xf16cam_sensor_configure_camera(320, 240) && scaled == 1);
	assert(probe(0x73) == HAL_OK);
	assert(!xf16cam_sensor_configure_camera(640, 480) && !scaled);
	config.reserved = 0xff;
	assert(probe(0x73) == HAL_OK && !strcmp(xf16cam_sensor_ov_profile(), "Standard"));
	assert(xf16cam_sensor_ov_defaults() == 0x000c88);
	assert(!strcmp(xf16cam_sensor_ov_path(), "PA22 low"));
	uint8_t standard[256];
	memcpy(standard, regs, sizeof(regs));
	assert(standard[0x11] == 0x01);
	standard[0x11] = 0x80;
	defaults = 1;
	config.reserved = XF16CAM_OV_FAST_TAG;
	assert(probe(0x73) == HAL_OK && !memcmp(standard, regs, sizeof(regs)));
	assert(xf16cam_sensor_ov_defaults() == 0x010d88);
	assert(!strcmp(xf16cam_sensor_ov_profile(), "Fast"));
	assert(xf16cam_ov_settings(0xff) == 0);
	config.reserved = XF16CAM_OV_ROTATE | XF16CAM_OV_FAST_TAG;
	standard[0x1e] = 0x37;
	assert(probe(0x73) == HAL_OK && !memcmp(standard, regs, sizeof(regs)));
	config.reserved = XF16CAM_OV_ROTATE;
	assert(probe(0x73) == HAL_OK && regs[0x1e] == 0x37 && regs[0x11] == 1);
	defaults = -1;
	config.reserved = 0;
	high_only = 1;
	assert(probe(0x73) == HAL_OK && pulse == 4);
	assert(xf16cam_sensor_ov_defaults() == -1);
	assert(!strcmp(xf16cam_sensor_ov_path(), "PA22 high"));
	assert(writes == XF16CAM_OV7670_TABLE_SIZE / 2 + 2 && regs[0x15] == 0x02);
	assert(probe(0x91) == HAL_ERROR && pulse == 5 && !writes);
	assert(probe(0) == HAL_ERROR && pulse == 5 && !writes);
	fail_reset = 1;
	assert(probe(0x73) == HAL_ERROR && pulse == 5 && !xf16cam_sensor_available());
	fail_reset = 0;
	config.reserved = XF16CAM_OV7675_TAG | XF16CAM_OV_ROTATE;
	assert(probe(0x73) == HAL_OK && regs[0x1e] == 0x37 && pulse == 4 && !strcmp(xf16cam_sensor_ov_profile(), "Tuned"));
	config.reserved = XF16CAM_OV_FACTORY_TAG | XF16CAM_OV_ROTATE;
	assert(probe(0x73) == HAL_OK && writes == 235 && elapsed == 1005);
	assert(!strcmp(xf16cam_sensor_name(), "OV 76:73"));
	assert(!strcmp(xf16cam_sensor_ov_profile(), "Factory"));
	assert(regs[0x1e] == 7 && regs[0x15] == 2 && regs[0xc7] == 6);
	assert(!xf16cam_sensor_configure_camera(640, 480) && !(CSI->CSI_CFG_REG & CSI_CLK_POL_MASK));
	high_only = 0;
	assert(probe(0x73) == HAL_OK && writes == 168 && elapsed == 1005);
	assert(regs[0x1e] == 0x37 && regs[0x15] == 0x12);
	assert(!xf16cam_sensor_configure_camera(320, 240) && scaled == 1);
	assert(!(CSI->CSI_CFG_REG & CSI_CLK_POL_MASK));
	memcpy(header + 89, dqt, sizeof(dqt));
	xf16cam_ov_adjust_jpeg(header, sizeof(header));
	assert(!memcmp(header + 89, dqt, sizeof(dqt)));
#endif
	assert(probe(0x91) == HAL_OK && !strcmp(xf16cam_sensor_name(), "OV7690"));
#ifdef XF16CAM_KEMENT
	assert(!xf16cam_sensor_ov_path() && !*xf16cam_sensor_ov_profile());
	config.reserved = 0;
#endif
	assert(probe(0x72) == HAL_ERROR && !xf16cam_sensor_available());
	assert(probe(0xff) == HAL_ERROR && !xf16cam_sensor_available() && !writes);
	assert(probe(0) == HAL_ERROR && !xf16cam_sensor_available() && !writes);
	fail_reset = 1;
	assert(probe(0x73) == HAL_ERROR && !xf16cam_sensor_available());
	assert(writes == XF16CAM_SENSOR_WRITE_ATTEMPTS);
	return 0;
}
