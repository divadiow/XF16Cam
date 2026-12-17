#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "driver/chip/hal_gpio.h"
#include "driver/chip/hal_i2c.h"
#include "driver/component/csi_camera/camera.h"
#include "kernel/os/os.h"

#include "xf16cam_sensor.h"
#ifdef XF16CAM_KEMENT
#include "xf16cam_config.h"
#endif
#include "xf16cam_sensor_tables.h"

static volatile int g_sensor_night_mode;

#define XF16CAM_SENSOR_SETTLE_MS (100)
#define XF16CAM_SENSOR_WRITE_ATTEMPTS (4)
#define XF16CAM_SENSOR_ID_COUNT (2)

typedef struct {
	uint8_t reg;
	uint8_t value;
} XF16CamSensorId;

typedef struct {
	uint8_t input_seq;
	uint8_t vref_pol;
	uint8_t href_pol;
	uint8_t clk_pol;
	uint8_t sync_type;
} XF16CamCsiProfile;

/* Match camera.c unless a sensor descriptor explicitly says otherwise. */
#define XF16CAM_CSI_PROFILE(_seq, _vref, _href, _pclk, _sync) { \
	.input_seq = (_seq),                                      \
	.vref_pol = (_vref),                                      \
	.href_pol = (_href),                                      \
	.clk_pol = (_pclk),                                       \
	.sync_type = (_sync),                                     \
}

#define XF16CAM_CSI_DEFAULT \
	XF16CAM_CSI_PROFILE(CSI_IN_SEQ_YUYV, CSI_POL_POSITIVE, \
	                     CSI_POL_POSITIVE, CSI_POL_NEGATIVE, \
	                     CSI_SYNC_SEPARARE)

typedef struct {
	const char *name;
	const uint8_t *probe_table;
	const uint8_t *table;
	const uint8_t *post_table;
	uint16_t probe_table_size;
	uint16_t table_size;
	uint16_t post_table_size;
	uint16_t init_settle_ms;
	uint16_t input_width;
	uint16_t input_height;
	uint16_t output_width;
	uint16_t output_height;
	uint8_t address;
	uint8_t bank_register;
	uint8_t bank_value;
	XF16CamSensorId id[XF16CAM_SENSOR_ID_COUNT];
	uint8_t id_count;
	XF16CamCsiProfile csi;
	uint8_t vga_selectable;
	uint8_t power_cycle;
	uint8_t delay_register[2];
	uint8_t delay_value[2];
	uint8_t delay_ms[2];
} XF16CamSensor;

