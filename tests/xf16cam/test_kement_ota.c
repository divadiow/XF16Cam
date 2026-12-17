#include <assert.h>
#include <stdio.h>
#include "xf16cam_kement_ota.h"

int main(void)
{
	image_ota_param_t map = { .bl_size = 32768, .img_max_size = 1500,
		.ota_addr = 1536 * 1024, .ota_size = 4096, .img_xz_max_size = 1024 };
	assert(xf16cam_kement_layout_ok(&map, 4096 * 1024));
	assert(!xf16cam_kement_layout_ok(&map, 1024 * 1024));
	map.ota_addr = 640 * 1024;
	assert(!xf16cam_kement_layout_ok(&map, 4096 * 1024));

	char prefix[XF16CAM_TAG_SIZE + IMAGE_HEADER_SIZE] = XF16CAM_KEMENT_TAG;
	section_header_t header = { .magic_number = IMAGE_MAGIC_NUMBER, .id = IMAGE_APP_ID,
		.attribute = 0x11, .next_addr = IMAGE_INVALID_ADDR, .data_size = 1024,
		.body_len = 1024, .priv = {0x1000ff, 1536 * 1024, (1024U << 16) | 1532U} };
	memcpy(prefix + XF16CAM_TAG_SIZE, &header, sizeof(header));
	unsigned size = sizeof(prefix) + 1024 + sizeof(ota_verify_data_t);
	assert(xf16cam_kement_package_ok(prefix, size));
	assert(!xf16cam_kement_package_ok(prefix, size - 1));
	assert(!xf16cam_kement_package_ok(prefix, sizeof(prefix)));
	assert(!xf16cam_kement_package_ok(prefix, XF16CAM_OTA_MAX_SIZE + 9));
	prefix[0] = 'A';
	assert(!xf16cam_kement_package_ok(prefix, size));
	prefix[0] = 'K';
	header.priv[2] = (372U << 16) | 636U;
	memcpy(prefix + XF16CAM_TAG_SIZE, &header, sizeof(header));
	assert(!xf16cam_kement_package_ok(prefix, size));
	puts("Kement layout and OTA package tests passed");
	return 0;
}
