#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>

#include <cstdint>
#include <cstdio>

namespace {
constexpr uint16_t kVendorID = 0x0DBA;
constexpr uint16_t kProductID = 0x3000;
constexpr uint8_t kTargetInterface = 2;

CFUUIDRef makeUUID(CFStringRef value) {
    return CFUUIDCreateFromString(kCFAllocatorDefault, value);
}

bool numberProperty(io_service_t service, CFStringRef key, uint64_t &value) {
    CFTypeRef property = IORegistryEntryCreateCFProperty(
        service, key, kCFAllocatorDefault, 0);
    if (!property) return false;

    bool ok = false;
    if (CFGetTypeID(property) == CFNumberGetTypeID()) {
        int64_t number = 0;
        ok = CFNumberGetValue(static_cast<CFNumberRef>(property),
                              kCFNumberSInt64Type, &number);
        if (ok) value = static_cast<uint64_t>(number);
    }
    CFRelease(property);
    return ok;
}

bool isMbox2(io_service_t service) {
    uint64_t vendor = 0, product = 0;
    return numberProperty(service, CFSTR("idVendor"), vendor) &&
           numberProperty(service, CFSTR("idProduct"), product) &&
           vendor == kVendorID && product == kProductID;
}

IOReturn openCloseInterface(io_service_t service) {
    CFUUIDRef userClientType = makeUUID(
        CFSTR("2D9786C6-9EF3-11D4-AD51-000A27052861"));
    CFUUIDRef interfaceType = makeUUID(
        CFSTR("6C0D38C3-B093-4EA7-809B-09FB5DDDAC16"));
    CFUUIDRef pluginType = makeUUID(
        CFSTR("C244E858-109C-11D4-91D4-0050E4C6426F"));

    if (!userClientType || !interfaceType || !pluginType) {
        if (userClientType) CFRelease(userClientType);
        if (interfaceType) CFRelease(interfaceType);
        if (pluginType) CFRelease(pluginType);
        return kIOReturnNoMemory;
    }

    IOCFPlugInInterface **plugin = nullptr;
    SInt32 score = 0;
    IOReturn result = IOCreatePlugInInterfaceForService(
        service, userClientType, pluginType, &plugin, &score);

    CFRelease(userClientType);
    CFRelease(pluginType);

    if (result != kIOReturnSuccess || !plugin) {
        CFRelease(interfaceType);
        return result;
    }

    IOUSBInterfaceInterface500 **interface = nullptr;
    HRESULT query = (*plugin)->QueryInterface(
        plugin, CFUUIDGetUUIDBytes(interfaceType),
        reinterpret_cast<LPVOID *>(&interface));
    IODestroyPlugInInterface(plugin);
    CFRelease(interfaceType);

    if (query != S_OK || !interface) {
        return static_cast<IOReturn>(query);
    }

    result = (*interface)->USBInterfaceOpen(interface);
    if (result == kIOReturnSuccess) {
        // Close immediately. No alternate setting, pipe, or transfer calls.
        const IOReturn closeResult = (*interface)->USBInterfaceClose(interface);
        if (closeResult != kIOReturnSuccess) result = closeResult;
    }

    (*interface)->Release(interface);
    return result;
}
} // namespace

