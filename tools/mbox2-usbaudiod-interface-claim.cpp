// Mbox 2 bounded ownership claimant.
// Opens only ordinary IOUSBLib interfaces 2 and 4; no seize, USB requests,
// configuration changes, alternate-setting changes, or endpoint I/O.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {
constexpr uint16_t kVID = 0x0DBA, kPID = 0x3000;
constexpr const char *kDeviceUser = "9DC7B780-9EC0-11D4-A54F-000A27052861";
constexpr const char *kDeviceIface = "5C8187D0-9EF3-11D4-8B45-000A27801E86";
constexpr const char *kInterfaceUser = "2D9786C6-9EF3-11D4-AD51-000A27052861";
constexpr const char *kInterfaceIface = "6C0D38C3-B093-4EA7-809B-09FB5DDDAC16";
constexpr const char *kPlugin = "C244E858-109C-11D4-91D4-0050E4C6426F";

CFUUIDRef uuid(const char *s) {
    CFStringRef str = CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingASCII);
    if (!str) return nullptr;
    CFUUIDRef u = CFUUIDCreateFromString(kCFAllocatorDefault, str);
    CFRelease(str);
    return u;
}
bool number(io_service_t s, CFStringRef key, uint64_t &v) {
    CFTypeRef p = IORegistryEntryCreateCFProperty(s, key, kCFAllocatorDefault, 0);
    if (!p) return false;
    bool ok = CFGetTypeID(p) == CFNumberGetTypeID() &&
        CFNumberGetValue((CFNumberRef)p, kCFNumberSInt64Type, (int64_t *)&v);
    CFRelease(p); return ok;
}
bool target(io_service_t s) {
    uint64_t a=0,b=0;
    return number(s, CFSTR("idVendor"), a) && number(s, CFSTR("idProduct"), b) && a==kVID && b==kPID;
}
io_service_t findDevice() {
    CFMutableDictionaryRef m = IOServiceMatching("IOUSBDevice");
    if (!m) return IO_OBJECT_NULL;
    io_iterator_t it=IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMainPortDefault,m,&it)!=KERN_SUCCESS) return IO_OBJECT_NULL;
    io_service_t found=IO_OBJECT_NULL, s=IO_OBJECT_NULL;
    while ((s=IOIteratorNext(it))!=IO_OBJECT_NULL) {
        if (target(s)) { found=s; break; }
        IOObjectRelease(s);
    }
    IOObjectRelease(it); return found;
}
void *query(io_service_t service, const char *user, const char *iface) {
    CFUUIDRef u=uuid(user), i=uuid(iface), p=uuid(kPlugin);
    if (!u || !i || !p) { if(u)CFRelease(u); if(i)CFRelease(i); if(p)CFRelease(p); return nullptr; }
    IOCFPlugInInterface **plugin=nullptr; SInt32 score=0;
    IOReturn r=IOCreatePlugInInterfaceForService(service,u,p,&plugin,&score);
    CFRelease(u); CFRelease(p);
    if (r!=kIOReturnSuccess || !plugin) { CFRelease(i); return nullptr; }
    LPVOID out=nullptr;
    HRESULT h=(*plugin)->QueryInterface(plugin,CFUUIDGetUUIDBytes(i),&out);
    IODestroyPlugInInterface(plugin); CFRelease(i);
    return h==S_OK ? out : nullptr;
}
struct Held { uint16_t number; IOUSBInterfaceInterface500 **iface; };
void status(const std::string &path, const std::string &value) {
    const std::string tmp=path+".tmp";
    { std::ofstream f(tmp); f<<value<<"\n"; f.flush(); }
    std::rename(tmp.c_str(),path.c_str());
}
}
int main(int argc,char **argv) {
    if(argc!=3 || std::string(argv[1])!="--status-file") {
        std::fprintf(stderr,"Usage: %s --status-file PATH\n",argv[0]); return 64;
    }
    const std::string statusPath=argv[2];
    io_service_t dev=findDevice();
    if(dev==IO_OBJECT_NULL) { status(statusPath,"DEVICE_NOT_FOUND"); return 1; }
    void *rawDev=query(dev,kDeviceUser,kDeviceIface);
    if(!rawDev) { IOObjectRelease(dev); status(statusPath,"DEVICE_INTERFACE_FAILED"); return 2; }
    auto device=(IOUSBDeviceInterface100 **)rawDev;
    io_iterator_t it=IO_OBJECT_NULL;
    IOReturn ir=(*device)->CreateInterfaceIterator(device,nullptr,&it);
    // A null request is not valid on all SDKs; use an explicit wildcard request.
    if(ir!=kIOReturnSuccess) {
        IOUSBFindInterfaceRequest req={0xFFFF,0xFFFF,0xFFFF,0xFFFF};
        ir=(*device)->CreateInterfaceIterator(device,&req,&it);
    }
    std::vector<Held> held;
    bool seen2=false,seen4=false;
    if(ir==kIOReturnSuccess) {
        io_service_t s=IO_OBJECT_NULL;
        while((s=IOIteratorNext(it))!=IO_OBJECT_NULL) {
            uint64_t n=0;
            if(number(s,CFSTR("bInterfaceNumber"),n) && (n==2 || n==4)) {
                if(n==2) seen2=true; else seen4=true;
                void *raw=query(s,kInterfaceUser,kInterfaceIface);
                if(raw) {
                    auto iface=(IOUSBInterfaceInterface500 **)raw;
                    IOReturn opened=(*iface)->USBInterfaceOpen(iface);
                    std::printf("interface %llu open: 0x%08X\n",(unsigned long long)n,(unsigned)opened);
                    if(opened==kIOReturnSuccess) held.push_back({(uint16_t)n,iface});
                    else (*iface)->Release(iface);
                } else std::printf("interface %llu QueryInterface failed\n",(unsigned long long)n);
            }
            IOObjectRelease(s);
        }
        IOObjectRelease(it);
    }
    (*device)->Release(device); IOObjectRelease(dev);
    std::string result;
    if(held.size()==2) result="ACQUIRED_2_AND_4";
    else if(held.size()==1) result=held[0].number==2?"PARTIAL_2":"PARTIAL_4";
    else result="ACQUISITION_FAILED";
    status(statusPath,result);
    std::printf("RESULT: %s; retaining successful ordinary interface opens for 12 seconds.\n",result.c_str());
    std::fflush(stdout);
    // Keep successful handles alive across the launchd service restart.
    std::this_thread::sleep_for(std::chrono::seconds(12));
    for(auto &h:held) { (*h.iface)->USBInterfaceClose(h.iface); (*h.iface)->Release(h.iface); }
    return held.size()==2?0:(held.empty()?3:4);
}
