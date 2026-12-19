/*
 * Compile-only check for the modern IOUSBHost user-space API.
 *
 * This function is not called by the app or by CI. If invoked with a live
 * interface-6 service, it would send one real vendor-specific Mbox 2 control
 * request on endpoint zero. Keep it unlinked and uninvoked until a hardware
 * test is explicitly approved.
 */

#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <IOUSBHost/IOUSBHost.h>

IOReturn Mbox2CompileOnlyIOUSBHostHandshakeAPI(io_service_t interfaceService) {
    NSError *error = nil;

    IOUSBHostInterface *interface = [[IOUSBHostInterface alloc]
        initWithIOService:interfaceService
        options:IOUSBHostObjectInitOptionsNone
        queue:nil
        error:&error
        interestHandler:nil];

    if (interface == nil) {
        return error != nil ? (IOReturn)error.code : kIOReturnNotOpen;
    }

    NSMutableData *payload = [NSMutableData dataWithLength:1];

    IOUSBDeviceRequest request = {
        .bmRequestType = 0xC0,
        .bRequest = 0x85,
        .wValue = 0x0001,
        .wIndex = 0x0001,
        .wLength = 1
    };

    NSUInteger transferred = 0;
    BOOL succeeded = [interface
        sendDeviceRequest:request
        data:payload
        bytesTransferred:&transferred
        completionTimeout:1.0
        error:&error];

    [interface destroy];

    if (succeeded && transferred == 1) {
        return kIOReturnSuccess;
    }

    return error != nil ? (IOReturn)error.code : kIOReturnError;
}
