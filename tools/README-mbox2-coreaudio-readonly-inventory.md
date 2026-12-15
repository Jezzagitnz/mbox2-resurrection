# Read-only Mbox 2 Core Audio inventory

This diagnostic asks Core Audio which audio devices and streams macOS currently publishes. It is intended to distinguish a device that is merely visible from one with actual input/output streams and channel configuration.

## Build on the Mac

From the repository root:

```sh
clang++ -std=c++17 -Wall -Wextra -framework CoreAudio -framework CoreFoundation \
  tools/mbox2-coreaudio-readonly-inventory.cpp \
  -o /tmp/mbox2-coreaudio-inventory
```

## Run

```sh
/tmp/mbox2-coreaudio-inventory
```

The program filters Core Audio device names containing Mbox, Digidesign or Avid. For matching devices it prints the UID, transport type, nominal sample rate, input/output stream-configuration channel counts, stream active flags, and physical/virtual stream formats.

## Safety

The program only calls Core Audio property-get APIs. It does not:
- create or start an IOProc;
- start or stop an AudioDevice;
- set a sample rate, format, buffer size, or default device;
- open a USB device or interface;
- issue a USB control or endpoint request;
- stop or otherwise modify usbaudiod.

A result showing zero input and output streams (and zero channels) would close the Apple-Core-Audio-client fallback. Nonzero stream counts would justify a separate review of the published stream formats and whether ordinary Core Audio client IO is viable. The diagnostic itself deliberately does not start IO.
