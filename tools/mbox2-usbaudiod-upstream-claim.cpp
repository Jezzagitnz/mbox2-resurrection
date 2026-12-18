// Mbox 2 upstream-faithful interface handover claimant.
// Reacquires fresh IOUSB interface objects on every attempt and consults
// IORegistry ownership before calling USBInterfaceOpen.
// Deliberately omits vendor requests, SetConfiguration, alternate settings,
// endpoint I/O, and all daemon signalling. The coordinator owns signalling.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <string>
#include <thread>

namespace {
constexpr uint16_t kVID = 0x0DBA;
constexpr uint16_t kPID = 0x3000;
constexpr const char *kDeviceUser = "9DC7B780-9EC0-11D4-A54F-000A27052861";
constexpr const char *kDeviceIface = "5C8187D0-9EF3-11D4-8B45-000A27052861";
constexpr const char *kInterfaceUser = "2D9786C6-9EF3-11D4-AD51-000A27052861";
constexpr const char *kInterfaceIface = "6C0D38C3-B093-4EA7-809B-09FB5DDDAC16";
constexpr const char *kPlugin = "C244E858-109C-11D4-91D4-0050E4C6426F";
using Clock = std::chrono::steady_clock;

void append(const std::string &path, const std::string &line) {
  std::ofstream f(path, std::ios::app);
  f << line << "\n";
  f.flush();
}
void atomicWrite(const std::string &path, const std::string &value) {
  const std::string tmp = path + ".tmp";
  { std::ofstream f(tmp); f << value << "\n"; f.flush(); }
  std::rename(tmp.c_str(), path.c_str());
}
CFUUIDRef uuid(const char *s) {
  CFStringRef str = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingASCII);
  if (!str) return nullptr;
  CFUUIDRef result = CFUUIDCreateFromString(kCFAllocatorDefault, str);
  CFRelease(str);
  return result;
}
bool numberProperty(io_service_t service, CFStringRef key, uint64_t &value) {
  CFTypeRef p = IORegistryEntryCreateCFProperty(service, key, kCFAllocatorDefault, 0);
  if (!p) return false;
  int64_t n = 0;
  const bool ok = CFGetTypeID(p) == CFNumberGetTypeID() &&
                  CFNumberGetValue((CFNumberRef)p, kCFNumberSInt64Type, &n) && n >= 0;
  if (ok) value = static_cast<uint64_t>(n);
  CFRelease(p);
  return ok;
}
bool isTarget(io_service_t service) {
  uint64_t vid = 0, pid = 0;
  return numberProperty(service, CFSTR("idVendor"), vid) &&
         numberProperty(service, CFSTR("idProduct"), pid) &&
         vid == kVID && pid == kPID;
}
void *queryInterface(io_service_t service, const char *userType,
                     const char *interfaceType, const std::string &label,
                     const std::string &logPath) {
  CFUUIDRef user = uuid(userType), iface = uuid(interfaceType), pluginID = uuid(kPlugin);
  if (!user || !iface || !pluginID) {
    append(logPath, label + ": UUID creation failed");
    if (user) CFRelease(user);
    if (iface) CFRelease(iface);
    if (pluginID) CFRelease(pluginID);
    return nullptr;
  }
  IOCFPlugInInterface **plugin = nullptr;
  SInt32 score = 0;
  IOReturn r = IOCreatePlugInInterfaceForService(service, user, pluginID, &plugin, &score);
  CFRelease(user);
  CFRelease(pluginID);
  if (r != kIOReturnSuccess || !plugin) {
    append(logPath, label + ": IOCreatePlugInInterfaceForService=" +
                    std::to_string(static_cast<unsigned>(r)));
    CFRelease(iface);
    return nullptr;
  }
  LPVOID out = nullptr;
  HRESULT h = (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(iface), &out);
  IODestroyPlugInInterface(plugin);
  CFRelease(iface);
  if (h != S_OK || !out) {
    append(logPath, label + ": QueryInterface HRESULT=" +
                    std::to_string(static_cast<long long>(h)));
    return nullptr;
  }
  return out;
}
IOUSBDeviceInterface100 **findAndOpenDevice(const std::string &logPath) {
  CFMutableDictionaryRef match = IOServiceMatching("IOUSBDevice");
  if (!match) return nullptr;
  io_iterator_t devices = IO_OBJECT_NULL;
  IOReturn r = IOServiceGetMatchingServices(kIOMainPortDefault, match, &devices);
  if (r != KERN_SUCCESS) {
    append(logPath, "IOServiceGetMatchingServices=" + std::to_string(static_cast<unsigned>(r)));
    return nullptr;
  }
  io_service_t service = IO_OBJECT_NULL;
  while ((service = IOIteratorNext(devices)) != IO_OBJECT_NULL) {
    if (isTarget(service)) break;
    IOObjectRelease(service);
    service = IO_OBJECT_NULL;
  }
  IOObjectRelease(devices);
  if (service == IO_OBJECT_NULL) {
    append(logPath, "standard Mbox 2 0x0DBA:0x3000 not found");
    return nullptr;
  }
  auto *device = reinterpret_cast<IOUSBDeviceInterface100 **>(
      queryInterface(service, kDeviceUser, kDeviceIface, "device", logPath));
  IOObjectRelease(service);
  if (!device) return nullptr;
  r = (*device)->USBDeviceOpen(device);
  append(logPath, "USBDeviceOpen=" + std::to_string(static_cast<unsigned>(r)));
  if (r != kIOReturnSuccess) {
    (*device)->Release(device);
    return nullptr;
  }
  return device;
}