/* Every sensor shares one compact probe and register-table backend. */
__xip_rodata static const XF16CamSensor g_sensors[] = {
	{
		.name = "OV7690",
		.address = 0x21,
		.bank_register = 0xff,
		.bank_value = 0xff,
		.id = { { 0x0a, 0x76 }, { 0x0b, 0x91 } },
		.id_count = 2,
		.table = xf16cam_ov7690_table,
		.table_size = XF16CAM_OV7690_TABLE_SIZE,
		.init_settle_ms = 500,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	/* Both OV parts share address and PID. Read VER before any reset. */
	{
#ifdef XF16CAM_KEMENT
		.name = "OV 76:73",
#else
		.name = "OV7670",
#endif
		.address = 0x21,
		.bank_register = 0xff,
		.bank_value = 0xff,
		.id = { { 0x0a, 0x76 }, { 0x0b, 0x73 } },
		.id_count = 2,
		.table = xf16cam_ov7670_table,
		.table_size = XF16CAM_OV7670_TABLE_SIZE,
		.delay_register = { 0x12 },
		.delay_value = { 0x80 },
		.delay_ms = { 50 },
		.init_settle_ms = 750,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_PROFILE(CSI_IN_SEQ_YUYV, CSI_POL_POSITIVE,
		                             CSI_POL_POSITIVE, CSI_POL_POSITIVE,
		                             CSI_SYNC_SEPARARE),
	},
	{
		.name = "GC0328",
		.table = (const uint8_t *)gc0328c_init_reg_tbl,
		.post_table = (const uint8_t *)gc0328c_post_init_reg_tbl,
		.table_size = XF16CAM_GC0328_TABLE_SIZE,
		.post_table_size = XF16CAM_GC0328_POST_TABLE_SIZE,
		.init_settle_ms = 2000,
		.address = 0x21,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0xf0, 0x9d } },
		.id_count = 1,
		.power_cycle = 1,
		.delay_register = { 0xfe, 0xfc },
		.delay_value = { 0x80, 0x16 },
		.delay_ms = { 10, 1 },
		.input_width = 320,
		.input_height = 240,
		.output_width = 320,
		.output_height = 240,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "GC0308",
		.address = 0x21,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0x00, 0x9b } },
		.id_count = 1,
		.table = xf16cam_gc0308_table,
		.table_size = XF16CAM_GC0308_TABLE_SIZE,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "GC0309",
		.address = 0x21,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0x00, 0xa0 } },
		.id_count = 1,
		.table = xf16cam_gc0309_table,
		.table_size = XF16CAM_GC0309_TABLE_SIZE,
		.init_settle_ms = 1000,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.power_cycle = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "GC0311",
		.address = 0x33,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0xf0, 0xbb } },
		.id_count = 1,
		.table = xf16cam_gc0311_table,
		.table_size = XF16CAM_GC0311_TABLE_SIZE,
		.post_table = xf16cam_gc0311_vga_table,
		.post_table_size = XF16CAM_GC0311_VGA_TABLE_SIZE,
		.init_settle_ms = 1000,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.power_cycle = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "GC0329",
		.address = 0x31,
		.probe_table = xf16cam_gc0329_table,
		.probe_table_size = XF16CAM_GC0329_PROBE_TABLE_SIZE,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0x00, 0xc0 } },
		.id_count = 1,
		.table = xf16cam_gc0329_table,
		.table_size = XF16CAM_GC0329_TABLE_SIZE,
		.post_table = xf16cam_gc0329_vga_table,
		.post_table_size = XF16CAM_GC0329_VGA_TABLE_SIZE,
		.init_settle_ms = 500,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "HI704",
		.address = 0x30,
		.bank_register = 0x03,
		.bank_value = 0x00,
		.id = { { 0x04, 0x96 } },
		.id_count = 1,
		.csi = XF16CAM_CSI_PROFILE(CSI_IN_SEQ_YUYV, CSI_POL_POSITIVE,
		                             CSI_POL_POSITIVE, CSI_POL_POSITIVE,
		                             CSI_SYNC_SEPARARE),
		.table = xf16cam_hi704_table,
		.table_size = XF16CAM_HI704_TABLE_SIZE,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
	},
	{
		.name = "GC0310",
		.address = 0x21,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0xf0, 0xa3 }, { 0xf1, 0x10 } },
		.id_count = 2,
		.table = xf16cam_gc0310_gc0312_table,
		.table_size = XF16CAM_GC0310_TABLE_SIZE,
		.init_settle_ms = 500,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "GC0312",
		.address = 0x21,
		.bank_register = 0xfe,
		.bank_value = 0x00,
		.id = { { 0xf0, 0xb3 }, { 0xf1, 0x10 } },
		.id_count = 2,
		.table = xf16cam_gc0310_gc0312_table,
		.table_size = XF16CAM_GC0312_TABLE_SIZE,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "SP0A19",
		.address = 0x21,
		.bank_register = 0xfd,
		.bank_value = 0x00,
		.id = { { 0x02, 0xa6 } },
		.id_count = 1,
		.table = xf16cam_sp0a19_table,
		.table_size = XF16CAM_SP0A19_TABLE_SIZE,
		.init_settle_ms = 1000,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.power_cycle = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "SP0A20",
		.address = 0x21,
		.bank_register = 0xfd,
		.bank_value = 0x00,
		.id = { { 0x02, 0x2b } },
		.id_count = 1,
		.table = xf16cam_sp0a20_table,
		.table_size = XF16CAM_SP0A20_TABLE_SIZE,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "SP0A39",
		.address = 0x21,
		.bank_register = 0xfd,
		.bank_value = 0x00,
		.id = { { 0x00, 0x0a }, { 0x01, 0x39 } },
		.id_count = 2,
		.table = xf16cam_sp0a39_table,
		.table_size = XF16CAM_SP0A39_TABLE_SIZE,
		.init_settle_ms = 500,
		.input_width = 640,
		.input_height = 480,
		.output_width = 320,
		.output_height = 240,
		.vga_selectable = 1,
		.csi = XF16CAM_CSI_DEFAULT,
	},
	{
		.name = "SP0828",
		.address = 0x18,
		.bank_register = 0xfd,
		.bank_value = 0x00,
		.id = { { 0x02, 0x0c } },
		.id_count = 1,
		.table = xf16cam_sp0828_table,
		.table_size = XF16CAM_SP0828_TABLE_SIZE,
		.input_width = 240,
		.input_height = 320,
		.output_width = 240,
		.output_height = 320,
		.csi = XF16CAM_CSI_DEFAULT,
	},
};

