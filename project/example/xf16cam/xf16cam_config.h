#ifndef XF16CAM_CONFIG_H
#define XF16CAM_CONFIG_H

#include <stdint.h>

#define XF16CAM_SSID_MAX_LEN  (32)
#define XF16CAM_PSK_MAX_LEN   (63)

typedef enum {
	XF16CAM_WIFI_AP = 1,
	XF16CAM_WIFI_STA = 2,
} XF16CamWifiMode;

typedef enum {
	XF16CAM_MEDIA_RTSP = 1,
	XF16CAM_MEDIA_WEB = 2,
} XF16CamMediaMode;

typedef enum {
	XF16CAM_RESOLUTION_QVGA = 0,
	XF16CAM_RESOLUTION_VGA = 1,
} XF16CamResolution;

typedef struct {
	uint32_t magic;
	uint16_t schema;
	uint16_t length;
	uint8_t wifi_mode;
	uint8_t media_mode;
	uint8_t resolution;
	uint8_t reserved;
	char ssid[XF16CAM_SSID_MAX_LEN + 1];
	char psk[XF16CAM_PSK_MAX_LEN + 1];
	uint32_t checksum;
} XF16CamConfig;

int xf16cam_config_init(void);
const XF16CamConfig *xf16cam_config_get(void);
int xf16cam_config_save_sta(const char *ssid, const char *psk);
int xf16cam_config_save_ap(void);
int xf16cam_config_save_media(XF16CamMediaMode mode);
int xf16cam_config_save_resolution(XF16CamResolution resolution);
#ifdef XF16CAM_KEMENT
/* Schema 2 byte 11. Zero and unknown tags retain standard timing. */
#define XF16CAM_OV_FAST_TAG 0x46
#define XF16CAM_OV7675_TAG 0x75
#define XF16CAM_OV_FACTORY_TAG 0x5a
#define XF16CAM_OV_ROTATE 0x80
static inline uint8_t xf16cam_ov_settings(uint8_t saved)
{
	uint8_t tag = saved & ~XF16CAM_OV_ROTATE;
	return tag == 0 || tag == XF16CAM_OV_FAST_TAG || tag == XF16CAM_OV7675_TAG ||
	       tag == XF16CAM_OV_FACTORY_TAG ? saved : 0;
}
int xf16cam_config_select_ov_profile(uint8_t tag, int rotation);
#endif
int xf16cam_update_begin(void);
void xf16cam_update_end(void);
int xf16cam_update_active(void);

#endif
