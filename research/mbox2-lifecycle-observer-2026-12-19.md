# Mbox 2 USB/CoreAudio lifecycle observer

This is a deliberately passive diagnostic for the brief Mbox 2 appearance/disappearance problem.

## What it observes

The added property reporting compiled successfully in GitHub Actions: [run 50458436341](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50458436341). This is a macOS 15 source build only; it does not execute the observer against an attached Mbox.

The USB interface lines also include the read-only `IOUserClientClass` property and the `IOCFPlugInTypes` dictionary. These fields help identify whether a modern `IOUSBHostInterface` registry service still exposes the legacy IOUSBLib plug-in route (the route used by the app's existing interface-6 code), and which user-client class the service advertises. Reading these properties does not create a user client or open an interface.

Every 250 ms by default, it takes read-only snapshots of:
- The standard Mbox 2's USB device and interface registry services (IOUSBHost and legacy IOUSB families), keyed by registry-entry ID. Interface entries inherit VID/PID and device identity from their parent registry entries where needed; unrelated USB devices are filtered out. It also records the presence of `UsbExclusiveOwner` on each interface and reports changes to that marker.
- CoreAudio devices, keyed by AudioDeviceID, including name, UID, alive state, input/output stream counts, and channel counts.

It prints baseline state, then only changes: USB service appearance/termination and CoreAudio device add/remove/property changes. Each line starts with a monotonic timestamp in milliseconds, so USB and CoreAudio transitions can be correlated. This is polling rather than a kernel notification tap; very short-lived transitions shorter than the polling interval may be missed. The interval can be reduced to 100 ms.

## Safety boundary

The program does **not**:
- open or seize a USB device or interface;
- send control, bulk, interrupt, or isochronous USB requests;
- set USB configuration or alternate settings;
- reset, detach, re-enumerate, or otherwise modify the device;
- open an audio IOProc or start a stream;
- signal, suspend, or terminate `usbaudiod`.

It only enumerates I/O Registry properties and reads CoreAudio's published device/stream properties. For a plug-in lifecycle capture, start the observer while the Mbox is disconnected, then connect the Mbox while it is running. For a steady-state snapshot, start it with the Mbox already connected. It does not need elevated privileges.

## Build on macOS

```sh
clang++ -std=c++17 -Wall -Wextra -Werror \
  -framework CoreAudio -framework CoreFoundation -framework IOKit \
  tools/mbox2-lifecycle-observer.mm -o /tmp/mbox2-lifecycle-observer
```

Run:

```sh
/tmp/mbox2-lifecycle-observer
```

Optional faster sampling:

```sh
/tmp/mbox2-lifecycle-observer --interval-ms 100
```

Stop with Ctrl-C. Capture stdout to a log if desired.

## How to interpret the result

- **USB_TERMINATED** followed by **USB_APPEARED** with a new registry ID: the USB service itself went away and returned. Compare VID/PID, location, address, and interface entries to distinguish a full device re-enumeration from interface-service churn.
- **USB_CHANGED** with `exclusiveOwner=0` to `exclusiveOwner=1` (or the reverse): the interface's `UsbExclusiveOwner` marker changed while that registry service remained present. This can show whether ownership changes coincide with the CoreAudio lifecycle event.
- **AUDIO_REMOVED** or **AUDIO_CHANGED** while the USB device/interface entries remain stable: the USB device stayed registered but CoreAudio withdrew or changed its representation.
- **AUDIO_ADDED** with zero streams/channels, followed by **AUDIO_CHANGED** to nonzero values: CoreAudio published the device before completing stream publication.
- No USB change but a transient CoreAudio add/remove: focus moves to the class-driver / CoreAudio lifecycle rather than physical USB enumeration.

The observer's registry properties vary by macOS release and device personality. Missing optional fields are printed as -1 or empty; they are not interpreted as proof that the service is absent. The USB class names are queried independently, so the same physical device can produce several service records.

## Limitations

This first version does not subscribe to event notifications and cannot guarantee capture of transitions shorter than its polling interval. It does not inspect USB request traffic or interface ownership. It is intended to answer the first discriminating question safely: did the USB service disappear, or did only the CoreAudio object/streams disappear?

## macOS Tahoe 26 and later: do not depend on legacy AppleUSBAudio IORegistry services

Apple's current TN3190 states that beginning with macOS Tahoe 26, Apple no longer publishes the legacy IOAudioFamily-based `AppleUSBAudioEngine`, `AppleUSBAudioDevice`, or `AppleUSBAudioStream` IORegistry services. The CoreAudio USB device UID format can still contain the `AppleUSBAudioEngine:` prefix; that string is not evidence that the corresponding legacy IORegistry service exists.

The observer intentionally does not require those legacy AppleUSBAudio IORegistry entries. It reads the device list and stream/channel properties through the public CoreAudio AudioObject API, and separately tracks the USB device/interface services. This remains the correct split for newer macOS versions.

Source: Apple's [TN3190: USB audio device design considerations](https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations), section “Other matching considerations”.


The interface-6 request probe workflow was also re-run after removing the experimental IOUSBHost stub. [Run 50458529165](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50458529165) passed the remaining IOUSBLib bridge compile, Swift parse, and Swift type-check steps. No hardware test was performed.