static const XF16CamSensor *g_selected;
#ifdef XF16CAM_KEMENT
/* OV7670 and OV7675 both report 76:73. Latch the requested tuning only
 * after that match. It must never override OV7690 or a failed probe. */
static uint8_t g_ov_profile;
static int g_ov_rotate;
static int g_ov_high;
static int g_ov_defaults = -1;

__xip_text
const char *xf16cam_sensor_ov_path(void)
{
	if (!g_selected || g_selected->table != xf16cam_ov7670_table)
		return NULL;
	return g_ov_high ? "PA22 high" : "PA22 low";
}

__xip_text
const char *xf16cam_sensor_ov_profile(void)
{
	if (!xf16cam_sensor_ov_path())
		return "";
	switch (g_ov_profile) {
	case XF16CAM_OV_FACTORY_TAG: return "Factory";
	case XF16CAM_OV_FAST_TAG: return "Fast";
	case XF16CAM_OV7675_TAG: return "Tuned";
	default: return "Standard";
	}
}

/* The XR872 reuses its JPEG header. Scale only the decoder's chroma
 * quantisers to soften colour casts without another frame buffer. Match
 * the SDK's quality-60 DQT prefix so reusing a frame cannot compound it.
 * Leave other header layouts, qualities and sensors untouched. */
__xip_text
void xf16cam_ov_adjust_jpeg(uint8_t *header, uint32_t size)
{
	static const uint8_t prefix[] = { 0xff, 0xdb, 0, 67, 1, 14, 14, 14, 19, 17, 19 };
	/* SOI + APP0 + luminance DQT, then five bytes before chroma values. */
	const unsigned int offset = 2 + 18 + 69;
	uint8_t *q;

	if (g_ov_profile == XF16CAM_OV_FACTORY_TAG || !header ||
	    size < offset + 5 + 64 || !xf16cam_sensor_ov_path() ||
	    memcmp(header + offset, prefix, sizeof(prefix)) != 0)
		return;
	q = header + offset + 5;
	for (unsigned int i = 0; i < 64; ++i)
		q[i] = (3U * q[i] + 2U) / 4U;
}

__xip_text
int xf16cam_sensor_ov_defaults(void)
{
	return g_ov_defaults;
}

/* Both T15 and T18 report 01/0D. Keep these as diagnostics only. */
__xip_text
static void xf16cam_ov_read_defaults(I2C_ID bus)
{
	uint8_t mvfp = 0, tslb = 0, com13 = 0;

	g_ov_defaults = -1;
	if (HAL_I2C_SCCB_Master_Receive_IT(bus, 0x21, 0x1e, &mvfp) != 1 ||
	    HAL_I2C_SCCB_Master_Receive_IT(bus, 0x21, 0x3a, &tslb) != 1 ||
	    HAL_I2C_SCCB_Master_Receive_IT(bus, 0x21, 0x3d, &com13) != 1)
		return;
	g_ov_defaults = (mvfp << 16) | (tslb << 8) | com13;
	printf("xf16cam camera: PA22 %s reset 1e/3a/3d=%02x/%02x/%02x\n",
	       g_ov_high ? "high" : "low", mvfp, tslb, com13);
}