int main() {
    std::puts("Mbox 2 — isolated ordinary interface open/close probe");
    std::puts("Target: Digidesign VID 0x0DBA / PID 0x3000, interface 2");
    std::puts("One USBInterfaceOpen followed immediately by USBInterfaceClose.");
    std::puts("No seize, device open, USB request, alternate-setting change, or transfer.");
    std::puts("");

    CFMutableDictionaryRef matching = IOServiceMatching("IOUSBDevice");
    if (!matching) {
        std::puts("Unable to create USB device matching dictionary.");
        return 2;
    }

    io_iterator_t deviceIterator = IO_OBJECT_NULL;
    IOReturn result = IOServiceGetMatchingServices(
        kIOMainPortDefault, matching, &deviceIterator);
    if (result != kIOReturnSuccess) {
        std::printf("Device search failed: 0x%08X\n",
                    static_cast<unsigned>(result));
        return 2;
    }

    io_service_t deviceService = IO_OBJECT_NULL;
    while ((deviceService = IOIteratorNext(deviceIterator)) != IO_OBJECT_NULL) {
        if (isMbox2(deviceService)) break;
        IOObjectRelease(deviceService);
    }
    IOObjectRelease(deviceIterator);

    if (!deviceService) {
        std::puts("Mbox 2 device: not found.");
        return 1;
    }

    CFUUIDRef deviceUserClient = makeUUID(
        CFSTR("9DC7B780-9EC0-11D4-A54F-000A27052861"));
    CFUUIDRef deviceInterfaceType = makeUUID(
        CFSTR("5C8187D0-9EF3-11D4-8B45-000A27052861"));
    CFUUIDRef pluginType = makeUUID(
        CFSTR("C244E858-109C-11D4-91D4-0050E4C6426F"));

    if (!deviceUserClient || !deviceInterfaceType || !pluginType) {
        if (deviceUserClient) CFRelease(deviceUserClient);
        if (deviceInterfaceType) CFRelease(deviceInterfaceType);
        if (pluginType) CFRelease(pluginType);
        IOObjectRelease(deviceService);
        std::puts("Could not create IOUSBLib interface UUIDs.");
        return 2;
    }

    IOCFPlugInInterface **devicePlugin = nullptr;
    SInt32 score = 0;
    result = IOCreatePlugInInterfaceForService(
        deviceService, deviceUserClient, pluginType, &devicePlugin, &score);
    CFRelease(deviceUserClient);
    CFRelease(pluginType);
    IOObjectRelease(deviceService);

    if (result != kIOReturnSuccess || !devicePlugin) {
        CFRelease(deviceInterfaceType);
        std::printf("Could not create device plugin: 0x%08X\n",
                    static_cast<unsigned>(result));
        return 2;
    }

    IOUSBDeviceInterface100 **device = nullptr;
    HRESULT query = (*devicePlugin)->QueryInterface(
        devicePlugin, CFUUIDGetUUIDBytes(deviceInterfaceType),
        reinterpret_cast<LPVOID *>(&device));
    IODestroyPlugInInterface(devicePlugin);
    CFRelease(deviceInterfaceType);

    if (query != S_OK || !device) {
        std::printf("Could not obtain IOUSBDeviceInterface100: 0x%08X\n",
                    static_cast<unsigned>(query));
        return 2;
    }

    IOUSBFindInterfaceRequest request = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
    io_iterator_t interfaceIterator = IO_OBJECT_NULL;
    result = (*device)->CreateInterfaceIterator(device, &request,
                                                &interfaceIterator);
    if (result != kIOReturnSuccess) {
        (*device)->Release(device);
        std::printf("Interface enumeration failed: 0x%08X\n",
                    static_cast<unsigned>(result));
        return 2;
    }

    io_service_t interfaceService = IO_OBJECT_NULL;
    bool found = false;
    while ((interfaceService = IOIteratorNext(interfaceIterator)) != IO_OBJECT_NULL) {
        uint64_t number = UINT64_MAX;
        const bool isTarget =
            numberProperty(interfaceService, CFSTR("bInterfaceNumber"), number) &&
            number == kTargetInterface;
        if (isTarget) {
            found = true;
            break;
        }
        IOObjectRelease(interfaceService);
    }

    IOObjectRelease(interfaceIterator);
    (*device)->Release(device);

    if (!found) {
        std::puts("Mbox 2 interface 2: not found in the device interface iterator.");
        return 1;
    }

    std::puts("Attempting exactly one ordinary interface-2 open/close...");
    const IOReturn openCloseResult = openCloseInterface(interfaceService);
    IOObjectRelease(interfaceService);

    std::printf("Interface 2 open/close result: 0x%08X\n",
                static_cast<unsigned>(openCloseResult));
    if (openCloseResult == kIOReturnSuccess) {
        std::puts("RESULT: ordinary interface-2 open/close succeeded.");
        std::puts("This proves only a brief open/close, not stream configuration or audio I/O.");
        return 0;
    }

    std::puts("RESULT: ordinary interface-2 open/close failed.");
    std::puts("No retry, seize, reset, service termination, or fallback was attempted.");
    return 3;
}
