#import "Mbox2Control-Bridging-Header.h"
#import <IOKit/IOCFPlugIn.h>

int32_t Mbox2CreateUSBInterface(
    io_service_t service,
    CFStringRef userClientUUID,
    CFStringRef interfaceUUID,
    void **outInterface
) {
    if (outInterface == NULL) {
        return kIOReturnBadArgument;
    }

    *outInterface = NULL;

    CFUUIDRef userClientType =
        CFUUIDCreateFromString(kCFAllocatorDefault, userClientUUID);
    CFUUIDRef requestedInterface =
        CFUUIDCreateFromString(kCFAllocatorDefault, interfaceUUID);
    CFUUIDRef pluginType = CFUUIDCreateFromString(
        kCFAllocatorDefault,
        CFSTR("C244E858-109C-11D4-91D4-0050E4C6426F")
    );

    if (userClientType == NULL ||
        requestedInterface == NULL ||
        pluginType == NULL) {
        if (userClientType) CFRelease(userClientType);
        if (requestedInterface) CFRelease(requestedInterface);
        if (pluginType) CFRelease(pluginType);
        return kIOReturnError;
    }

    IOCFPlugInInterface **plugin = NULL;
    SInt32 score = 0;

    IOReturn pluginResult = IOCreatePlugInInterfaceForService(
        service,
        userClientType,
        pluginType,
        &plugin,
        &score
    );

    CFRelease(userClientType);
    CFRelease(pluginType);

    if (pluginResult != kIOReturnSuccess || plugin == NULL) {
        CFRelease(requestedInterface);
        return pluginResult;
    }

    HRESULT queryResult = (*plugin)->QueryInterface(
        plugin,
        CFUUIDGetUUIDBytes(requestedInterface),
        outInterface
    );

    IODestroyPlugInInterface(plugin);
    CFRelease(requestedInterface);

    return (int32_t)queryResult;
}

int32_t Mbox2CreateInterfaceIterator(
    void *deviceInterface,
    io_iterator_t *outIterator
) {
    if (deviceInterface == NULL || outIterator == NULL) {
        return kIOReturnBadArgument;
    }

    *outIterator = 0;

    IOUSBDeviceInterface100 **device =
        (IOUSBDeviceInterface100 **)deviceInterface;

    IOUSBFindInterfaceRequest request = {
        0xFFFF,
        0xFFFF,
        0xFFFF,
        0xFFFF
    };

    return (int32_t)(*device)->CreateInterfaceIterator(
        device,
        &request,
        outIterator
    );
}

