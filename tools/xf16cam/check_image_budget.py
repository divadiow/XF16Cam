#!/usr/bin/env python3
"""Check XF16Cam artifacts against the configured flash layout."""

import argparse
import hashlib
import struct
import json
import lzma
import re
import sys
from pathlib import Path


SECTION_HEADER = 64  # XR872 AWIH header at the start of each packed section
SIZE_RE = re.compile(r"^(\d+)([KkMm]?)$")


def parse_size(value):
	if isinstance(value, int):
		return value
	match = SIZE_RE.fullmatch(str(value).strip())
	if not match:
		raise ValueError("invalid size {!r}".format(value))
	multiplier = {"": 1, "k": 1024, "m": 1024 * 1024}[match.group(2).lower()]
	return int(match.group(1)) * multiplier


def usage_line(name, used, limit):
	free = limit - used
	percent = (used * 100.0 / limit) if limit else 0.0
	return "{:<20} {:>9,} / {:>9,} bytes  {:>5.1f}%  {:>9,} free".format(
		name, used, limit, percent, free
	)


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--variant", help="select the board layout and validate both packed headers")
	parser.add_argument("--ota-output", type=Path, help="write the installable OTA package after validation")
	parser.add_argument("--config", type=Path,
					help="mkimage primary-image JSON configuration")
	parser.add_argument("--image-dir", required=True, type=Path,
					help="directory containing built image artifacts")
	parser.add_argument("--flash-size", default="1M",
					help="physical flash capacity (default: 1M)")
	parser.add_argument("--reserved-tail", default="8K",
					help="tail reserved for settings and sysinfo (default: 8K)")
	parser.add_argument("--app-reserve", default="8K",
					help="minimum free app-slot space (default: 8K)")
	parser.add_argument("--xip-reserve", default="64K",
					help="minimum free XIP-slot space (default: 64K)")
	parser.add_argument("--ota-reserve", default="64K",
					help="minimum free OTA payload space (default: 64K)")
	args = parser.parse_args()
	kement = args.variant in ("kement", "kement_netlog")
	if args.variant:
		if args.variant not in ("no_ptz", "no_ptz_netlog", "ptz", "ptz_netlog", "kement", "kement_netlog"):
			parser.error("unknown board variant")
		if args.config:
			parser.error("use --variant or --config, not both")
		args.config = args.image_dir / ("kement_auto_cal.cfg" if kement else "image_auto_cal.cfg")
		if kement:
			args.flash_size, args.reserved_tail = "4M", "72K"
	elif not args.config or args.ota_output:
		parser.error("--variant is required for packaging, otherwise specify --config")

	try:
		config = json.loads(args.config.read_text(encoding="utf-8"))
		flash_size = parse_size(args.flash_size)
		reserved_tail = parse_size(args.reserved_tail)
		app_reserve = parse_size(args.app_reserve)
		xip_reserve = parse_size(args.xip_reserve)
		ota_reserve = parse_size(args.ota_reserve)
		image_limit = parse_size(config["image"]["max_size"])
		xz_limit = parse_size(config["image"]["xz_max_size"])
		ota_addr = parse_size(config["OTA"]["addr"])
		ota_header_size = parse_size(config["OTA"]["size"])
	except (OSError, KeyError, TypeError, ValueError, json.JSONDecodeError) as error:
		print("image budget: {}".format(error), file=sys.stderr)
		return 2

	sections = []
	for section in config.get("section", []):
		if not section or "bin" not in section or "flash_offs" not in section:
			continue
		try:
			sections.append((parse_size(section["flash_offs"]), section["bin"]))
		except ValueError as error:
			print("image budget: {}".format(error), file=sys.stderr)
			return 2
	sections.sort()

	failures = []
	section_reserves = {"app.bin": app_reserve, "app_xip.bin": xip_reserve}
	if config.get("count") != len(sections):
		failures.append("section count is {}, but configuration declares {}".format(
			len(sections), config.get("count")
		))

	print("XF16Cam flash budget ({} bytes physical flash)".format(f"{flash_size:,}"))
	for index, (offset, filename) in enumerate(sections):
		end = sections[index + 1][0] if index + 1 < len(sections) else image_limit
		limit = end - offset
		artifact = args.image_dir / filename
		if limit <= 0:
			failures.append("{} has an invalid partition range".format(filename))
			continue
		if not artifact.is_file():
			failures.append("missing artifact {}".format(artifact))
			continue
		used = SECTION_HEADER + artifact.stat().st_size
		print(usage_line(filename, used, limit))
		if used > limit:
			failures.append("{} exceeds its partition by {:,} bytes".format(
				filename, used - limit
			))
		reserve = section_reserves.get(filename, 0)
		if limit - used < reserve:
			failures.append("{} leaves {:,} bytes free; at least {:,} are required".format(
				filename, limit - used, reserve
			))

	primary_gap = ota_addr - image_limit
	if primary_gap < 0:
		failures.append("primary image limit overlaps OTA metadata by {:,} bytes".format(
			-primary_gap
		))
	else:
		print("primary/OTA gap     {:>9,} bytes".format(primary_gap))

	ota_payload = args.image_dir / "image.xz"
	if not ota_payload.is_file():
		failures.append("missing artifact {}".format(ota_payload))
	else:
		ota_used = ota_payload.stat().st_size
		print(usage_line("image.xz (OTA)", ota_used, xz_limit))
		if ota_used > xz_limit:
			failures.append("image.xz exceeds the OTA payload area by {:,} bytes".format(
				ota_used - xz_limit
			))
		if xz_limit - ota_used < ota_reserve:
			failures.append("image.xz leaves {:,} bytes free; at least {:,} are required".format(
				xz_limit - ota_used, ota_reserve
			))

	ota_end = ota_addr + ota_header_size + xz_limit
	actual_tail = flash_size - ota_end
	print("settings/sysinfo tail {:>9,} / {:>9,} bytes reserved".format(
		actual_tail, reserved_tail
	))
	if actual_tail < reserved_tail:
		failures.append("OTA layout leaves only {:,} bytes of the required {:,}-byte tail".format(
			actual_tail, reserved_tail
		))
	if ota_end > flash_size:
		failures.append("OTA layout exceeds physical flash by {:,} bytes".format(
			ota_end - flash_size
		))

	packaged_limits = {
		"xr_system.img": image_limit,
		"xr_system_img_xz.img": xz_limit,
	}
	for filename, limit in packaged_limits.items():
		artifact = args.image_dir / filename
		if not artifact.is_file():
			failures.append("missing artifact {}".format(artifact))
		else:
			used = artifact.stat().st_size
			print("{:<20} {:>9,} bytes packaged".format(filename, used))
			if used > limit:
				failures.append("{} exceeds its packaged-image limit by {:,} bytes".format(
					filename, used - limit
				))

	if not failures:
		primary = (args.image_dir / "xr_system.img").read_bytes()
		ota = (args.image_dir / "xr_system_img_xz.img").read_bytes()
		payload = ota_payload.read_bytes()
		if args.variant:
			expected = (1532, 1536, 1024) if kement else (636, 640, 372)
			limit, addr, size = expected
			if (image_limit, ota_addr, xz_limit, ota_header_size) != (limit*1024, addr*1024, size*1024, 4096):
				failures.append("configuration differs from board layout")
			layout = struct.pack("<III", 0x1000ff, addr*1024, (size << 16) | limit)
			if primary[40:52] != layout or ota[40:52] != layout:
				failures.append("serial or OTA header differs from board layout")
			if len(ota) < 108 or int.from_bytes(ota[12:16], "little") != len(ota) - 108 or \
					ota[-44:-38] != bytes.fromhex("ffaa55001000") or ota[-36:-34] != b"\x02\x00" or \
					hashlib.md5(ota[:-44]).digest() != ota[-32:-16]:
				failures.append("invalid OTA length or MD5 trailer")
		for offset, name in sections:
			if primary[offset:offset + 4] != b"AWIH" or not primary.startswith(
					(args.image_dir / name).read_bytes(), offset + SECTION_HEADER):
				failures.append("packaged section differs from {}".format(name))
		if ota[:4] != b"AWIH" or not ota.startswith(payload, SECTION_HEADER):
			failures.append("OTA package does not contain image.xz")
		if xz_limit - len(ota) < ota_reserve:
			failures.append("packaged OTA image violates the OTA reserve")
		try:
			app_start = dict((name, offset) for offset, name in sections)["app.bin"]
			if lzma.decompress(payload) != primary[app_start:]:
				failures.append("OTA decompressed bytes differ from serial image")
		except (lzma.LZMAError, KeyError) as error:
			failures.append("invalid OTA or application layout: {}".format(error))

	if failures:
		for failure in failures:
			print("ERROR: {}".format(failure), file=sys.stderr)
		return 1
	if args.ota_output:
		args.ota_output.write_bytes((b"KEM4XZ01" if kement else b"") + ota)
	print("Image budget check passed.")
	return 0


if __name__ == "__main__":
	sys.exit(main())