// Returns 1 if a usbaudiod child is present, 0 if not, -1 if the interface
// service could not be inspected.
int heldByUsbaudiod(io_service_t interfaceService) {
  io_iterator_t children = IO_OBJECT_NULL;
  IOReturn r = IORegistryEntryGetChildIterator(interfaceService, kIOServicePlane, &children);
  if (r != KERN_SUCCESS) return -1;
  int held = 0;
  io_service_t child = IO_OBJECT_NULL;
  while ((child = IOIteratorNext(children)) != IO_OBJECT_NULL) {
    io_name_t name = {};
    if (IORegistryEntryGetName(child, name) == KERN_SUCCESS &&
        std::string(name).compare(0, 9, "usbaudiod") == 0) held = 1;
    IOObjectRelease(child);
  }
  IOObjectRelease(children);
  return held;
}

// Every call creates a new interface iterator, obtains the current service,
// checks its ownership, creates a fresh plugin/interface object, then attempts
// an ordinary open. A successful returned handle remains open for the caller.
IOUSBInterfaceInterface500 **tryOpenFresh(IOUSBDeviceInterface100 **device,
                                          int wanted, int *ownerState,
                                          IOReturn *openError,
                                          const std::string &logPath) {
  if (ownerState) *ownerState = -1;
  if (openError) *openError = kIOReturnNotFound;
  IOUSBFindInterfaceRequest request = {
    kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare,
    kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare
  };
  io_iterator_t interfaces = IO_OBJECT_NULL;
  IOReturn r = (*device)->CreateInterfaceIterator(device, &request, &interfaces);
  if (r != KERN_SUCCESS) {
    if (openError) *openError = r;
    return nullptr;
  }
  IOUSBInterfaceInterface500 **result = nullptr;
  io_service_t service = IO_OBJECT_NULL;
  while ((service = IOIteratorNext(interfaces)) != IO_OBJECT_NULL) {
    uint64_t number = 0;
    if (!numberProperty(service, CFSTR("bInterfaceNumber"), number) ||
        number != static_cast<uint64_t>(wanted)) {
      IOObjectRelease(service);
      continue;
    }
    const int held = heldByUsbaudiod(service);
    if (ownerState) *ownerState = held;
    if (held != 0) {
      IOObjectRelease(service);
      break;
    }
    auto *iface = reinterpret_cast<IOUSBInterfaceInterface500 **>(
        queryInterface(service, kInterfaceUser, kInterfaceIface,
                       "interface " + std::to_string(wanted), logPath));
    IOObjectRelease(service);
    if (!iface) break;
    r = (*iface)->USBInterfaceOpen(iface);
    if (openError) *openError = r;
    if (r == kIOReturnSuccess) result = iface;
    else (*iface)->Release(iface);
    break;
  }
  IOObjectRelease(interfaces);
  return result;
}
void closeInterface(IOUSBInterfaceInterface500 **&iface, int number,
                    const std::string &logPath) {
  if (!iface) return;
  IOReturn r = (*iface)->USBInterfaceClose(iface);
  append(logPath, "interface " + std::to_string(number) +
                  " USBInterfaceClose=" + std::to_string(static_cast<unsigned>(r)));
  (*iface)->Release(iface);
  iface = nullptr;
}
}

