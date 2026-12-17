# Descriptor-audit gap found during 17 December GitHub review

## Finding

The existing saved Mbox 2 descriptor report contains the interface/alternate-setting/endpoint map, but the repository's generic descriptor-audit utility previously discarded all descriptor types other than configuration, interface and endpoint descriptors. In particular, it did not retain the raw Audio Class-specific interface descriptors (descriptor type 0x24) or class-specific endpoint descriptors (0x25).

Those descriptors are important evidence when diagnosing why Apple's generic USB Audio service attaches to the device but publishes no Core Audio streams. Their contents can describe the AudioControl entity graph, AudioStreaming terminal links, format details and endpoint-specific audio properties. The existing endpoint summary alone is insufficient to audit those relationships.

## GitHub-only improvement

The parser now:
- preserves otherwise-unparsed descriptors as raw bytes associated with their current interface alternate setting;
- reports the descriptor offset and type;
- decodes the isochronous endpoint synchronization and usage bitfields while retaining the original attributes byte;
- deliberately avoids interpreting class-specific descriptor semantics or claiming USB Audio Class conformance.

Synthetic tests cover preservation of class-specific interface/endpoint descriptors and extraction of isochronous synchronization/usage types. These tests do not parse the user's actual hardware descriptor, because the original 646-byte binary was saved locally and is not committed to the repository.

## What this does and does not tell us

**Confirmed:** the old audit tool had a visibility gap that would have hidden potentially decisive Audio Class descriptor evidence. The GitHub tool now retains that evidence if the saved descriptor blob is supplied to it.

**Not established:** whether the Mbox 2's AudioControl terminal graph, AudioStreaming terminal links, clocking model, class-specific endpoint descriptors or format declarations are malformed or unsupported by Apple's driver. No actual descriptor bytes have yet been run through the enhanced parser in this GitHub-only session.

## Next evidence needed

When the Mac and local descriptor file are available, run the enhanced parser against the already-captured 646-byte descriptor and archive its JSON/text output in the research repository. This is offline parsing only; it does not require another USB request or device interaction.

Then compare the retained class-specific descriptor bytes with the USB Audio Class definitions and Apple's documented USB Audio support. Only after identifying a concrete mismatch should we decide whether Apple's zero-stream result is explained by descriptor incompatibility or by a missing device-initialisation/configuration stage.

## Safety and validation boundary

No hardware was accessed. No USB request, interface open, alternate-setting change, endpoint transfer, reset, re-enumeration, service change, seize operation or security-setting change was performed. The new parser logic and tests are not yet claimed to have passed CI on the updated branch until GitHub Actions reports the result.