__xip_text
static void xf16cam_log_id_pair(I2C_ID bus, uint8_t address, uint8_t first)
{
	uint8_t hi = 0, lo = 0;
	int a = HAL_I2C_SCCB_Master_Receive_IT(bus, address, first, &hi);
	int b = HAL_I2C_SCCB_Master_Receive_IT(bus, address, first + 1, &lo);

	printf("xf16cam camera: SCCB addr=0x%02x regs=%02x/%02x data=%02x/%02x read_ok=%d/%d\n",
	       address, first, first + 1, hi, lo, a == 1, b == 1);
}
#endif
static uint16_t g_output_width;
static uint16_t g_output_height;

__xip_text
static uint8_t xf16cam_sensor_clock_edge(void)
{
#ifdef XF16CAM_KEMENT
	/* Factory 0xfcaea sets CSI parameter byte 7 to zero (0xc4cc). */
	if (g_ov_profile == XF16CAM_OV_FACTORY_TAG)
		return CSI_POL_NEGATIVE;
#endif
	return g_selected->csi.clk_pol;
}

__xip_text
void xf16cam_sensor_prepare_capture(void)
{
	const uint32_t mask = CSI_INPUT_SEQ_MASK | CSI_VREF_POL_MASK |
	                      CSI_HREF_POL_MASK | CSI_CLK_POL_MASK |
	                      CSI_SYNC_TYPE_MASK;
	uint32_t desired;

	if (!g_selected)
		return;
	desired = ((uint32_t)g_selected->csi.input_seq << CSI_INPUT_SEQ_SHIFT) |
	          ((uint32_t)g_selected->csi.vref_pol << CSI_VREF_POL_SHIFT) |
	          ((uint32_t)g_selected->csi.href_pol << CSI_HREF_POL_SHIFT) |
	          ((uint32_t)xf16cam_sensor_clock_edge() << CSI_CLK_POL_SHIFT) |
	          ((uint32_t)g_selected->csi.sync_type << CSI_SYNC_TYPE_SHIFT);
	if ((CSI->CSI_CFG_REG & mask) != desired)
		HAL_MODIFY_REG(CSI->CSI_CFG_REG, mask, desired);
}

#ifdef XF16CAM_KEMENT
/* Kement factory selector 0xcd4d8 ends low. Its OV retry at 0xcd488
 * reverses the pulse after restarting I2C. */
__xip_text __attribute__((noinline))
static void xf16cam_kement_pulse(GPIO_PinState active)
{
	GPIO_InitParam param = { GPIOx_Pn_F1_OUTPUT, GPIO_DRIVING_LEVEL_1, GPIO_PULL_NONE };

	HAL_GPIO_Init(GPIO_PORT_A, GPIO_PIN_22, &param);
	HAL_GPIO_WritePin(GPIO_PORT_A, GPIO_PIN_22,
	                  active == GPIO_PIN_HIGH ? GPIO_PIN_LOW : GPIO_PIN_HIGH);
	OS_MSleep(10);
	HAL_GPIO_WritePin(GPIO_PORT_A, GPIO_PIN_22, active);
	OS_MSleep(10);
}
#else
__xip_text
static void xf16cam_sensor_control(const SENSOR_ConfigParam *cfg, GPIO_PinState state)
{
	GPIO_InitParam param;

	param.driving = GPIO_DRIVING_LEVEL_1;
	param.mode = GPIOx_Pn_F1_OUTPUT;
	param.pull = GPIO_PULL_NONE;
	HAL_GPIO_Init(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin, &param);
	HAL_GPIO_WritePin(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin, state);
	OS_MSleep(XF16CAM_SENSOR_SETTLE_MS);
}
#endif

__xip_text
static HAL_Status xf16cam_sccb_init(I2C_ID bus)
{
	I2C_InitParam param;
	HAL_Status status;

	param.addrMode = I2C_ADDR_MODE_7BIT;
	param.clockFreq = 100000;
	status = HAL_I2C_Init(bus, &param);
	if (status != HAL_OK)
		printf("xf16cam camera: SCCB init failed (%ld)\n", (long)status);
	return status;
}

