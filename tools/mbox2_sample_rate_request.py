"""Offline model of the original Mbox 2 endpoint sample-rate SET_CUR request.

This module only constructs and validates request metadata. It never opens USB,
sends a request, changes an interface, or accesses connected hardware.
"""
from dataclasses import dataclass

REQUEST_TYPE = 0x22
REQUEST = 0x01
VALUE = 0x0100
LENGTH = 3

# Standard Mbox 2 default mode: active data endpoints only.
DEFAULT_DATA_ENDPOINTS = (0x03, 0x85, 0x86)
FEEDBACK_ENDPOINTS = (0x83,)


@dataclass(frozen=True)
class SampleRateRequest:
    bm_request_type: int
    request: int
    value: int
    index: int
    length: int
    payload: bytes


def encode_sample_rate(rate_hz: int) -> bytes:
    """Encode a supported integer-Hz rate as the original three-byte LE value."""
    if rate_hz not in (44100, 48000):
        raise ValueError("Mbox 2 original driver supports only 44100 or 48000 Hz here")
    return rate_hz.to_bytes(3, byteorder="little", signed=False)


def build_sample_rate_request(rate_hz: int, endpoint_address: int) -> SampleRateRequest:
    """Build metadata for an offline test; does not submit the request."""
    if endpoint_address not in DEFAULT_DATA_ENDPOINTS:
        raise ValueError(
            "endpoint must be one of the standard default data endpoints: "
            "0x03, 0x85, 0x86 (feedback endpoint 0x83 is not a target)"
        )
    return SampleRateRequest(
        bm_request_type=REQUEST_TYPE,
        request=REQUEST,
        value=VALUE,
        index=endpoint_address,
        length=LENGTH,
        payload=encode_sample_rate(rate_hz),
    )
