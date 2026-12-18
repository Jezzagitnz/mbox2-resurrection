// Bounded Mbox 2 ordinary-interface retry claimant.
// Opens the device once, keeps that ordinary device session for the bounded
// test, and retries ordinary interface opens. No vendor requests,
// configuration/alternate-setting changes, or endpoint I/O.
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
constexpr const char *kDeviceIface="5C8187D0-9EF3-11D4-8B45-000A27052861";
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
void *query(io_service_t service,const char *user,const char *iface,
            const char *label,const std::string &logPath) {
  CFUUIDRef u=makeUUID(user),i=makeUUID(iface),pluginUUID=makeUUID(kPlugin);
  if(!u||!i||!pluginUUID) {
    append(logPath,std::string(label)+": UUID parsing failed");
    if(u)CFRelease(u);
    if(i)CFRelease(i);
    if(pluginUUID)CFRelease(pluginUUID);
    return nullptr;
  }
  IOCFPlugInInterface **plugin=nullptr; SInt32 score=0;
  IOReturn r=IOCreatePlugInInterfaceForService(service,u,pluginUUID,&plugin,&score);
  append(logPath,std::string(label)+": IOCreatePlugInInterfaceForService="+
         std::to_string(static_cast<unsigned>(r))+", score="+std::to_string(score)+
         ", plugin="+(plugin?"non-null":"null"));
  CFRelease(u); CFRelease(pluginUUID);
  if(r!=kIOReturnSuccess||!plugin){CFRelease(i);return nullptr;}
  LPVOID out=nullptr;
  HRESULT h=(*plugin)->QueryInterface(plugin,CFUUIDGetUUIDBytes(i),&out);
  append(logPath,std::string(label)+": QueryInterface HRESULT="+
         std::to_string(static_cast<long long>(h))+", result="+
         (out?"non-null":"null"));
  IODestroyPlugInInterface(plugin); CFRelease(i);
  return h==S_OK?out:nullptr;
}
struct Context {
  IOUSBDeviceInterface100 **device=nullptr;
  IOUSBInterfaceInterface500 **interface2=nullptr;
  IOUSBInterfaceInterface500 **interface4=nullptr;
  bool interface2Open=false;
  bool interface4Open=false;
  void reset() {
    if(interface2&&interface2Open){(*interface2)->USBInterfaceClose(interface2);interface2Open=false;}
    if(interface4&&interface4Open){(*interface4)->USBInterfaceClose(interface4);interface4Open=false;}
    if(interface2){(*interface2)->Release(interface2);interface2=nullptr;}
    if(interface4){(*interface4)->Release(interface4);interface4=nullptr;}
    if(device){(*device)->USBDeviceClose(device);(*device)->Release(device);device=nullptr;}
  }
  ~Context(){reset();}
};
bool initialise(Context &ctx,const std::string &logPath) {
  CFMutableDictionaryRef match=IOServiceMatching("IOUSBDevice");
  if(!match)return false;
  io_iterator_t devices=IO_OBJECT_NULL;
  if(IOServiceGetMatchingServices(kIOMainPortDefault,match,&devices)!=KERN_SUCCESS)return false;
  io_service_t dev=IO_OBJECT_NULL;
  while((dev=IOIteratorNext(devices))!=IO_OBJECT_NULL) {
    if(isTarget(dev))break;
    IOObjectRelease(dev); dev=IO_OBJECT_NULL;
  }
  IOObjectRelease(devices);
  if(dev==IO_OBJECT_NULL){append(logPath,"target device not present");return false;}
  ctx.device=reinterpret_cast<IOUSBDeviceInterface100 **>(
      query(dev,kDeviceUser,kDeviceIface,"device",logPath));
  if(!ctx.device){IOObjectRelease(dev);append(logPath,"device interface unavailable; see preceding IOKit stage result");return false;}
  IOReturn opened=(*ctx.device)->USBDeviceOpen(ctx.device);
  if(opened!=kIOReturnSuccess) {
    append(logPath,"USBDeviceOpen="+std::to_string((unsigned)opened));
    (*ctx.device)->Release(ctx.device);ctx.device=nullptr;IOObjectRelease(dev);return false;
  }
  IOUSBFindInterfaceRequest req={0xFFFF,0xFFFF,0xFFFF,0xFFFF};
  io_iterator_t interfaces=IO_OBJECT_NULL;
  IOReturn iter=(*ctx.device)->CreateInterfaceIterator(ctx.device,&req,&interfaces);
  if(iter==kIOReturnSuccess) {
    io_service_t service=IO_OBJECT_NULL;
    while((service=IOIteratorNext(interfaces))!=IO_OBJECT_NULL) {
      uint64_t n=0;
      if(number(service,CFSTR("bInterfaceNumber"),n)&&(n==2||n==4)) {
        void *raw=query(service,kInterfaceUser,kInterfaceIface,
                              ("interface "+std::to_string(n)).c_str(),logPath);
        if(raw) {
          if(n==2)ctx.interface2=reinterpret_cast<IOUSBInterfaceInterface500 **>(raw);
          else ctx.interface4=reinterpret_cast<IOUSBInterfaceInterface500 **>(raw);
        } else append(logPath,"interface "+std::to_string(n)+" QueryInterface failed");
      }
      IOObjectRelease(service);
    }
    IOObjectRelease(interfaces);
  } else append(logPath,"CreateInterfaceIterator="+std::to_string((unsigned)iter));
  IOObjectRelease(dev);
  if(!ctx.interface2||!ctx.interface4) {
    append(logPath,"required interface service(s) 2/4 not found");
    ctx.reset();
    return false;
  }
  append(logPath,"device opened once; interface services 2 and 4 resolved");
  return true;
}
bool diagnoseDeviceOpenOnly(const std::string &logPath) {
  CFMutableDictionaryRef match=IOServiceMatching("IOUSBDevice");
  if(!match){append(logPath,"IOServiceMatching failed");return false;}
  io_iterator_t devices=IO_OBJECT_NULL;
  IOReturn matching=IOServiceGetMatchingServices(kIOMainPortDefault,match,&devices);
  if(matching!=KERN_SUCCESS) {
    append(logPath,"IOServiceGetMatchingServices="+std::to_string((unsigned)matching));
    return false;
  }
  io_service_t dev=IO_OBJECT_NULL;
  while((dev=IOIteratorNext(devices))!=IO_OBJECT_NULL) {
    if(isTarget(dev))break;
    IOObjectRelease(dev);dev=IO_OBJECT_NULL;
  }
  IOObjectRelease(devices);
  if(dev==IO_OBJECT_NULL){append(logPath,"target device not present");return false;}
  auto *device=reinterpret_cast<IOUSBDeviceInterface100 **>(
      query(dev,kDeviceUser,kDeviceIface,"device-open-only",logPath));
  IOObjectRelease(dev);
  if(!device) {
    append(logPath,"device-open-only QueryInterface failed");
    return false;
  }
  IOReturn opened=(*device)->USBDeviceOpen(device);
  append(logPath,"USBDeviceOpen="+std::to_string((unsigned)opened));
  if(opened!=kIOReturnSuccess) {
    (*device)->Release(device);
    return false;
  }
  IOReturn closed=(*device)->USBDeviceClose(device);
  append(logPath,"USBDeviceClose="+std::to_string((unsigned)closed));
  (*device)->Release(device);
  if(closed!=kIOReturnSuccess)return false;
  append(logPath,"ordinary device session opened and closed; no interface enumeration or USB requests performed");
  return true;
}
bool diagnoseDeviceQuery(const std::string &logPath) {
  CFMutableDictionaryRef match=IOServiceMatching("IOUSBDevice");
  if(!match){append(logPath,"IOServiceMatching failed");return false;}
  io_iterator_t devices=IO_OBJECT_NULL;
  IOReturn matching=IOServiceGetMatchingServices(kIOMainPortDefault,match,&devices);
  if(matching!=KERN_SUCCESS) {
    append(logPath,"IOServiceGetMatchingServices="+std::to_string((unsigned)matching));
    return false;
  }
  io_service_t dev=IO_OBJECT_NULL;
  while((dev=IOIteratorNext(devices))!=IO_OBJECT_NULL) {
    if(isTarget(dev))break;
    IOObjectRelease(dev);dev=IO_OBJECT_NULL;
  }
  IOObjectRelease(devices);
  if(dev==IO_OBJECT_NULL){append(logPath,"target device not present");return false;}
  auto *device=reinterpret_cast<IOUSBDeviceInterface100 **>(
      query(dev,kDeviceUser,kDeviceIface,"device-only",logPath));
  IOObjectRelease(dev);
  if(!device) {
    append(logPath,"device-only QueryInterface did not return an interface");
    return false;
  }
  (*device)->Release(device);
  append(logPath,"device-only QueryInterface succeeded; no USBDeviceOpen or interface enumeration performed");
  return true;
}
int attempt(IOUSBInterfaceInterface500 **iface,bool &isOpen,int numberValue,const std::string &logPath) {
  IOReturn opened=(*iface)->USBInterfaceOpen(iface);
  append(logPath,"interface "+std::to_string(numberValue)+" USBInterfaceOpen="+std::to_string((unsigned)opened));
  if(opened!=kIOReturnSuccess)return 0;
  isOpen=true;
  IOReturn closed=(*iface)->USBInterfaceClose(iface);
  append(logPath,"interface "+std::to_string(numberValue)+" close="+std::to_string((unsigned)closed));
  if(closed!=kIOReturnSuccess)return -1;
  isOpen=false;
  return 1;
}
}
int main(int argc,char **argv) {
  if(argc==4&&std::string(argv[1])=="--device-open-only"&&
     std::string(argv[2])=="--out") {
    const std::string out=argv[3];
    const std::string logPath=out+"/device-open-diagnostic.log";
    append(logPath,"device-open-only diagnostic started");
    return diagnoseDeviceOpenOnly(logPath)?0:5;
  }
  if(argc==4&&std::string(argv[1])=="--device-query-only"&&
     std::string(argv[2])=="--out") {
    const std::string out=argv[3];
    const std::string logPath=out+"/device-query-diagnostic.log";
    append(logPath,"device-query-only diagnostic started");
    return diagnoseDeviceQuery(logPath)?0:4;
  }
  if(argc!=5||std::string(argv[1])!="--out"||std::string(argv[3])!="--seconds") {
    std::fprintf(stderr,"Usage: %s --out DIRECTORY --seconds N\n",argv[0]); return 64;
  }
  const std::string out=argv[2];
  char *end=nullptr; long seconds=std::strtol(argv[4],&end,10);
  if(!end||*end!='\0'||seconds<1||seconds>20)return 64;
  const std::string logPath=out+"/claimant-events.log";
  Context ctx;
  const auto launch=Clock::now();
  append(logPath,"claimant started; monotonic clock active");
  const auto initDeadline=launch+std::chrono::seconds(3);
  bool initialised=false;
  while(Clock::now()<initDeadline&&!initialised) {
    initialised=initialise(ctx,logPath);
    if(!initialised)std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if(!initialised) {
    atomicWrite(out+"/CLAIM_RESULT","DEVICE_SESSION_NOT_READY");
    return 4;
  }
  const auto warmDeadline=Clock::now()+std::chrono::seconds(3);
  while(Clock::now()<warmDeadline) {
    if(attempt(ctx.interface2,ctx.interface2Open,2,logPath)<0 ||
       attempt(ctx.interface4,ctx.interface4Open,4,logPath)<0) {
      atomicWrite(out+"/CLAIM_RESULT","INTERFACE_CLOSE_FAILED");
      append(logPath,"close failure during warm-up; aborting before signal");
      return 7;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  atomicWrite(out+"/CLAIMANT_READY","ready");
  append(logPath,"pre-signal warm-up complete; waiting for SIGNAL_SENT marker");
  bool signalSeen=false;
  const auto waitDeadline=Clock::now()+std::chrono::seconds(10);
  while(!signalSeen&&Clock::now()<waitDeadline) {
    std::ifstream marker(out+"/SIGNAL_SENT");
    signalSeen=marker.good();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  if(!signalSeen){atomicWrite(out+"/CLAIM_RESULT","NO_SIGNAL_MARKER");return 5;}
  bool seen2=false,seen4=false;
  const auto signalStart=Clock::now();
  const auto deadline=signalStart+std::chrono::seconds(seconds);
  while(Clock::now()<deadline) {
    if(!seen2) {
      const int result=attempt(ctx.interface2,ctx.interface2Open,2,logPath);
      if(result<0){atomicWrite(out+"/CLAIM_RESULT","INTERFACE_CLOSE_FAILED");return 7;}
      if(result>0)seen2=true;
    }
    if(!seen4) {
      const int result=attempt(ctx.interface4,ctx.interface4Open,4,logPath);
      if(result<0){atomicWrite(out+"/CLAIM_RESULT","INTERFACE_CLOSE_FAILED");return 7;}
      if(result>0)seen4=true;
    }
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