int main(int argc, char **argv) {
  if (argc != 5 || std::string(argv[1]) != "--out" ||
      std::string(argv[3]) != "--seconds") {
    std::fprintf(stderr, "Usage: %s --out DIRECTORY --seconds N\n", argv[0]);
    return 64;
  }
  const std::string out = argv[2];
  char *end = nullptr;
  const long seconds = std::strtol(argv[4], &end, 10);
  if (!end || *end != '\0' || seconds < 1 || seconds > 20) return 64;
  const std::string logPath = out + "/claimant-events.log";
  append(logPath, "upstream-faithful claimant started");
  append(logPath, "policy: registry ownership check + fresh interface object per attempt");
  append(logPath, "policy: no vendor requests, SetConfiguration, alternate settings, endpoint I/O, or daemon signalling");

  auto *device = findAndOpenDevice(logPath);
  if (!device) {
    atomicWrite(out + "/CLAIM_RESULT", "DEVICE_SESSION_NOT_READY");
    return 4;
  }

  // Upstream-style pre-signal warm-up: test ordinary access, but release any
  // successful handle immediately so the coordinator can begin the handover.
  const auto warmDeadline = Clock::now() + std::chrono::seconds(3);
  while (Clock::now() < warmDeadline) {
    for (int n : {2, 4}) {
      int owner = -1;
      IOReturn error = kIOReturnNotFound;
      auto *iface = tryOpenFresh(device, n, &owner, &error, logPath);
      if (iface) {
        append(logPath, "pre-signal interface " + std::to_string(n) + " opened; closing warm-up handle");
        IOReturn closed = (*iface)->USBInterfaceClose(iface);
        (*iface)->Release(iface);
        if (closed != kIOReturnSuccess) {
          append(logPath, "pre-signal close failed=" + std::to_string(static_cast<unsigned>(closed)));
          atomicWrite(out + "/CLAIM_RESULT", "INTERFACE_CLOSE_FAILED");
          (*device)->USBDeviceClose(device);
          (*device)->Release(device);
          return 7;
        }
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  atomicWrite(out + "/CLAIMANT_READY", "ready");
  append(logPath, "pre-signal warm-up complete; waiting for SIGNAL_SENT marker");

  bool signalSeen = false;
  const auto signalWaitDeadline = Clock::now() + std::chrono::seconds(10);
  while (!signalSeen && Clock::now() < signalWaitDeadline) {
    std::ifstream marker(out + "/SIGNAL_SENT");
    signalSeen = marker.good();
    if (!signalSeen) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  if (!signalSeen) {
    atomicWrite(out + "/CLAIM_RESULT", "NO_SIGNAL_MARKER");
    (*device)->USBDeviceClose(device);
    (*device)->Release(device);
    return 5;
  }

  IOUSBInterfaceInterface500 **interface2 = nullptr;
  IOUSBInterfaceInterface500 **interface4 = nullptr;
  const auto start = Clock::now();
  const auto deadline = start + std::chrono::seconds(seconds);
  auto lastLog = start - std::chrono::seconds(1);
  int lastOwner2 = -9, lastOwner4 = -9;
  IOReturn lastError2 = kIOReturnSuccess, lastError4 = kIOReturnSuccess;

  while (Clock::now() < deadline && (!interface2 || !interface4)) {
    if (!interface2) {
      int owner = -1;
      IOReturn error = kIOReturnNotFound;
      interface2 = tryOpenFresh(device, 2, &owner, &error, logPath);
      lastOwner2 = owner;
      lastError2 = error;
      if (interface2) append(logPath, "interface 2 acquired with a fresh interface object");
    }
    if (!interface4) {
      int owner = -1;
      IOReturn error = kIOReturnNotFound;
      interface4 = tryOpenFresh(device, 4, &owner, &error, logPath);
      lastOwner4 = owner;
      lastError4 = error;
      if (interface4) append(logPath, "interface 4 acquired with a fresh interface object");
    }
    if (interface2 && interface4) break;
    if (Clock::now() - lastLog >= std::chrono::milliseconds(250)) {
      append(logPath, "retry status: iface2 owner=" + std::to_string(lastOwner2) +
                      " openError=" + std::to_string(static_cast<unsigned>(lastError2)) +
                      "; iface4 owner=" + std::to_string(lastOwner4) +
                      " openError=" + std::to_string(static_cast<unsigned>(lastError4)));
      lastLog = Clock::now();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  const bool got2 = interface2 != nullptr;
  const bool got4 = interface4 != nullptr;
  if (got2 && got4) {
    append(logPath, "both interfaces held open simultaneously; releasing diagnostic claims");
    atomicWrite(out + "/CLAIM_RESULT", "BOTH_INTERFACES_OPENED");
  } else if (got2) {
    atomicWrite(out + "/CLAIM_RESULT", "ONLY_INTERFACE_2_OPENED");
  } else if (got4) {
    atomicWrite(out + "/CLAIM_RESULT", "ONLY_INTERFACE_4_OPENED");
  } else {
    atomicWrite(out + "/CLAIM_RESULT", "NO_INTERFACE_OPENED");
  }

  closeInterface(interface2, 2, logPath);
  closeInterface(interface4, 4, logPath);
  IOReturn deviceClose = (*device)->USBDeviceClose(device);
  append(logPath, "USBDeviceClose=" + std::to_string(static_cast<unsigned>(deviceClose)));
  (*device)->Release(device);
  append(logPath, "claimant finished; no USB requests or configuration changes were made");
  return got2 && got4 ? 0 : 6;
}
