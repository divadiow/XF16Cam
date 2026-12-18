#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "compiler.h"
#include "kernel/os/os.h"
#include "common/framework/net_ctrl.h"
#include "common/framework/sysinfo.h"
#include "lwip/inet.h"
#include "lwip/netifapi.h"
#include "net/ethernetif/ethernetif.h"
#include "net/udhcp/usr_dhcpd.h"
#include "net/wlan/wlan.h"

#include "xf16cam_media.h"
#include "xf16cam_net.h"
#include "xf16cam_xip.h"

#define XF16CAM_STA_TIMEOUT_MS  (20000U)

#ifdef XF16CAM_NET_DIAG
#include "lwip/tcpip.h"

/* RX comes from the Ethernet receive task. Count successful submissions
 * to lwIP, not radio frames. TX counts handoffs to the WLAN driver. */
static XF16CamNetDiag g_diag = { .associated = -1, .ps_mode = -1 };

extern err_t __real_tcpip_input(struct pbuf *p, struct netif *nif);
extern int __real_wlan_linkoutput(struct netif *nif, struct mbuf *m);
extern struct pbuf *__real_pbuf_alloc(pbuf_layer layer, u16_t length, pbuf_type type);
extern int __real_wlan_set_ps_mode(struct netif *nif, int mode);

__xip_text
err_t __wrap_tcpip_input(struct pbuf *p, struct netif *nif)
{
	err_t err = __real_tcpip_input(p, nif);
	if (err != ERR_OK) {
		++g_diag.rx_errors;
	} else {
		uint32_t now = OS_TicksToMSecs(OS_GetTicks());
		uint32_t gap = now - g_diag.last_rx_ms;
		if (g_diag.rx && gap > g_diag.max_rx_gap_ms) {
			g_diag.max_rx_gap_ms = gap;
			g_diag.gap_end_ms = now;
		}
		g_diag.last_rx_ms = now;
		++g_diag.rx;
	}
	return err;
}

__xip_text
int __wrap_wlan_linkoutput(struct netif *nif, struct mbuf *m)
{
	int ret = __real_wlan_linkoutput(nif, m);
	if (ret)
		++g_diag.tx_errors;
	else {
		++g_diag.tx;
		g_diag.last_tx_ms = OS_TicksToMSecs(OS_GetTicks());
	}
	return ret;
}

__xip_text
struct pbuf *__wrap_pbuf_alloc(pbuf_layer layer, u16_t length, pbuf_type type)
{
	struct pbuf *p = __real_pbuf_alloc(layer, length, type);
	if (!p)
		__atomic_fetch_add(&g_diag.pbuf_fail, 1, __ATOMIC_RELAXED);
	return p;
}

__xip_text
int __wrap_wlan_set_ps_mode(struct netif *nif, int mode)
{
	int ret = __real_wlan_set_ps_mode(nif, mode);
	g_diag.ps_mode = mode;
	g_diag.ps_result = ret;
	return ret;
}

__xip_text
void xf16cam_net_diag(XF16CamNetDiag *out)
{
	OS_ThreadSuspendScheduler();
	*out = g_diag;
	out->has_ip = g_wlan_netif && NETIF_IS_AVAILABLE(g_wlan_netif);
	OS_ThreadResumeScheduler();
}
#endif

static XF16CamWifiMode g_active_mode = XF16CAM_WIFI_AP;
/* "XF16CAM-" plus six hex digits and the terminator. ethernetif copies this
 * into its own 32-byte buffer, so it can never be truncated on the way. */
static char g_hostname[16];

/* One writer on the system event task. Count only transitions from an
 * established association, excluding failed joins and duplicate notices. */
static XF16CamLinkStats g_link = { .disconnects = -1, .reason = -1 };

__xip_text
static void xf16cam_net_event(uint32_t event, uint32_t data, void *arg)
{
	static int associated;
	XF16CamLinkStats next = g_link;
	wlan_ext_stats_code_get_t codes = {0};
	uint32_t now = OS_TicksToMSecs(OS_GetTicks());
	(void)data;
	(void)arg;

	switch (EVENT_SUBTYPE(event)) {
#ifdef XF16CAM_NET_DIAG
	case NET_CTRL_MSG_NETWORK_DOWN:
		++g_diag.ip_downs;
		return;
#endif
	case NET_CTRL_MSG_WLAN_CONNECTED:
#ifdef XF16CAM_NET_DIAG
		g_diag.associated = 1;
#endif
		associated = 1;
		if (next.disconnects < 0)
			next.disconnects = 0;
		if (next.pending) {
			next.rejoin_ms = now - next.lost_at_ms;
			next.pending = 0;
		}
		break;
	case NET_CTRL_MSG_WLAN_DISCONNECTED:
		if (!associated)
			return;
		associated = 0;
#ifdef XF16CAM_NET_DIAG
		g_diag.associated = 0;
#endif
		if (next.disconnects < INT_MAX)
			++next.disconnects;
		next.pending = 1;
		next.lost_at_ms = now;
		next.reason = -1;
		if (g_wlan_netif &&
		    wlan_ext_request(g_wlan_netif, WLAN_EXT_CMD_GET_STATS_CODE,
		                     (uint32_t)&codes) == 0 && codes.reason_code)
			next.reason = codes.reason_code;
		break;
	default:
		return;
	}

	/* Publish one complete event. Never suspend around a driver call. */
	OS_ThreadSuspendScheduler();
	g_link = next;
	OS_ThreadResumeScheduler();
}

__xip_text
void xf16cam_net_link_stats(XF16CamLinkStats *stats)
{
	OS_ThreadSuspendScheduler();
	*stats = g_link;
	OS_ThreadResumeScheduler();
}