__xip_text
static void xf16cam_sensor_power_cycle(const SENSOR_ConfigParam *cfg)
{
#ifdef XF16CAM_KEMENT
	(void)cfg;
	xf16cam_kement_pulse(GPIO_PIN_LOW);
#else
	HAL_GPIO_WritePin(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin, GPIO_PIN_LOW);
	OS_MSleep(10);
	HAL_GPIO_WritePin(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin, GPIO_PIN_HIGH);
	OS_MSleep(10);
#endif
}

static HAL_Status xf16cam_sensor_write_table(I2C_ID bus,
					     const XF16CamSensor *sensor,
					     const uint8_t *table,
					     uint16_t size,
					     int report_error);

__xip_text
static int xf16cam_sensor_probe(I2C_ID bus, const XF16CamSensor *sensor,
				uint8_t *chip_id)
{
	uint8_t value = sensor->bank_value;
	unsigned int index;

	if (sensor->probe_table && sensor->probe_table_size &&
	    xf16cam_sensor_write_table(bus, sensor, sensor->probe_table,
	                               sensor->probe_table_size, 0) != HAL_OK)
		return 0;
	/* Factory descriptors use FF/FF for sensors without a bank selector. */
	if ((sensor->bank_register != 0xff || sensor->bank_value != 0xff) &&
	    HAL_I2C_SCCB_Master_Transmit_IT(bus, sensor->address,
	                                    sensor->bank_register, &value) != 1)
		return 0;
	if (sensor->id_count == 0 || sensor->id_count > XF16CAM_SENSOR_ID_COUNT)
		return 0;
	for (index = 0; index < sensor->id_count; ++index) {
		const XF16CamSensorId *id = &sensor->id[index];

		value = 0;
		if (HAL_I2C_SCCB_Master_Receive_IT(bus, sensor->address,
		                                 id->reg, &value) != 1)
			return 0;
		if (index == 0)
			*chip_id = value;
		if (value != id->value)
			return 0;
	}
	return 1;
}

__xip_text
static HAL_Status xf16cam_sensor_write_table(I2C_ID bus,
					     const XF16CamSensor *sensor,
					     const uint8_t *table,
					     uint16_t size,
					     int report_error)
{
	uint16_t offset;

	for (offset = 0; offset + 1 < size; offset += 2) {
		uint8_t reg = table[offset];
		uint8_t value = table[offset + 1];
		int attempt;
		int delay;

#ifdef XF16CAM_KEMENT
		if (sensor->table == xf16cam_ov7670_table && reg == 0x1e && g_ov_rotate)
			value ^= 0x30; /* MVFP mirror + vertical flip, before JPEG encoding. */
		if (table == xf16cam_ov7670_table && reg == 0x11 &&
		    g_ov_profile == XF16CAM_OV_FAST_TAG)
			value = 0x80; /* Bypass CLKRC divider, keep standard sync and colour. */
#endif
		if (reg == 0xff && value == 0xff)
			return HAL_OK;
		if (reg == 0xff && (value == 0xfe || value == 0xfd)) {
			OS_MSleep(value == 0xfe ? 100 : 1000);
			continue;
		}
		for (attempt = 0; attempt < XF16CAM_SENSOR_WRITE_ATTEMPTS; ++attempt) {
			uint8_t data = value;
			if (HAL_I2C_SCCB_Master_Transmit_IT(bus, sensor->address,
			                                  reg, &data) == 1)
				break;
			OS_MSleep(2);
		}
		if (attempt == XF16CAM_SENSOR_WRITE_ATTEMPTS) {
			if (report_error)
				printf("xf16cam camera: %s table write failed at %u\n",
				       sensor->name, (unsigned int)(offset / 2));
			return HAL_ERROR;
		}
#ifdef XF16CAM_KEMENT
		if (table == xf16cam_factory_low || table == xf16cam_factory_high) {
			if (!offset)
				OS_MSleep(5);
			continue;
		}
#endif
		for (delay = 0; delay < 2; ++delay) {
			if (sensor->delay_ms[delay] &&
			    reg == sensor->delay_register[delay] &&
			    value == sensor->delay_value[delay])
				OS_MSleep(sensor->delay_ms[delay]);
		}
#ifdef XF16CAM_KEMENT
		if (offset == 0 && sensor->table == xf16cam_ov7670_table &&
		    reg == 0x12 && value == 0x80)
			xf16cam_ov_read_defaults(bus);
#endif
		if (offset == 0)
			OS_MSleep(1);
	}
	return HAL_OK;
}

