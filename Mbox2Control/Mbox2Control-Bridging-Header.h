#import <IOKit/IOKitLib.h>
#import <IOKit/usb/IOUSBLib.h>
#import <CoreFoundation/CoreFoundation.h>

#include <stdint.h>

/* Read the controller's current microframe through the Objective-C IOUSBHost
 * API. This avoids a Swift importer gap in some macOS SDKs. The object is
 * borrowed for the duration of this synchronous call; no ownership is taken.
 */
int32_t Mbox2IOUSBHostReadCurrentMicroframe(
    void *hostObject,
    uint64_t *outMicroframe,
    uint64_t *outHostTime
);

int32_t Mbox2CreateUSBInterface(
    io_service_t service,
    CFStringRef userClientUUID,
    CFStringRef interfaceUUID,
    void **outInterface
);

int32_t Mbox2CreateInterfaceIterator(
    void *deviceInterface,
    io_iterator_t *outIterator
);

int32_t Mbox2OpenUSBInterface(void *interfacePointer);
int32_t Mbox2CloseUSBInterface(void *interfacePointer);
int32_t Mbox2ReleaseUSBDeviceInterface(void *deviceInterface);
int32_t Mbox2ReleaseUSBInterface(void *interfacePointer);

int32_t Mbox2GetNumEndpoints(
    void *interfacePointer,
    uint8_t *outEndpointCount
);

int32_t Mbox2GetPipeProperties(
    void *interfacePointer,
    uint8_t pipeReference,
    uint8_t *outDirection,
    uint8_t *outEndpointNumber,
    uint8_t *outTransferType,
    uint16_t *outMaxPacketSize,
    uint8_t *outInterval
);

int32_t Mbox2WriteBulkPipe(
    void *interfacePointer,
    uint8_t pipeReference,
    const void *buffer,
    uint32_t length,
    uint32_t timeoutMilliseconds,
    uint32_t *outTransferred
);

int32_t Mbox2ReadBulkPipe(
    void *interfacePointer,
    uint8_t pipeReference,
    void *buffer,
    uint32_t capacity,
    uint32_t timeoutMilliseconds,
    uint32_t *outTransferred
);

/* Separate device-level interface: does not replace the existing v100 path. */
int32_t Mbox2CreateUSBDeviceInterface182(
    io_service_t service,
    void **outInterface
);

int32_t Mbox2OpenUSBDevice182(void *deviceInterface);
int32_t Mbox2CloseUSBDevice182(void *deviceInterface);
int32_t Mbox2ReleaseUSBDeviceInterface182(void *deviceInterface);

int32_t Mbox2DeviceRequestTO182(
    void *deviceInterface,
    uint8_t bmRequestType,
    uint8_t bRequest,
    uint16_t wValue,
    uint16_t wIndex,
    uint16_t wLength,
    void *data,
    uint32_t noDataTimeoutMilliseconds,
    uint32_t completionTimeoutMilliseconds,
    uint32_t *outTransferred
);

/* Sends a device-recipient control request through an already-open
 * IOUSBInterfaceInterface500 handle. pipeRef=0 is the default control pipe.
 * This function does not open the device or any additional interface.
 */
int32_t Mbox2InterfaceControlRequestTO500(
    void *interfacePointer,
    uint8_t bmRequestType,
    uint8_t bRequest,
    uint16_t wValue,
    uint16_t wIndex,
    uint16_t wLength,
    void *data,
    uint32_t noDataTimeoutMilliseconds,
    uint32_t completionTimeoutMilliseconds,
    uint32_t *outTransferred
);

/* Explicitly approved configuration handoff diagnostics.
 * matchInterfaces=0 skips interface matching; matchInterfaces=1 restores
 * normal macOS matching. Both operations send SET_CONFIGURATION and can
 * terminate/recreate child interface services.
 */
int32_t Mbox2ConfigureMbox2Configuration(
    io_service_t deviceService,
    uint8_t matchInterfaces,
    uint32_t *outBeforeInterfaceMask,
    uint32_t *outBeforeChildCount,
    uint32_t *outAfterInterfaceMask,
    uint32_t *outAfterChildCount,
    uint32_t *outStage
);

/* Read-only direct-child IOUSBHostInterface registry snapshot. */
int32_t Mbox2ReadMbox2DirectInterfaceSnapshot(
    io_service_t deviceService,
    uint32_t *outInterfaceMask,
    uint32_t *outChildCount
);