/*
 * Derive the DHCP hostname from the Wi-Fi MAC. That address is factory
 * programmed in eFuse (PRJCONF_MAC_ADDR_SOURCE), so the name is unique per
 * board, identical across reboots, and untouched by OTA or a full reflash --
 * one firmware image still gives every camera its own name, with no
 * provisioning step. lwIP sends it as DHCP option 12 while requesting the STA
 * lease; routers that publish DHCP names will then resolve it. In AP mode the
 * camera is the DHCP server, so the name is unused there.
 */
__xip_text
static void xf16cam_net_init_hostname(void)
{
	const struct sysinfo *info = sysinfo_get();

	if (info == NULL)
		return;
	XF16CAM_XIP_FORMAT(g_hostname, sizeof(g_hostname), "XF16CAM-%02X%02X%02X",
	                   info->mac_addr[3], info->mac_addr[4], info->mac_addr[5]);
	ethernetif_set_hostname(g_hostname);
}

__xip_text
static int xf16cam_net_wait(uint32_t timeout_ms)
{
	uint32_t elapsed = 0;

	while (!(g_wlan_netif && NETIF_IS_AVAILABLE(g_wlan_netif))) {
		if (elapsed >= timeout_ms)
			return -1;
		OS_MSleep(100);
		elapsed += 100;
	}
	return 0;
}

__xip_text
static int xf16cam_net_start_ap(void)
{
	ip_addr_t ip;
	ip_addr_t netmask;
	ip_addr_t gateway;
	struct dhcp_server_info dhcp = { 0 };

	printf("xf16cam Wi-Fi: starting open AP ssid=%s ip=%s\n",
	       XF16CAM_AP_SSID, XF16CAM_AP_IP);
	if (net_switch_mode(WLAN_MODE_HOSTAP) != 0) {
		printf("xf16cam Wi-Fi: AP mode switch failed\n");
		return -1;
	}
	/* A freshly created interface can already be disabled. Configuration and
	 * enable failures are authoritative; disable is intentionally best-effort. */
	(void)wlan_ap_disable();
	if (wlan_ap_set((uint8_t *)XF16CAM_AP_SSID, strlen(XF16CAM_AP_SSID),
	                NULL) != 0 ||
	    wlan_ap_enable() != 0) {
		printf("xf16cam Wi-Fi: AP configuration failed\n");
		return -1;
	}
	if (xf16cam_net_wait(5000) != 0)
		return -1;

	inet_aton(XF16CAM_AP_IP, &ip);
	inet_aton("255.255.255.0", &netmask);
	inet_aton(XF16CAM_AP_IP, &gateway);
	dhcp_server_stop();
	if (netifapi_netif_set_addr(g_wlan_netif, &ip, &netmask, &gateway) != ERR_OK) {
		printf("xf16cam Wi-Fi: AP address setup failed\n");
		return -1;
	}

	dhcp.addr_start = inet_addr(XF16CAM_DHCP_IP);
	dhcp.addr_end = inet_addr(XF16CAM_DHCP_IP);
	dhcp.lease_time = 60 * 60;
	dhcp.max_leases = 1;
	dhcp_server_start(&dhcp);
	g_active_mode = XF16CAM_WIFI_AP;
	printf("xf16cam Wi-Fi ready: mode=AP ip=%s lease=%s\n",
	       ipaddr_ntoa(&g_wlan_netif->ip_addr), XF16CAM_DHCP_IP);
	return 0;
}

__xip_text
static int xf16cam_net_start_sta(const XF16CamConfig *config)
{
	printf("xf16cam Wi-Fi: starting STA ssid=%s\n", config->ssid);
	if (net_switch_mode(WLAN_MODE_STA) != 0) {
		printf("xf16cam Wi-Fi: STA mode switch failed\n");
		return -1;
	}
	/* Registered once during boot. Diagnostics must never prevent a join. */
	observer_base *observer = sys_callback_observer_create(CTRL_MSG_TYPE_NETWORK,
	                             NET_CTRL_MSG_ALL, xf16cam_net_event, NULL);
	if (observer && sys_ctrl_attach(observer) != 0)
		sys_callback_observer_destroy(observer);
	(void)wlan_sta_disable();
	if (wlan_sta_set((uint8_t *)config->ssid, strlen(config->ssid),
	                 (uint8_t *)config->psk) != 0 ||
	    wlan_sta_enable() != 0) {
		printf("xf16cam Wi-Fi: STA configuration failed\n");
		return -1;
	}
	if (xf16cam_net_wait(XF16CAM_STA_TIMEOUT_MS) != 0) {
		printf("xf16cam Wi-Fi: STA timeout, falling back to setup AP\n");
		return -1;
	}
	g_active_mode = XF16CAM_WIFI_STA;
	printf("xf16cam Wi-Fi ready: mode=STA ip=%s\n",
	       ipaddr_ntoa(&g_wlan_netif->ip_addr));
	return 0;
}

__xip_text
int xf16cam_net_start(const XF16CamConfig *config)
{
	/* Must precede net_switch_mode(): DHCP is started asynchronously by
	 * net_config() on the link-up event, and option 12 is only emitted for a
	 * non-empty hostname. */
	xf16cam_net_init_hostname();
	if (config->wifi_mode == XF16CAM_WIFI_STA && config->ssid[0] != '\0' &&
	    xf16cam_net_start_sta(config) == 0) {
		return 0;
	}
	return xf16cam_net_start_ap();
}

XF16CamWifiMode xf16cam_net_mode(void)
{
	return g_active_mode;
}

const char *xf16cam_net_ip(void)
{
	return g_wlan_netif ? ipaddr_ntoa(&g_wlan_netif->ip_addr) : "0.0.0.0";
}

const char *xf16cam_net_hostname(void)
{
	return g_hostname;
}