__xip_text
static HAL_Status xf16cam_sensor_load_table(SENSOR_ConfigParam *cfg)
{
	I2C_ID bus = (I2C_ID)cfg->i2c_id;
	uint8_t chip_id;

	if (!g_selected || !g_selected->table || !g_selected->table_size)
		return HAL_ERROR;
	if (g_selected->power_cycle)
		xf16cam_sensor_power_cycle(cfg);
	if (xf16cam_sccb_init(bus) != HAL_OK)
		return HAL_ERROR;
	if (g_selected->power_cycle &&
	    !xf16cam_sensor_probe(bus, g_selected, &chip_id)) {
		printf("xf16cam camera: %s did not return after power cycle\n",
		       g_selected->name);
		HAL_I2C_DeInit(bus);
		return HAL_ERROR;
	}
	const uint8_t *table = g_selected->table;
	uint16_t size = g_selected->table_size;
	uint16_t settle_ms = g_selected->init_settle_ms;
#ifdef XF16CAM_KEMENT
	if (g_ov_profile == XF16CAM_OV_FACTORY_TAG) {
		table = g_ov_high ? xf16cam_factory_high : xf16cam_factory_low;
		size = g_ov_high ? XF16CAM_FACTORY_HIGH_SIZE : XF16CAM_FACTORY_LOW_SIZE;
		settle_ms = 1000;
		g_ov_defaults = -1;
	} else if (g_ov_profile == XF16CAM_OV7675_TAG) {
		table = xf16cam_ov7675_table;
		size = XF16CAM_OV7675_TABLE_SIZE;
		settle_ms = 1000;
	}
#endif
	if (xf16cam_sensor_write_table(bus, g_selected, table, size, 1) != HAL_OK ||
	    (g_selected->post_table &&
	     xf16cam_sensor_write_table(bus, g_selected, g_selected->post_table,
	                                 g_selected->post_table_size, 1) != HAL_OK)) {
		HAL_I2C_DeInit(bus);
		return HAL_ERROR;
	}
#ifdef XF16CAM_KEMENT
	if (g_selected->table == xf16cam_ov7670_table && g_ov_profile != XF16CAM_OV_FACTORY_TAG) {
		/* Compress highlights slightly while retaining automatic exposure. */
		static const uint8_t tone[] = { 0x56, 0x39, 0x55, 0x84 };
		if (xf16cam_sensor_write_table(bus, g_selected, tone, sizeof(tone), 1) != HAL_OK) {
			HAL_I2C_DeInit(bus);
			return HAL_ERROR;
		}
	}
#endif
	if (settle_ms)
		OS_MSleep(settle_ms);

	printf("xf16cam camera: %s init complete\n", xf16cam_sensor_name());
	return HAL_OK;
}

