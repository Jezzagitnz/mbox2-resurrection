#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#include <cstdint>
#include <cstdio>

namespace {
constexpr uint64_t kVendorID = 0x0DBA;
constexpr uint64_t kProductID = 0x3000;
constexpr uint64_t kInterfaces[] = {2, 4, 5, 6};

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

bool isMbox2Interface(io_service_t service) {
    uint64_t vendor = 0, product = 0;
    return numberProperty(service, CFSTR("idVendor"), vendor) &&
           numberProperty(service, CFSTR("idProduct"), product) &&
           vendor == kVendorID && product == kProductID;
}

void printOwner(io_service_t service, uint64_t number) {
    CFTypeRef owner = IORegistryEntryCreateCFProperty(
        service, CFSTR("UsbExclusiveOwner"), kCFAllocatorDefault, 0);
    if (!owner) {
        std::printf("Interface %llu: UsbExclusiveOwner property absent\n",
                    static_cast<unsigned long long>(number));
        return;
    }

    if (CFGetTypeID(owner) == CFStringGetTypeID()) {
        char buffer[512] = {};
        if (CFStringGetCString(static_cast<CFStringRef>(owner), buffer,
                               sizeof(buffer), kCFStringEncodingUTF8)) {
            std::printf("Interface %llu: %s\n",
                        static_cast<unsigned long long>(number), buffer);
        } else {
            std::printf("Interface %llu: owner property present (unreadable string)\n",
                        static_cast<unsigned long long>(number));
        }
    } else {
        std::printf("Interface %llu: owner property present (non-string type)\n",
                    static_cast<unsigned long long>(number));
    }
    CFRelease(owner);
}
} // namespace

int main() {
    std::puts("Mbox 2 — READ-ONLY USB interface ownership inventory");
    std::puts("Target: Digidesign VID 0x0DBA / PID 0x3000");
    std::puts("Reads IORegistry properties only.");
    std::puts("No USBDeviceOpen, interface open, USB request, or device change is performed.");
    std::puts("");

    CFMutableDictionaryRef matching = IOServiceMatching("IOUSBHostInterface");
    if (!matching) {
        std::puts("Unable to create IOUSBHostInterface matching dictionary.");
        return 2;
    }

    io_iterator_t iterator = IO_OBJECT_NULL;
    kern_return_t result = IOServiceGetMatchingServices(
        kIOMainPortDefault, matching, &iterator);
    if (result != KERN_SUCCESS) {
        std::printf("IORegistry query failed: 0x%08X\n",
                    static_cast<unsigned>(result));
        return 2;
    }

    bool found[7] = {};
    io_service_t service = IO_OBJECT_NULL;
    while ((service = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
        if (isMbox2Interface(service)) {
            uint64_t number = 0;
            if (numberProperty(service, CFSTR("bInterfaceNumber"), number) &&
                number < 7) {
                found[number] = true;
                printOwner(service, number);
            }
        }
        IOObjectRelease(service);
    }
    IOObjectRelease(iterator);

    for (uint64_t number : kInterfaces) {
        if (!found[number]) {
            std::printf("Interface %llu: no matching IOUSBHostInterface service found\n",
                        static_cast<unsigned long long>(number));
        }
    }
    return 0;
}
