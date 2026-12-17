#include <assert.h>
#include <stdio.h>
#include "xf16cam_audio_ring.h"

static void expect_packet(XF16CamAudioRing *ring, uint32_t *cursor, uint32_t number)
{
	uint8_t out[XF16CAM_AUDIO_SAMPLES_PER_PACKET];
	uint32_t timestamp;

	assert(xf16cam_ring_read(ring, cursor, out, &timestamp) == 1);
	assert(timestamp == number * XF16CAM_AUDIO_SAMPLES_PER_PACKET);
	assert(*cursor == number + 1);
	for (size_t i = 0; i < sizeof(out); ++i)
		assert(out[i] == (uint8_t)(number + i));
}

static void exercise(uint32_t first)
{
	XF16CamAudioRing ring = { .next = first };
	uint32_t fast = first, slow = first, full = first, timestamp = 42;
	uint8_t data[XF16CAM_AUDIO_SAMPLES_PER_PACKET] = {0};

	assert(!xf16cam_ring_read(&ring, &fast, data, &timestamp));
	assert(timestamp == 42 && fast == first);
	for (uint32_t i = 0; i < 20; ++i) {
		for (size_t j = 0; j < sizeof(data); ++j)
			data[j] = (uint8_t)(first + i + j);
		xf16cam_ring_push(&ring, data);
		expect_packet(&ring, &fast, first + i);
		if (i + 1 == XF16CAM_AUDIO_RING_PACKETS)
			expect_packet(&ring, &full, first);
	}
	for (uint32_t i = 20 - XF16CAM_AUDIO_RING_PACKETS; i < 20; ++i)
		expect_packet(&ring, &slow, first + i);
	assert(fast == slow && !xf16cam_ring_read(&ring, &slow, data, &timestamp));
}

int main(void)
{
	exercise(0);
	exercise(UINT32_MAX - 4);
	exercise(UINT32_MAX / XF16CAM_AUDIO_SAMPLES_PER_PACKET - 1);
	puts("xf16cam audio ring tests passed");
	return 0;
}
