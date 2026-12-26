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

## Expanded zero-stream investigation

The inventory now captures the physical device and any Mbox-like virtual device separately by their published names and UIDs. For each matching device it records:

- persistent device UID and model UID;
- transport type, nominal and available sample rates;
- device-alive and device-running state;
- stream IDs returned for global, input and output scopes;
- stream objects returned by `kAudioObjectPropertyOwnedObjects`, qualified by `kAudioStreamClassID`, for global, input and output scopes;
- input and output `kAudioDevicePropertyStreamConfiguration` buffer counts and total channel counts;
- for every published stream: object class, owning device, direction, terminal type, starting channel, active state, current physical and virtual formats, and available formats;
- Core Audio hog-mode PID when available.

This specifically separates three cases that were previously easy to conflate:

1. **No stream objects:** the physical device is registered, but its driver publishes no stream objects.
2. **Stream objects but zero channel configuration:** stream objects exist, but device-level channel mapping/configuration is absent or inconsistent.
3. **Partial stream publication:** only one direction or a subset of stream objects is published.

The tool is a snapshot only. It does not open an IOProc, start device IO, open USB interfaces, issue USB requests, change formats, or alter device settings. Run it with the Mbox 2 connected when ready:

```sh
clang++ -std=c++17 -Wall -Wextra \
  -framework CoreAudio -framework CoreFoundation \
  tools/mbox2-coreaudio-readonly-inventory.cpp \
  -o /tmp/mbox2-coreaudio-inventory
/tmp/mbox2-coreaudio-inventory
```

Save the complete terminal output. A useful comparison is to capture the physical Digidesign device and MboxDIY virtual device in the same run, if both are installed. Do not treat their AudioDeviceIDs as persistent identifiers; use the names and UIDs in the report.
