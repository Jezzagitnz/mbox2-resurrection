// Isolated Mbox 2 ordinary interface-open/close diagnostic.
// Acquires interface services 2 and 4, attempts ordinary USBInterfaceOpen,
// and immediately closes any successful open. It performs no USB requests,
// configuration/alternate-setting changes, endpoint I/O, or daemon signaling.

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

namespace {
constexpr uint16_t kVID = 0x0DBA;
constexpr uint16_t kPID = 0x3000;
constexpr const char *kDeviceUser =
    "9DC7B780-9EC0-11D4-A54F-000A27052861";
constexpr const char *kDeviceInterface =
    "5C8187D0-9EF3-11D4-8B45-000A27052861";
constexpr const char *kInterfaceUser =
    "2D9786C6-9EF3-11D4-AD51-000A27052861";
constexpr const char *kInterfaceInterface =
    "6C0D38C3-B093-4EA7-809B-09FB5DDDAC16";
constexpr const char *kPlugin =
    "C244E858-109C-11D4-91D4-0050E4C6426F";

std::string logPath;

void log(const std::string &s) {
  std::ofstream f(logPath, std::ios::app);
  f << s << "\n";
  f.flush();
}

CFUUIDRef uuid(const char *s) {
  CFStringRef str = CFStringCreateWithCString(
      kCFAllocatorDefault, s, kCFStringEncodingASCII);
  if (!str) return nullptr;
  CFUUIDRef result = CFUUIDCreateFromString(kCFAllocatorDefault, str);
  CFRelease(str);
  return result;
}

void *query(io_service_t service, const char *userID,
            const char *interfaceID, const std::string &label) {
  CFUUIDRef user = uuid(userID);
  CFUUIDRef iid = uuid(interfaceID);
  CFUUIDRef pluginID = uuid(kPlugin);
  if (!user || !iid || !pluginID) {
    log(label + ": UUID parsing failed");
    if (user) CFRelease(user);
    if (iid) CFRelease(iid);
    if (pluginID) CFRelease(pluginID);
    return nullptr;
  }

  IOCFPlugInInterface **plugin = nullptr;
  SInt32 score = 0;
  IOReturn r = IOCreatePlugInInterfaceForService(
      service, user, pluginID, &plugin, &score);
  log(label + ": IOCreatePlugInInterfaceForService=" +
      std::to_string(static_cast<unsigned>(r)) +
      ", score=" + std::to_string(score) +
      ", plugin=" + (plugin ? "non-null" : "null"));
  CFRelease(user);
  CFRelease(pluginID);
  if (r != kIOReturnSuccess || !plugin) {
    CFRelease(iid);
    return nullptr;
  }

  LPVOID out = nullptr;
  HRESULT h = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(iid), &out);
  log(label + ": QueryInterface HRESULT=" +
      std::to_string(static_cast<long long>(h)) +
      ", result=" + (out ? "non-null" : "null"));
  IODestroyPlugInInterface(plugin);
  CFRelease(iid);
  return h == S_OK ? out : nullptr;
}

bool number(io_service_t service, CFStringRef key, uint64_t &value) {
  CFTypeRef p = IORegistryEntryCreateCFProperty(
      service, key, kCFAllocatorDefault, 0);
  if (!p) return false;
  int64_t n = 0;
  bool ok = CFGetTypeID(p) == CFNumberGetTypeID() &&
      CFNumberGetValue(static_cast<CFNumberRef>(p),
                       kCFNumberSInt64Type, &n) && n >= 0;
  if (ok) value = static_cast<uint64_t>(n);
  CFRelease(p);
  return ok;
}

io_service_t findDevice() {
  CFMutableDictionaryRef match = IOServiceMatching("IOUSBDevice");
  if (!match) return IO_OBJECT_NULL;
  io_iterator_t it = IO_OBJECT_NULL;
  IOReturn r = IOServiceGetMatchingServices(
      kIOMainPortDefault, match, &it);
  if (r != kIOReturnSuccess) {
    log("IOServiceGetMatchingServices=" +
        std::to_string(static_cast<unsigned>(r)));
    return IO_OBJECT_NULL;
  }
  io_service_t found = IO_OBJECT_NULL;
  io_service_t candidate = IO_OBJECT_NULL;
  while ((candidate = IOIteratorNext(it)) != IO_OBJECT_NULL) {
    uint64_t vid = 0, pid = 0;
    if (number(candidate, CFSTR("idVendor"), vid) &&
        number(candidate, CFSTR("idProduct"), pid) &&
        vid == kVID && pid == kPID) {
      found = candidate;
      break;
    }
    IOObjectRelease(candidate);
  }
  IOObjectRelease(it);
  if (found == IO_OBJECT_NULL) log("standard Mbox 2 not found");
  return found;
}

