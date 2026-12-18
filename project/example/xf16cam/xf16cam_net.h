#ifndef XF16CAM_NET_H
#define XF16CAM_NET_H

#include "xf16cam_config.h"

#define XF16CAM_AP_SSID  "XF16CAM"
#define XF16CAM_AP_IP    "192.168.4.1"
#define XF16CAM_DHCP_IP  "192.168.4.100"

typedef struct {
	int disconnects;
	int reason;
	uint32_t lost_at_ms;
	uint32_t rejoin_ms;
	int pending;
} XF16CamLinkStats;

#if defined(NO_PTZ) && !defined(XF16CAM_KEMENT)
#define XF16CAM_NET_DIAG 1
typedef struct {
	uint32_t rx, tx, rx_errors, tx_errors, pbuf_fail;
	uint32_t last_rx_ms, last_tx_ms, max_rx_gap_ms, gap_end_ms;
	uint32_t ip_downs;
	int associated, has_ip, ps_mode, ps_result;
} XF16CamNetDiag;

void xf16cam_net_diag(XF16CamNetDiag *out);
#endif

void xf16cam_net_link_stats(XF16CamLinkStats *stats);
int xf16cam_net_start(const XF16CamConfig *config);
XF16CamWifiMode xf16cam_net_mode(void);
const char *xf16cam_net_ip(void);
const char *xf16cam_net_hostname(void);

#endif
