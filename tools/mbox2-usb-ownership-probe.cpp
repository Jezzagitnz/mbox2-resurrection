#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>

#include <cstdint>
#include <cstdio>
#include <string>

namespace {
constexpr uint16_t kVendorID = 0x0DBA;
constexpr uint16_t kProductID = 0x3000;

CFUUIDRef makeUUID(const char *value) {
    CFStringRef text = CFStringCreateWithCString(
        kCFAllocatorDefault, value, kCFStringEncodingASCII);
    if (!text) return nullptr;
    CFUUIDRef uuid = CFUUIDCreateFromString(kCFAllocatorDefault, text);
    CFRelease(text);
    return uuid;
}

bool numberProperty(io_service_t service, CFStringRef key, uint64_t &value) {
    CFTypeRef property = IORegistryEntryCreateCFProperty(
        service, key, kCFAllocatorDefault, 0);
    if (!property) return false;

    bool ok = false;
    if (CFGetTypeID(property) == CFNumberGetTypeID()) {
        int64_t number = 0;
        ok = CFNumberGetValue(
            static_cast<CFNumberRef>(property),
            kCFNumberSInt64Type, &number);
        if (ok) value = static_cast<uint64_t>(number);
    }
    CFRelease(property);
    return ok;
}

std::string stringProperty(io_service_t service, CFStringRef key) {
    CFTypeRef property = IORegistryEntryCreateCFProperty(
        service, key, kCFAllocatorDefault, 0);
    if (!property) return {};

    std::string result;
    if (CFGetTypeID(property) == CFStringGetTypeID()) {
        char buffer[512] = {};
        if (CFStringGetCString(
                static_cast<CFStringRef>(property),
                buffer, sizeof(buffer), kCFStringEncodingUTF8)) {
            result = buffer;
        }
    }
    CFRelease(property);
    return result;
}

bool isMbox2(io_service_t service) {
    uint64_t vendor = 0, product = 0;
    return numberProperty(service, CFSTR("idVendor"), vendor) &&
           numberProperty(service, CFSTR("idProduct"), product) &&
           vendor == kVendorID && product == kProductID;
}

void reportInterfaceOwners() {
    io_iterator_t iterator = IO_OBJECT_NULL;
    CFMutableDictionaryRef matching = IOServiceMatching("IOUSBHostInterface");
    if (!matching) {
        std::puts("Interface ownership: unable to create matching dictionary.");
        return;
    }

    kern_return_t result = IOServiceGetMatchingServices(
        kIOMainPortDefault, matching, &iterator);
    if (result != KERN_SUCCESS) {
        std::printf("Interface ownership: registry query failed: 0x%08X\n",
                    static_cast<unsigned>(result));
        return;
    }

    bool found[7] = {};
    io_service_t service = IO_OBJECT_NULL;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        if (isMbox2(service)) {
            uint64_t number = 0;
            if (numberProperty(service, CFSTR("bInterfaceNumber"), number) &&
                number < 7) {
                found[number] = true;
                const std::string owner =
                    stringProperty(service, CFSTR("UsbExclusiveOwner"));
                if (owner.empty()) {
                    std::printf("  Interface %llu: UsbExclusiveOwner not published\n",
                                static_cast<unsigned long long>(number));
                } else {
                    std::printf("  Interface %llu: %s\n",
                                static_cast<unsigned long long>(number),
                                owner.c_str());
                }
            }
        }
        IOObjectRelease(service);
    }
    IOObjectRelease(iterator);

    for (uint64_t number : {2ULL, 4ULL, 5ULL, 6ULL}) {
        if (!found[number]) {
            std::printf("  Interface %llu: no matching IOUSBHostInterface service found\n",
                        static_cast<unsigned long long>(number));
        }
    }
}

IOReturn openAndCloseDeviceOnly(io_service_t service) {
    // These UUIDs match the IOUSBLib device-interface version already used
    // by the project's existing Mbox 2 diagnostic bridge.
    CFUUIDRef userClientType =
        makeUUID("9DC7B780-9EC0-11D4-A54F-000A27052861");
    CFUUIDRef interfaceType =
        makeUUID("152FC496-4891-11D5-9D52-000A27801E86");
    CFUUIDRef pluginType =
        makeUUID("C244E858-109C-11D4-91D4-0050E4C6426F");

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

    IOUSBDeviceInterface182 **device = nullptr;
    HRESULT query = (*plugin)->QueryInterface(
        plugin, CFUUIDGetUUIDBytes(interfaceType),
        reinterpret_cast<LPVOID *>(&device));
    IODestroyPlugInInterface(plugin);
    CFRelease(interfaceType);

    if (query != S_OK || !device) {
        return static_cast<IOReturn>(query);
    }

    result = (*device)->USBDeviceOpen(device);
    if (result == kIOReturnSuccess) {
        const IOReturn closeResult = (*device)->USBDeviceClose(device);
        if (closeResult != kIOReturnSuccess) result = closeResult;
    }

    (*device)->Release(device);
    return result;
}
} // namespace

int main() {
    std::puts("Mbox 2 — read-only USB ownership and device-open probe");
    std::puts("Target: Digidesign VID 0x0DBA / PID 0x3000");
    std::puts("No interface is opened; no USB request or configuration change is sent.");
    std::puts("");

    reportInterfaceOwners();

    CFMutableDictionaryRef matching = IOServiceMatching("IOUSBDevice");
    if (!matching) {
        std::puts("Device open: unable to create matching dictionary.");
        return 2;
    }

    io_iterator_t iterator = IO_OBJECT_NULL;
    kern_return_t result = IOServiceGetMatchingServices(
        kIOMainPortDefault, matching, &iterator);
    if (result != KERN_SUCCESS) {
        std::printf("Device search failed: 0x%08X\n",
                    static_cast<unsigned>(result));
        return 2;
    }

    io_service_t deviceService = IO_OBJECT_NULL;
    io_service_t mboxService = IO_OBJECT_NULL;
    while ((deviceService = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        if (isMbox2(deviceService)) {
            mboxService = deviceService;
            break;
        }
        IOObjectRelease(deviceService);
    }
    IOObjectRelease(iterator);

    if (!mboxService) {
        std::puts("Mbox 2 device: not found.");
        return 1;
    }

    uint64_t location = 0;
    if (numberProperty(mboxService, CFSTR("locationID"), location)) {
        std::printf("Device locationID: 0x%08llX\n",
                    static_cast<unsigned long long>(location));
    }

    std::puts("Testing ordinary USBDeviceOpen, then immediate USBDeviceClose...");
    const IOReturn openResult = openAndCloseDeviceOnly(mboxService);
    IOObjectRelease(mboxService);

    std::printf("Device-level open/close result: 0x%08X\n",
                static_cast<unsigned>(openResult));
    if (openResult == kIOReturnSuccess) {
        std::puts("RESULT: ordinary device-level open/close succeeded.");
        std::puts("This does not claim or release interfaces 2, 4, or 5.");
        return 0;
    }

    std::puts("RESULT: device-level open/close did not succeed.");
    std::puts("No seize, retry, interface open, reset, or service action was attempted.");
    return 3;
}
