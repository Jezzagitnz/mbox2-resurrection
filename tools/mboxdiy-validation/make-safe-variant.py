#!/usr/bin/env python3
"""Generate a fail-closed, USB-disabled-by-default MboxDIY source variant.

This transforms only the pinned upstream MboxDIY.c. It never imports or
executes driver code and never communicates with USB hardware. The generated
source retains an opt-in USB path for a separately approved future test.
"""
from pathlib import Path
import argparse

EXPECTED_SOURCE_MARKERS = (
    "static int usb_start(void)",
    "static IntfIf try_open_iface(int num, IOReturn *err)",
    "static IOReturn ctl(",
)

def make_variant(source: str) -> str:
    for marker in EXPECTED_SOURCE_MARKERS:
        if marker not in source:
            raise ValueError(f"Upstream source drift: missing {marker!r}")

    usb_global = "static UInt8   uPipe;"
    if source.count(usb_global) != 1:
        raise ValueError("USB state declarations changed; refusing to patch")
    source = source.replace(usb_global, usb_global + "\nstatic UInt16  uLastControlBytes;", 1)

    old_ctl = """static IOReturn ctl(UInt8 type, UInt8 req, UInt16 val, UInt16 idx, void *data, UInt16 len)
{
    IOUSBDevRequest r = { type, req, val, idx, len, data, 0 };
    return (*uDev)->DeviceRequest(uDev, &r);
}"""
    new_ctl = """static IOReturn ctl(UInt8 type, UInt8 req, UInt16 val, UInt16 idx, void *data, UInt16 len)
{
    IOUSBDevRequest r = { type, req, val, idx, len, data, 0 };
    IOReturn result = (*uDev)->DeviceRequest(uDev, &r);
    uLastControlBytes = r.wLenDone;
    LOG("USB control request type=0x%02x request=0x%02x value=0x%04x index=0x%04x requested=%u transferred=%u result=0x%x",
        type, req, val, idx, len, r.wLenDone, result);
    return result;
}"""
    if source.count(old_ctl) != 1:
        raise ValueError("Upstream ctl() body changed; refusing an unsafe partial patch")
    source = source.replace(old_ctl, new_ctl, 1)

    # Replace READY/configuration/ownership startup with bounded fail-closed logic.
    start = source.index(
        "    IOReturn r = (*uDev)->USBDeviceOpen(uDev);",
        source.index("static int usb_start(void)")
    )
    end_marker = '    if (!uIntf) { LOG("capture interface unavailable 0x%x", e4); return 0; }'
    end = source.index(end_marker, start) + len(end_marker)
    replacement = """    IOReturn r = (*uDev)->USBDeviceOpen(uDev);
    if (r != kIOReturnSuccess) {
        LOG("stage=device-open result=0x%x; aborting without retries or ownership takeover", r);
        (*uDev)->Release(uDev);
        uDev = NULL;
        return 0;
    }

    /* One bounded READY request only. A short/error reply is a hard stop. */
    UInt8 resp[0x12] = {0};
    r = ctl(0xC0, 0x85, 0x0001, 0x0000, resp, sizeof resp);
    if (r != kIOReturnSuccess || uLastControlBytes != sizeof resp || resp[0] != 0x02) {
        LOG("stage=ready result=0x%x byte0=0x%02x; aborting", r, resp[0]);
        (*uDev)->USBDeviceClose(uDev);
        (*uDev)->Release(uDev);
        uDev = NULL;
        return 0;
    }
    LOG("stage=ready result=success state=READY");

    /* Do not reset/reconfigure the device. Try each interface exactly once. */
    IOReturn e4 = kIOReturnNotFound, e2 = kIOReturnNotFound;
    uIntf = try_open_iface(CAP_IFACE, &e4);
    oIntf = try_open_iface(PLAY_IFACE, &e2);
    LOG("stage=interface-open capture=%s result=0x%x playback=%s result=0x%x",
        uIntf ? "open" : "failed", e4, oIntf ? "open" : "failed", e2);

    if (!uIntf || !oIntf) {
        /* Release only handles opened by this attempt; never wait, seize, or
           terminate Apple's service. No alternate setting has been selected. */
        if (oIntf) {
            (*oIntf)->USBInterfaceClose(oIntf);
            (*oIntf)->Release(oIntf);
            oIntf = NULL;
        }
        if (uIntf) {
            (*uIntf)->USBInterfaceClose(uIntf);
            (*uIntf)->Release(uIntf);
            uIntf = NULL;
        }
        (*uDev)->USBDeviceClose(uDev);
        (*uDev)->Release(uDev);
        uDev = NULL;
        LOG("stage=interface-open result=failed; fail-closed");
        return 0;
    }"""
    source = source[:start] + replacement + source[end:]

    # Remove the now-unneeded usbaudiod registry-wait helper entirely.
    ownership_helper = "static int iface_held_by_usbaudiod(int num)"
    if source.count(ownership_helper) != 1:
        raise ValueError("Ownership helper changed; refusing to patch")
    helper_start = source.index(ownership_helper)
    helper_comment = source.rfind("/* Is interface", 0, helper_start)
    helper_open = source.index("{", helper_start)
    depth = 0
    helper_end = None
    for i in range(helper_open, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                helper_end = i + 1
                break
    if helper_end is None:
        raise ValueError("Could not isolate ownership helper")
    if helper_comment >= 0 and source[helper_comment:helper_start].strip().startswith("/* Is interface"):
        helper_start = helper_comment
    source = source[:helper_start] + source[helper_end:]

    log_line = '#define LOG(fmt, ...) os_log(OS_LOG_DEFAULT, "MboxDIY: " fmt, ##__VA_ARGS__)'
    if source.count(log_line) != 1:
        raise ValueError("Upstream logging macro changed; refusing to patch")
    source = source.replace(
        log_line,
        log_line + "\n#ifndef MBOXDIY_ENABLE_USB\n#define MBOXDIY_ENABLE_USB 0\n#endif",
        1,
    )

    anchor = "static int usb_start(void)\n{\n"
    if source.count(anchor) != 1:
        raise ValueError("usb_start() signature changed; refusing to patch")
    source = source.replace(
        anchor,
        anchor + """#if !MBOXDIY_ENABLE_USB
    LOG("USB startup disabled at compile time; no device or interface operations performed");
    return 0;
#endif
""",
        1,
    )

    body_start = source.index("static int usb_start(void)")
    body_open = source.index("{", body_start)
    depth = 0
    body_end = None
    for i in range(body_open, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                body_end = i
                break
    body = source[body_open + 1:body_end]
    if "for (;;)" in body or "SetConfiguration(" in body or "iface_held_by_usbaudiod(" in body:
        raise ValueError("Fail-closed invariant failed: unbounded wait/config reset/ownership wait remains")
    if body.count("try_open_iface(") != 2:
        raise ValueError("Fail-closed invariant failed: expected exactly two single interface-open attempts")
    if "#define MBOXDIY_ENABLE_USB 0" not in source:
        raise ValueError("Fail-closed invariant failed: USB startup is not disabled by default")
    if "transferred=%u" not in source:
        raise ValueError("Fail-closed invariant failed: USB transfer count is not logged")
    return source


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    variant = make_variant(args.source.read_text(encoding="utf-8"))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(variant, encoding="utf-8")
    print(f"Generated fail-closed variant: {args.output}")
    print("USB startup default: DISABLED (MBOXDIY_ENABLE_USB=0)")
    print("Enabled-path policy: one READY request; no configuration reset; one interface-open attempt each; fail closed.")


if __name__ == "__main__":
    main()