int openCloseInterface(IOUSBDeviceInterface100 **device,
                       uint64_t wanted) {
  IOUSBFindInterfaceRequest request = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
  io_iterator_t it = IO_OBJECT_NULL;
  IOReturn r = (*device)->CreateInterfaceIterator(device, &request, &it);
  log("interface " + std::to_string(wanted) +
      ": CreateInterfaceIterator=" +
      std::to_string(static_cast<unsigned>(r)));
  if (r != kIOReturnSuccess) return 1;

  io_service_t service = IO_OBJECT_NULL;
  IOUSBInterfaceInterface500 **iface = nullptr;
  while ((service = IOIteratorNext(it)) != IO_OBJECT_NULL) {
    uint64_t n = 0;
    if (number(service, CFSTR("bInterfaceNumber"), n) && n == wanted) {
      iface = reinterpret_cast<IOUSBInterfaceInterface500 **>(
          query(service, kInterfaceUser, kInterfaceInterface,
                "interface " + std::to_string(wanted)));
      IOObjectRelease(service);
      break;
    }
    IOObjectRelease(service);
  }
  IOObjectRelease(it);
  if (!iface) {
    log("interface " + std::to_string(wanted) +
        ": service or interface object unavailable");
    return 2;
  }

  r = (*iface)->USBInterfaceOpen(iface);
  log("interface " + std::to_string(wanted) +
      ": USBInterfaceOpen=" + std::to_string(static_cast<unsigned>(r)));
  if (r != kIOReturnSuccess) {
    (*iface)->Release(iface);
    return 3;
  }

  r = (*iface)->USBInterfaceClose(iface);
  log("interface " + std::to_string(wanted) +
      ": USBInterfaceClose=" + std::to_string(static_cast<unsigned>(r)));
  (*iface)->Release(iface);
  if (r != kIOReturnSuccess) return 4;
  log("interface " + std::to_string(wanted) +
      ": ordinary open and close passed");
  return 0;
}
}  // namespace

int main(int argc, char **argv) {
  if (argc != 3 || std::string(argv[1]) != "--out") {
    std::fprintf(stderr, "Usage: %s --out DIRECTORY\n", argv[0]);
    return 64;
  }
  logPath = std::string(argv[2]) + "/interface-open-close-diagnostic.log";
  log("interface-open-close diagnostic started");

  io_service_t service = findDevice();
  if (service == IO_OBJECT_NULL) return 2;
  auto *device = reinterpret_cast<IOUSBDeviceInterface100 **>(
      query(service, kDeviceUser, kDeviceInterface, "device"));
  IOObjectRelease(service);
  if (!device) return 3;

  IOReturn r = (*device)->USBDeviceOpen(device);
  log("USBDeviceOpen=" + std::to_string(static_cast<unsigned>(r)));
  if (r != kIOReturnSuccess) {
    (*device)->Release(device);
    return 4;
  }

  int result2 = openCloseInterface(device, 2);
  int result4 = result2 == 0 ? openCloseInterface(device, 4) : 5;

  IOReturn closeResult = (*device)->USBDeviceClose(device);
  log("USBDeviceClose=" +
      std::to_string(static_cast<unsigned>(closeResult)));
  (*device)->Release(device);

  if (result2 != 0) {
    log("FAIL: interface 2 ordinary open/close failed; interface 4 not attempted");
    return 10 + result2;
  }
  if (result4 != 0) {
    log("FAIL: interface 4 ordinary open/close failed");
    return 20 + result4;
  }
  if (closeResult != kIOReturnSuccess) return 30;
  log("PASS: interfaces 2 and 4 each opened and closed; no USB requests performed");
  return 0;
}