__xip_text
HAL_Status xf16cam_sensor_init(SENSOR_ConfigParam *cfg)
{
#ifdef XF16CAM_KEMENT
	const unsigned int phases = 2;
#else
	static const GPIO_PinState control_states[] = { GPIO_PIN_HIGH, GPIO_PIN_LOW };
	const unsigned int phases = sizeof(control_states) / sizeof(control_states[0]);
#endif
	I2C_ID bus;
	uint8_t chip_id = 0;
	unsigned int phase;
	unsigned int index;

	if (!cfg)
		return HAL_ERROR;
	bus = (I2C_ID)cfg->i2c_id;
	g_selected = NULL;
	g_output_width = 0;
	g_output_height = 0;

	for (phase = 0; phase < phases; ++phase) {
#ifdef XF16CAM_KEMENT
		if (!phase)
			xf16cam_kement_pulse(GPIO_PIN_LOW);
#else
		xf16cam_sensor_control(cfg, control_states[phase]);
#endif
		if (xf16cam_sccb_init(bus) != HAL_OK)
			return HAL_ERROR;
#ifdef XF16CAM_KEMENT
		if (phase) {
			printf("xf16cam camera: retry OV with PA22 high\n");
			xf16cam_kement_pulse(GPIO_PIN_HIGH);
			xf16cam_log_id_pair(bus, 0x21, 0x0a);
		}
#endif
		for (index = 0; index < sizeof(g_sensors) / sizeof(g_sensors[0]); ++index) {
#ifdef XF16CAM_KEMENT
			if (phase && g_sensors[index].table != xf16cam_ov7670_table)
				continue;
#endif
			if (xf16cam_sensor_probe(bus, &g_sensors[index], &chip_id)) {
				HAL_Status status;

				g_selected = &g_sensors[index];
#ifdef XF16CAM_KEMENT
				uint8_t saved = g_selected->table == xf16cam_ov7670_table ?
				                xf16cam_ov_settings(xf16cam_config_get()->reserved) : 0;
				g_ov_high = phase;
				g_ov_profile = saved & ~XF16CAM_OV_ROTATE;
				g_ov_rotate = g_ov_profile != XF16CAM_OV_FACTORY_TAG && (saved & XF16CAM_OV_ROTATE);
#endif
				g_output_width = g_selected->output_width;
				g_output_height = g_selected->output_height;
				HAL_I2C_DeInit(bus);
#ifdef XF16CAM_KEMENT
				if (g_selected->table == xf16cam_ov7670_table)
					printf("xf16cam camera: OV ID 76:73, %s, %s profile\n",
					       xf16cam_sensor_ov_path(), xf16cam_sensor_ov_profile());
				else
#endif
					printf("xf16cam camera: %s detected (id=0x%02x)\n",
					       g_selected->name, chip_id);
				status = xf16cam_sensor_load_table(cfg);
				if (status != HAL_OK) {
#ifdef XF16CAM_KEMENT
					if (phase)
						HAL_GPIO_WritePin(GPIO_PORT_A, GPIO_PIN_22, GPIO_PIN_LOW);
#endif
					g_selected = NULL;
				}
				return status;
			}
		}
#ifdef XF16CAM_KEMENT
		if (phase) {
			HAL_GPIO_WritePin(GPIO_PORT_A, GPIO_PIN_22, GPIO_PIN_LOW);
		} else {
			xf16cam_log_id_pair(bus, 0x21, 0x0a);
			xf16cam_log_id_pair(bus, 0x21, 0xf0);
			xf16cam_log_id_pair(bus, 0x52, 0x00);
		}
#endif
		HAL_I2C_DeInit(bus);
	}

#ifdef XF16CAM_KEMENT
	printf("xf16cam camera: no supported sensor; see SCCB read results above\n");
#else
	printf("xf16cam camera: no supported sensor (last id=0x%02x)\n", chip_id);
#endif
	return HAL_ERROR;
}

__xip_text
void xf16cam_sensor_deinit(SENSOR_ConfigParam *cfg)
{
	if (cfg) {
		HAL_GPIO_WritePin(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin,
		                  GPIO_PIN_HIGH);
		OS_MSleep(3);
		HAL_GPIO_DeInit(cfg->pwcfg.Pwdn_Port, cfg->pwcfg.Pwdn_Pin);
		HAL_I2C_DeInit((I2C_ID)cfg->i2c_id);
	}
	/* Keep the last detected identity while the rail is idle so management can
	 * describe the sensor. The next init always probes again before capture. */
}