int32_t Mbox2OpenUSBInterface(void *interfacePointer) {
    if (interfacePointer == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    return (int32_t)(*interface)->USBInterfaceOpen(interface);
}

int32_t Mbox2CloseUSBInterface(void *interfacePointer) {
    if (interfacePointer == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    return (int32_t)(*interface)->USBInterfaceClose(interface);
}

int32_t Mbox2ReleaseUSBDeviceInterface(void *deviceInterface) {
    if (deviceInterface == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBDeviceInterface100 **device =
        (IOUSBDeviceInterface100 **)deviceInterface;

    return (int32_t)(*device)->Release(device);
}

int32_t Mbox2ReleaseUSBInterface(void *interfacePointer) {
    if (interfacePointer == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    return (int32_t)(*interface)->Release(interface);
}

int32_t Mbox2GetNumEndpoints(
    void *interfacePointer,
    uint8_t *outEndpointCount
) {
    if (interfacePointer == NULL || outEndpointCount == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    return (int32_t)(*interface)->GetNumEndpoints(
        interface,
        outEndpointCount
    );
}

int32_t Mbox2GetPipeProperties(
    void *interfacePointer,
    uint8_t pipeReference,
    uint8_t *outDirection,
    uint8_t *outEndpointNumber,
    uint8_t *outTransferType,
    uint16_t *outMaxPacketSize,
    uint8_t *outInterval
) {
    if (interfacePointer == NULL ||
        outDirection == NULL ||
        outEndpointNumber == NULL ||
        outTransferType == NULL ||
        outMaxPacketSize == NULL ||
        outInterval == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    return (int32_t)(*interface)->GetPipeProperties(
        interface,
        pipeReference,
        outDirection,
        outEndpointNumber,
        outTransferType,
        outMaxPacketSize,
        outInterval
    );
}

int32_t Mbox2WriteBulkPipe(
    void *interfacePointer,
    uint8_t pipeReference,
    const void *buffer,
    uint32_t length,
    uint32_t timeoutMilliseconds,
    uint32_t *outTransferred
) {
    if (interfacePointer == NULL ||
        buffer == NULL ||
        length == 0 ||
        timeoutMilliseconds == 0 ||
        outTransferred == NULL) {
        return kIOReturnBadArgument;
    }

    *outTransferred = 0;

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    UInt32 transferred = 0;

    IOReturn result = (*interface)->WritePipeTO(
        interface,
        pipeReference,
        (void *)buffer,
        length,
        timeoutMilliseconds,
        timeoutMilliseconds
    );

    if (result == kIOReturnSuccess) {
        transferred = length;
    }

    *outTransferred = transferred;
    return (int32_t)result;
}

int32_t Mbox2ReadBulkPipe(
    void *interfacePointer,
    uint8_t pipeReference,
    void *buffer,
    uint32_t capacity,
    uint32_t timeoutMilliseconds,
    uint32_t *outTransferred
) {
    if (interfacePointer == NULL ||
        buffer == NULL ||
        capacity == 0 ||
        timeoutMilliseconds == 0 ||
        outTransferred == NULL) {
        return kIOReturnBadArgument;
    }

    *outTransferred = 0;

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    UInt32 transferred = capacity;

    IOReturn result = (*interface)->ReadPipeTO(
        interface,
        pipeReference,
        buffer,
        &transferred,
        timeoutMilliseconds,
        timeoutMilliseconds
    );

    *outTransferred = transferred;
    return (int32_t)result;
}

/*
 * Device-level USB access.
 * These functions are deliberately separate from interface-6 discovery.
 * Defining them does not open the device or issue a USB request.
 */

int32_t Mbox2CreateUSBDeviceInterface182(
    io_service_t service,
    void **outInterface
) {
    return Mbox2CreateUSBInterface(
        service,
        CFSTR("9DC7B780-9EC0-11D4-A54F-000A27052861"),
        CFSTR("152FC496-4891-11D5-9D52-000A27801E86"),
        outInterface
    );
}

int32_t Mbox2OpenUSBDevice182(void *deviceInterface) {
    if (deviceInterface == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBDeviceInterface182 **device =
        (IOUSBDeviceInterface182 **)deviceInterface;

    return (int32_t)(*device)->USBDeviceOpen(device);
}

int32_t Mbox2CloseUSBDevice182(void *deviceInterface) {
    if (deviceInterface == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBDeviceInterface182 **device =
        (IOUSBDeviceInterface182 **)deviceInterface;

    return (int32_t)(*device)->USBDeviceClose(device);
}

int32_t Mbox2ReleaseUSBDeviceInterface182(void *deviceInterface) {
    if (deviceInterface == NULL) {
        return kIOReturnBadArgument;
    }

    IOUSBDeviceInterface182 **device =
        (IOUSBDeviceInterface182 **)deviceInterface;

    return (int32_t)(*device)->Release(device);
}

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
) {
    if (deviceInterface == NULL ||
        outTransferred == NULL ||
        (wLength > 0 && data == NULL) ||
        noDataTimeoutMilliseconds == 0 ||
        completionTimeoutMilliseconds == 0) {
        return kIOReturnBadArgument;
    }

    *outTransferred = 0;

    IOUSBDeviceInterface182 **device =
        (IOUSBDeviceInterface182 **)deviceInterface;

    IOUSBDevRequestTO request = {
        .bmRequestType = bmRequestType,
        .bRequest = bRequest,
        .wValue = wValue,
        .wIndex = wIndex,
        .wLength = wLength,
        .pData = data,
        .wLenDone = 0,
        .noDataTimeout = noDataTimeoutMilliseconds,
        .completionTimeout = completionTimeoutMilliseconds
    };

    IOReturn result = (*device)->DeviceRequestTO(device, &request);

    *outTransferred = request.wLenDone;
    return (int32_t)result;
}


/*
 * Sends a device-recipient control request through an already-open
 * IOUSBInterfaceInterface500 handle. pipeRef=0 selects the default
 * device control pipe. This does not open the device or another interface.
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
) {
    if (interfacePointer == NULL ||
        outTransferred == NULL ||
        (wLength > 0 && data == NULL) ||
        noDataTimeoutMilliseconds == 0 ||
        completionTimeoutMilliseconds == 0) {
        return kIOReturnBadArgument;
    }

    *outTransferred = 0;

    IOUSBInterfaceInterface500 **interface =
        (IOUSBInterfaceInterface500 **)interfacePointer;

    IOUSBDevRequestTO request = {
        .bmRequestType = bmRequestType,
        .bRequest = bRequest,
        .wValue = wValue,
        .wIndex = wIndex,
        .wLength = wLength,
        .pData = data,
        .wLenDone = 0,
        .noDataTimeout = noDataTimeoutMilliseconds,
        .completionTimeout = completionTimeoutMilliseconds
    };

    IOReturn result = (*interface)->ControlRequestTO(
        interface,
        0,  /* Default device control pipe. */
        &request
    );

    *outTransferred = request.wLenDone;
    return (int32_t)result;
}
