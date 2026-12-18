import unittest

from mbox2_sample_rate_request import (
    DEFAULT_DATA_ENDPOINTS,
    FEEDBACK_ENDPOINTS,
    build_sample_rate_request,
    encode_sample_rate,
)


class SampleRateRequestTests(unittest.TestCase):
    def test_original_three_byte_rate_encoding(self):
        self.assertEqual(encode_sample_rate(44100), bytes.fromhex("44 AC 00"))
        self.assertEqual(encode_sample_rate(48000), bytes.fromhex("80 BB 00"))

    def test_request_fields_match_original_driver(self):
        request = build_sample_rate_request(48000, 0x03)
        self.assertEqual(request.bm_request_type, 0x22)
        self.assertEqual(request.request, 0x01)
        self.assertEqual(request.value, 0x0100)
        self.assertEqual(request.index, 0x03)
        self.assertEqual(request.length, 3)
        self.assertEqual(request.payload, bytes.fromhex("80 BB 00"))

    def test_default_mode_targets_all_three_data_endpoints(self):
        requests = [
            build_sample_rate_request(48000, endpoint)
            for endpoint in DEFAULT_DATA_ENDPOINTS
        ]
        self.assertEqual([item.index for item in requests], [0x03, 0x85, 0x86])

    def test_feedback_endpoint_is_not_a_set_cur_target(self):
        for endpoint in FEEDBACK_ENDPOINTS:
            with self.assertRaises(ValueError):
                build_sample_rate_request(48000, endpoint)

    def test_rejects_unsupported_rates(self):
        for rate in (8000, 32000, 88200, 96000, 0, -1):
            with self.subTest(rate=rate):
                with self.assertRaises(ValueError):
                    encode_sample_rate(rate)

    def test_rejects_unknown_endpoint(self):
        for endpoint in (0x04, 0x84, 0x00, 0xFF):
            with self.subTest(endpoint=endpoint):
                with self.assertRaises(ValueError):
                    build_sample_rate_request(48000, endpoint)


if __name__ == "__main__":
    unittest.main()
