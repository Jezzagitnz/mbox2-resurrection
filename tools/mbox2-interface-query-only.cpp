// Read-only Mbox 2 interface-service resolution diagnostic.
// Opens an ordinary USB device session only because IOKit requires it for
// CreateInterfaceIterator. Enumerates interface services 2 and 4 and obtains
// their COM interfaces, then releases them. It does NOT call
// USBInterfaceOpen, send USB requests, set configuration/alternate settings,
// perform endpoint I/O, or signal/restart usbaudiod.

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {
constexpr uint16_t kVendorID = 0x0DBA;
constexpr uint16_t kProductID = 0x3000;

constexpr const char *kDeviceUserClientUUID =
    "9DC7B780-9EC0-11D4-A54F-000A27052861";
constexpr const char *kDeviceInterfaceUUID =
    "5C8187D0-9EF3-11D4-8B45-000A27052861";
constexpr const char *kInterfaceUserClientUUID =
    "2D9786C6-9EF3-11D4-AD51-000A27052861";
constexpr const char *kInterfaceInterfaceUUID =
    "6C0D38C3-B093-4EA7-809B-09FB5DDDAC16";
constexpr const char *kPluginUUID =
    "C244E858-109C-11D4-91D4-0050E4C6426F";

std::string gLogPath;

void logLine(const std::string &line) {
  std::ofstream out(gLogPath, std::ios::app);
  out << line << "\n";
  out.flush();
}

CFUUIDRef uuidFromString(const char *value) {
  CFStringRef string =
      CFStringCreateWithCString(kCFAllocatorDefault, value, kCFStringEncodingASCII);
  if (!string) return nullptr;
  CFUUIDRef uuid = CFUUIDCreateFromString(kCFAllocatorDefault, string);
  CFRelease(string);
  return uuid;
}

void *queryInterface(io_service_t service,
                     const char *userClientUUID,
                     const char *interfaceUUID,
                     const std::string &label) {
  CFUUIDRef user = uuidFromString(userClientUUID);
  CFUUIDRef interfaceID = uuidFromString(interfaceUUID);
  CFUUIDRef pluginID = uuidFromString(kPluginUUID);

  if (!user || !interfaceID || !pluginID) {
    logLine(label + ": UUID parsing failed");
    if (user) CFRelease(user);
    if (interfaceID) CFRelease(interfaceID);
    if (pluginID) CFRelease(pluginID);
    return nullptr;
  }

  IOCFPlugInInterface **plugin = nullptr;
  SInt32 score = 0;
  const IOReturn createResult =
      IOCreatePlugInInterfaceForService(service, user, pluginID, &plugin, &score);

  logLine(label + ": IOCreatePlugInInterfaceForService=" +
          std::to_string(static_cast<unsigned>(createResult)) +
          ", score=" + std::to_string(score) +
          ", plugin=" + (plugin ? "non-null" : "null"));

  CFRelease(user);
  CFRelease(pluginID);

  if (createResult != kIOReturnSuccess || !plugin) {
    CFRelease(interfaceID);
    return nullptr;
  }

  LPVOID result = nullptr;
  const HRESULT queryResult =
      (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(interfaceID), &result);

  logLine(label + ": QueryInterface HRESULT=" +
          std::to_string(static_cast<long long>(queryResult)) +
          ", result=" + (result ? "non-null" : "null"));

  IODestroyPlugInInterface(plugin);
  CFRelease(interfaceID);

  return queryResult == S_OK ? result : nullptr;
}

bool readRegistryNumber(io_service_t service, CFStringRef key, uint64_t &value) {
  CFTypeRef property =
      IORegistryEntryCreateCFProperty(service, key, kCFAllocatorDefault, 0);
  if (!property) return false;

  int64_t number = 0;
  const bool valid =
      CFGetTypeID(property) == CFNumberGetTypeID() &&
      CFNumberGetValue(static_cast<CFNumberRef>(property),
                       kCFNumberSInt64Type, &number) &&
      number >= 0;
  if (valid) value = static_cast<uint64_t>(number);
  CFRelease(property);
  return valid;
}

bool isTargetDevice(io_service_t service) {
  uint64_t vendor = 0;
  uint64_t product = 0;
  return readRegistryNumber(service, CFSTR("idVendor"), vendor) &&
         readRegistryNumber(service, CFSTR("idProduct"), product) &&
         vendor == kVendorID && product == kProductID;
}

io_service_t findTargetDevice() {
  CFMutableDictionaryRef matching = IOServiceMatching("IOUSBDevice");
  if (!matching) {
    logLine("IOServiceMatching(IOUSBDevice) failed");
    return IO_OBJECT_NULL;
  }

  io_iterator_t iterator = IO_OBJECT_NULL;
  const IOReturn result =
      IOServiceGetMatchingServices(kIOMainPortDefault, matching, &iterator);
  if (result != kIOReturnSuccess) {
    logLine("IOServiceGetMatchingServices=" +
            std::to_string(static_cast<unsigned>(result)));
    return IO_OBJECT_NULL;
  }

  io_service_t device = IO_OBJECT_NULL;
  io_service_t candidate = IO_OBJECT_NULL;
  while ((candidate = IOIteratorNext(iterator)) != IO_OBJECT_NULL) {
    if (isTargetDevice(candidate)) {
      device = candidate;
      break;
    }
    IOObjectRelease(candidate);
  }

  IOObjectRelease(iterator);
  if (device == IO_OBJECT_NULL) logLine("standard Mbox 2 (0x0DBA:0x3000) not found");
  return device;
}

struct InterfaceResult {
  bool serviceFound = false;
  bool querySucceeded = false;
};

InterfaceResult inspectInterface(io_service_t service, uint64_t number) {
  InterfaceResult result;
  result.serviceFound = true;
  const std::string label = "interface " + std::to_string(number);

  void *raw = queryInterface(service, kInterfaceUserClientUUID,
                             kInterfaceInterfaceUUID, label);
  if (!raw) {
    logLine(label + ": interface QueryInterface failed");
    return result;
  }

  auto *interface =
      reinterpret_cast<IOUSBInterfaceInterface500 **>(raw);
  result.querySucceeded = true;
  logLine(label + ": interface object acquired; no USBInterfaceOpen performed");

  (*interface)->Release(interface);
  logLine(label + ": interface object released");
  return result;
}

int runDiagnostic() {
  io_service_t service = findTargetDevice();
  if (service == IO_OBJECT_NULL) return 2;

  auto *device = reinterpret_cast<IOUSBDeviceInterface100 **>(
      queryInterface(service, kDeviceUserClientUUID,
                     kDeviceInterfaceUUID, "device"));
  IOObjectRelease(service);

  if (!device) {
    logLine("device QueryInterface failed");
    return 3;
  }

  const IOReturn openResult = (*device)->USBDeviceOpen(device);
  logLine("USBDeviceOpen=" +
          std::to_string(static_cast<unsigned>(openResult)));
  if (openResult != kIOReturnSuccess) {
    (*device)->Release(device);
    return 4;
  }

  IOUSBFindInterfaceRequest request = {
      0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF
  };
  io_iterator_t interfaces = IO_OBJECT_NULL;
  const IOReturn iteratorResult =
      (*device)->CreateInterfaceIterator(device, &request, &interfaces);
  logLine("CreateInterfaceIterator=" +
          std::to_string(static_cast<unsigned>(iteratorResult)));

  InterfaceResult interface2;
  InterfaceResult interface4;
  unsigned interfaceServicesSeen = 0;

  if (iteratorResult == kIOReturnSuccess) {
    io_service_t interfaceService = IO_OBJECT_NULL;
    while ((interfaceService = IOIteratorNext(interfaces)) != IO_OBJECT_NULL) {
      ++interfaceServicesSeen;
      uint64_t number = 0;
      if (readRegistryNumber(interfaceService, CFSTR("bInterfaceNumber"), number)) {
        logLine("enumerated interface service: bInterfaceNumber=" +
                std::to_string(number));
        if (number == 2) interface2 = inspectInterface(interfaceService, number);
        if (number == 4) interface4 = inspectInterface(interfaceService, number);
      } else {
        logLine("enumerated interface service without readable bInterfaceNumber");
      }
      IOObjectRelease(interfaceService);
    }
    IOObjectRelease(interfaces);
  }

  logLine("interface services enumerated=" +
          std::to_string(interfaceServicesSeen));
  logLine("interface 2: service=" +
          std::string(interface2.serviceFound ? "found" : "missing") +
          ", QueryInterface=" +
          std::string(interface2.querySucceeded ? "passed" : "not-passed"));
  logLine("interface 4: service=" +
          std::string(interface4.serviceFound ? "found" : "missing") +
          ", QueryInterface=" +
          std::string(interface4.querySucceeded ? "passed" : "not-passed"));

  const IOReturn closeResult = (*device)->USBDeviceClose(device);
  logLine("USBDeviceClose=" +
          std::to_string(static_cast<unsigned>(closeResult)));
  (*device)->Release(device);

  if (iteratorResult != kIOReturnSuccess) return 5;
  if (!interface2.serviceFound || !interface4.serviceFound) return 6;
  if (!interface2.querySucceeded || !interface4.querySucceeded) return 7;
  if (closeResult != kIOReturnSuccess) return 8;

  logLine("PASS: interfaces 2 and 4 resolved and released; no interface opens or USB requests performed");
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  if (argc != 3 || std::string(argv[1]) != "--out") {
    std::fprintf(stderr, "Usage: %s --out DIRECTORY\n", argv[0]);
    return 64;
  }

  gLogPath = std::string(argv[2]) + "/interface-query-diagnostic.log";
  logLine("interface-query-only diagnostic started");
  return runDiagnostic();
}
