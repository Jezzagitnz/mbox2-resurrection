// Bounded Mbox 2 ordinary-interface retry claimant.
// No vendor requests, configuration/alternate-setting changes, or endpoint I/O.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

namespace {
constexpr uint16_t kVID=0x0DBA, kPID=0x3000;
constexpr const char *kDeviceUser="9DC7B780-9EC0-11D4-A54F-000A27052861";
constexpr const char *kDeviceIface="5C8187D0-9EF3-11D4-8B45-000A27801E86";
constexpr const char *kInterfaceUser="2D9786C6-9EF3-11D4-AD51-000A27052861";
constexpr const char *kInterfaceIface="6C0D38C3-B093-4EA7-809B-09FB5DDDAC16";
constexpr const char *kPlugin="C244E858-109C-11D4-91D4-0050E4C6426F";
using Clock=std::chrono::steady_clock;
long long elapsed(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
}
void atomicWrite(const std::string &path,const std::string &value) {
  const std::string tmp=path+".tmp";
  { std::ofstream f(tmp); f<<value<<"\n"; f.flush(); }
  std::rename(tmp.c_str(),path.c_str());
}
void append(const std::string &path,const std::string &line) {
  std::ofstream f(path,std::ios::app); f<<line<<"\n"; f.flush();
}
CFUUIDRef makeUUID(const char *s) {
  CFStringRef str=CFStringCreateWithCString(kCFAllocatorDefault,s,kCFStringEncodingASCII);
  if(!str)return nullptr;
  CFUUIDRef u=CFUUIDCreateFromString(kCFAllocatorDefault,str); CFRelease(str); return u;
}
bool number(io_service_t s,CFStringRef key,uint64_t &v) {
  CFTypeRef p=IORegistryEntryCreateCFProperty(s,key,kCFAllocatorDefault,0);
  if(!p)return false;
  int64_t n=0; bool ok=CFGetTypeID(p)==CFNumberGetTypeID() &&
    CFNumberGetValue((CFNumberRef)p,kCFNumberSInt64Type,&n) && n>=0;
  if(ok)v=static_cast<uint64_t>(n);
  CFRelease(p); return ok;
}
bool isTarget(io_service_t s) {
  uint64_t v=0,p=0;
  return number(s,CFSTR("idVendor"),v)&&number(s,CFSTR("idProduct"),p)&&v==kVID&&p==kPID;
}
void *query(io_service_t service,const char *user,const char *iface) {
  CFUUIDRef u=makeUUID(user),i=makeUUID(iface),pluginUUID=makeUUID(kPlugin);
  if(!u||!i||!pluginUUID){if(u)CFRelease(u);if(i)CFRelease(i);if(pluginUUID)CFRelease(pluginUUID);return nullptr;}
  IOCFPlugInInterface **plugin=nullptr; SInt32 score=0;
  IOReturn r=IOCreatePlugInInterfaceForService(service,u,pluginUUID,&plugin,&score);
  CFRelease(u); CFRelease(pluginUUID);
  if(r!=kIOReturnSuccess||!plugin){CFRelease(i);return nullptr;}
  LPVOID out=nullptr; HRESULT h=(*plugin)->QueryInterface(plugin,CFUUIDGetUUIDBytes(i),&out);
  IODestroyPlugInInterface(plugin); CFRelease(i); return h==S_OK?out:nullptr;
}
void attempt(const std::string &logPath,int wanted,bool &success) {
  CFMutableDictionaryRef match=IOServiceMatching("IOUSBDevice");
  if(!match)return;
  io_iterator_t devices=IO_OBJECT_NULL;
  if(IOServiceGetMatchingServices(kIOMainPortDefault,match,&devices)!=KERN_SUCCESS)return;
  io_service_t dev=IO_OBJECT_NULL;
  while((dev=IOIteratorNext(devices))!=IO_OBJECT_NULL) {
    if(isTarget(dev))break;
    IOObjectRelease(dev); dev=IO_OBJECT_NULL;
  }
  IOObjectRelease(devices);
  if(dev==IO_OBJECT_NULL)return;
  auto rawDev=query(dev,kDeviceUser,kDeviceIface);
  if(!rawDev){IOObjectRelease(dev);return;}
  auto device=reinterpret_cast<IOUSBDeviceInterface100 **>(rawDev);
  IOReturn deviceOpen=(*device)->USBDeviceOpen(device);
  if(deviceOpen!=kIOReturnSuccess) {
    append(logPath,"device USBDeviceOpen="+std::to_string((unsigned)deviceOpen));
    (*device)->Release(device); IOObjectRelease(dev); return;
  }
  IOUSBFindInterfaceRequest req={0xFFFF,0xFFFF,0xFFFF,0xFFFF};
  io_iterator_t interfaces=IO_OBJECT_NULL;
  IOReturn iter=(*device)->CreateInterfaceIterator(device,&req,&interfaces);
  if(iter==kIOReturnSuccess) {
    io_service_t service=IO_OBJECT_NULL;
    while((service=IOIteratorNext(interfaces))!=IO_OBJECT_NULL) {
      uint64_t numberValue=0;
      if(number(service,CFSTR("bInterfaceNumber"),numberValue)&&numberValue==(uint64_t)wanted) {
        auto raw=query(service,kInterfaceUser,kInterfaceIface);
        if(raw) {
          auto iface=reinterpret_cast<IOUSBInterfaceInterface500 **>(raw);
          IOReturn opened=(*iface)->USBInterfaceOpen(iface);
          append(logPath,"interface "+std::to_string(wanted)+" USBInterfaceOpen="+std::to_string((unsigned)opened));
          if(opened==kIOReturnSuccess) {
            success=true;
            IOReturn closed=(*iface)->USBInterfaceClose(iface);
            append(logPath,"interface "+std::to_string(wanted)+" close="+std::to_string((unsigned)closed));
          }
          (*iface)->Release(iface);
        } else append(logPath,"interface "+std::to_string(wanted)+" QueryInterface failed");
      }
      IOObjectRelease(service);
    }
    IOObjectRelease(interfaces);
  } else append(logPath,"CreateInterfaceIterator="+std::to_string((unsigned)iter));
  (*device)->USBDeviceClose(device);
  (*device)->Release(device); IOObjectRelease(dev);
}
}
int main(int argc,char **argv) {
  if(argc!=5||std::string(argv[1])!="--out"||std::string(argv[3])!="--seconds") {
    std::fprintf(stderr,"Usage: %s --out DIRECTORY --seconds N\n",argv[0]); return 64;
  }
  const std::string out=argv[2];
  char *end=nullptr; long seconds=std::strtol(argv[4],&end,10);
  if(!end||*end!='\\0'||seconds<1||seconds>20)return 64;
  const std::string logPath=out+"/claimant-events.log";
  const auto launch=Clock::now();
  bool seen2=false,seen4=false,signalSeen=false,ready=false;
  append(logPath,"claimant started; monotonic clock active");
  const auto warmDeadline=launch+std::chrono::seconds(3);
  while(Clock::now()<warmDeadline) {
    attempt(logPath,2,seen2); attempt(logPath,4,seen4);
    if(!ready){atomicWrite(out+"/CLAIMANT_READY","ready");ready=true;}
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  atomicWrite(out+"/CLAIMANT_READY","ready");\n  ready=true;\n  append(logPath,"pre-signal warm-up complete; waiting for SIGNAL_SENT marker");
  const auto waitDeadline=Clock::now()+std::chrono::seconds(10);
  while(!signalSeen&&Clock::now()<waitDeadline) {
    std::ifstream marker(out+"/SIGNAL_SENT");
    signalSeen=marker.good();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  if(!signalSeen){atomicWrite(out+"/CLAIM_RESULT","NO_SIGNAL_MARKER");return 5;}
  seen2=false; seen4=false;
  const auto signalStart=Clock::now();
  const auto deadline=signalStart+std::chrono::seconds(seconds);
  while(Clock::now()<deadline) {
    attempt(logPath,2,seen2); attempt(logPath,4,seen4);
    if(seen2&&seen4) {
      atomicWrite(out+"/CLAIM_RESULT","BOTH_INTERFACES_OPENED");
      append(logPath,"both interfaces opened successfully after signal at "+std::to_string(elapsed(signalStart))+"ms");
      return 0;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  const std::string result=seen2?(seen4?"BOTH_INTERFACES_OPENED":"ONLY_INTERFACE_2_OPENED"):
    (seen4?"ONLY_INTERFACE_4_OPENED":"NO_INTERFACE_OPENED");
  atomicWrite(out+"/CLAIM_RESULT",result);
  append(logPath,"deadline reached after "+std::to_string(elapsed(signalStart))+"ms: "+result);
  return seen2&&seen4?0:6;
}
