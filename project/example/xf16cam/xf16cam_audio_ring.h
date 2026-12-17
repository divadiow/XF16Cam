#ifndef XF16CAM_AUDIO_RING_H
#define XF16CAM_AUDIO_RING_H

#include <string.h>
#include "xf16cam_audio.h"

#define XF16CAM_AUDIO_RING_PACKETS 8U

/* The caller serializes access. Packet numbers and RTP timestamps wrap
 * modulo 2^32. The ring length must divide that range. */
typedef struct {
	uint32_t next;
	uint8_t data[XF16CAM_AUDIO_RING_PACKETS][XF16CAM_AUDIO_SAMPLES_PER_PACKET];
} XF16CamAudioRing;

static inline void xf16cam_ring_push(XF16CamAudioRing *ring, const uint8_t *pcmu)
{
	memcpy(ring->data[ring->next % XF16CAM_AUDIO_RING_PACKETS], pcmu,
	       XF16CAM_AUDIO_SAMPLES_PER_PACKET);
	++ring->next;
}

static inline int xf16cam_ring_read(const XF16CamAudioRing *ring, uint32_t *cursor,
                                    uint8_t *pcmu, uint32_t *timestamp)
{
	if (*cursor == ring->next)
		return 0;
	if (ring->next - *cursor > XF16CAM_AUDIO_RING_PACKETS)
		*cursor = ring->next - XF16CAM_AUDIO_RING_PACKETS;
	memcpy(pcmu, ring->data[*cursor % XF16CAM_AUDIO_RING_PACKETS],
	       XF16CAM_AUDIO_SAMPLES_PER_PACKET);
	*timestamp = *cursor * XF16CAM_AUDIO_SAMPLES_PER_PACKET;
	++*cursor;
	return 1;
}

#endif
