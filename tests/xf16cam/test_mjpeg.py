"""Exercise the MJPEG hardware test's multipart reader without a camera."""

from io import BytesIO
import unittest

from check_mjpeg import read_frame


def part(data, size=None):
    length = len(data) if size is None else size
    header = f"--xf16frame\r\nContent-Type: image/jpeg\r\nContent-Length: {length}\r\n\r\n"
    return header.encode() + data + b"\r\n"


class TestFrame(unittest.TestCase):
    def test_consecutive_parts(self):
        frame = part(b"\xff\xd8sample\xff\xd9")
        stream = BytesIO(frame * 2)
        read_frame(stream)
        read_frame(stream)
        self.assertEqual(stream.read(), b"")

    def test_bad_parts(self):
        jpeg = b"\xff\xd8sample\xff\xd9"
        for data in (b"", part(jpeg)[1:], part(jpeg)[:-1], part(jpeg, 200000),
                     part(jpeg, 5), part(jpeg, 90), part(jpeg[1:]), part(jpeg[:-1])):
            with self.subTest(data=data), self.assertRaises(RuntimeError):
                read_frame(BytesIO(data))


if __name__ == "__main__":
    unittest.main()