__xip_text
int xf16cam_sensor_configure_camera(uint16_t configured_width,
				    uint16_t configured_height)
{
	SENSOR_PixelSize input;
	int scale;

	if (!g_selected)
		return -1;
	g_output_width = g_selected->output_width;
	g_output_height = g_selected->output_height;
	if (g_selected->vga_selectable && configured_width == 640 &&
	    configured_height == 480) {
		g_output_width = g_selected->input_width;
		g_output_height = g_selected->input_height;
	}
	if (g_selected->input_width != configured_width ||
	    g_selected->input_height != configured_height ||
	    g_output_width != configured_width ||
	    g_output_height != configured_height) {
		input.width = g_selected->input_width;
		input.height = g_selected->input_height;
		if (HAL_CAMERA_IoCtl(CAMERA_SET_PIXEL_SIZE, (uint32_t)&input) != 0 ||
		    HAL_CAMERA_IoCtl(CAMERA_SET_JPEG_MODE, JPEG_MOD_ONLINE) != 0)
			return -1;

		scale = g_selected->input_width != g_output_width ||
		        g_selected->input_height != g_output_height;
		if (scale) {
			if (g_selected->input_width != g_output_width * 2 ||
			    g_selected->input_height != g_output_height * 2 ||
			    HAL_CAMERA_IoCtl(CAMERA_SET_JPEG_SCALE, 1) != 0)
				return -1;
		}
	}

#ifdef XF16CAM_KEMENT
	if (g_ov_profile == XF16CAM_OV_FACTORY_TAG) {
		CAMERA_QltyCfg quality = { .sync = 1, .value = 36 };
		if (HAL_CAMERA_IoCtl(CAMERA_SET_JPEG_QUALITY, (uint32_t)&quality) != 0)
			return -1;
	}
#endif
	/* Sensor byte order and sync signals differ. Apply this after geometry
	 * ioctls, which reconfigure CSI with the SDK defaults. */
	xf16cam_sensor_prepare_capture();
	printf("xf16cam camera: %s output=%ux%u CSI seq=%u vref=%u href=%u pclk=%u sync=%u\n",
	       xf16cam_sensor_name(),
	       (unsigned int)g_output_width, (unsigned int)g_output_height,
	       (unsigned int)g_selected->csi.input_seq,
	       (unsigned int)g_selected->csi.vref_pol,
	       (unsigned int)g_selected->csi.href_pol,
	       (unsigned int)xf16cam_sensor_clock_edge(),
	       (unsigned int)g_selected->csi.sync_type);

        if (g_sensor_night_mode) {
          xf16cam_sensor_switch_cam_sensor_mode(1);
        }
        return 0;
}

static const uint8_t sp0a39_night_mode[] = {
    0xFD, 0x01,   // select page 1
    0x47, 0x20,   // enable night/monochrome mode
    0xFD, 0x00,   // return to page 0
};

static const uint8_t sp0a39_day_mode[] = {
    0xFD, 0x01,   // select page 1
    0x47, 0x00,   // restore daytime/colour mode
    0xFD, 0x00,   // return to page 0
};

__xip_text
void xf16cam_sensor_switch_cam_sensor_mode(int night_mode)
{
	I2C_ID bus = I2C0_ID;
	const uint8_t *sequence;
	uint16_t length;
	uint16_t offset;
	int status = 1;

	if (!g_selected)
		return;
	if (!g_selected->name || strcmp(g_selected->name, "SP0A39") != 0)
		return;

	g_sensor_night_mode = night_mode;

	/* The sensor load path leaves I2C0 initialized for capture, so reuse the
	 * open bus here instead of re-initializing it. */
	sequence = night_mode ? sp0a39_night_mode : sp0a39_day_mode;
	length = night_mode ? sizeof(sp0a39_night_mode) : sizeof(sp0a39_day_mode);
	for (offset = 0; offset + 1 < length && status == 1; offset += 2) {
		uint8_t reg = sequence[offset];
		uint8_t value = sequence[offset + 1];

		status = HAL_I2C_SCCB_Master_Transmit_IT(bus, g_selected->address,
		                                        reg, &value);
	}
	if (status != 1)
		printf("xf16cam camera: SP0A39 mode switch failed\n");
}

const char *xf16cam_sensor_name(void)
{
	return g_selected ? g_selected->name : "Not detected";
}

int xf16cam_sensor_available(void)
{
	return g_selected != NULL;
}

uint16_t xf16cam_sensor_width(void)
{
	return g_selected ? g_output_width : 0;
}

uint16_t xf16cam_sensor_height(void)
{
	return g_selected ? g_output_height : 0;
}

int xf16cam_sensor_supports_vga(void)
{
	return g_selected && g_selected->vga_selectable;
}
