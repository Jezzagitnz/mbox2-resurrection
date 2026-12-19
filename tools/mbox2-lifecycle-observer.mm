#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <mach/mach_time.h>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

// Read-only lifecycle observer. It never opens a USB interface, sends a USB
// request, changes configuration/alternate setting, or contacts usbaudiod.
static std::string cfString(CFTypeRef value) {
    if (!value || CFGetTypeID(value) != CFStringGetTypeID()) return "";
    char buffer[1024];
    if (!CFStringGetCString((CFStringRef)value, buffer, sizeof(buffer), kCFStringEncodingUTF8)) return "";
    return buffer;
}
static long cfNumber(CFTypeRef value, long fallback=-1) {
    if (!value || CFGetTypeID(value) != CFNumberGetTypeID()) return fallback;
    long n=fallback; CFNumberGetValue((CFNumberRef)value,kCFNumberLongType,&n); return n;
}
static std::string propString(io_registry_entry_t e, CFStringRef key) {
    CFTypeRef v=IORegistryEntryCreateCFProperty(e,key,kCFAllocatorDefault,0);
    std::string s=cfString(v); if(v) CFRelease(v); return s;
}
static std::string propDictionary(io_registry_entry_t e, CFStringRef key) {
    CFTypeRef value=IORegistryEntryCreateCFProperty(e,key,kCFAllocatorDefault,0);
    if(!value || CFGetTypeID(value)!=CFDictionaryGetTypeID()) {
        if(value) CFRelease(value);
        return "";
    }
    auto dictionary=(CFDictionaryRef)value;
    const CFIndex count=CFDictionaryGetCount(dictionary);
    std::vector<const void*> keys((size_t)count), values((size_t)count);
    CFDictionaryGetKeysAndValues(dictionary,keys.data(),values.data());
    std::string result;
    for(CFIndex i=0;i<count;i++) {
        const std::string k=cfString((CFTypeRef)keys[(size_t)i]);
        const std::string v=cfString((CFTypeRef)values[(size_t)i]);
        if(!result.empty()) result += ",";
        result += k + "=" + v;
    }
    CFRelease(value);
    return result;
}
static long propNumber(io_registry_entry_t e, CFStringRef key) {
    CFTypeRef v=IORegistryEntryCreateCFProperty(e,key,kCFAllocatorDefault,0);
    long n=cfNumber(v); if(v) CFRelease(v); return n;
}
static uint64_t nowMs() {
    static mach_timebase_info_data_t tb{}; if(!tb.denom) mach_timebase_info(&tb);
    const uint64_t ticks=mach_absolute_time();
    // Divide before multiplying so long uptimes cannot overflow the
    // intermediate ticks * numer expression.
    return (ticks/1000000)*tb.numer/tb.denom
         + ((ticks%1000000)*tb.numer/tb.denom)/1000000;
}
static std::string registryID(io_registry_entry_t e) {
    uint64_t id=0; IORegistryEntryGetRegistryEntryID(e,&id); return std::to_string(id);
}
struct USB {
    std::string id, klass, name, serial, userClientClass, pluginTypes;
    long vid=-1,pid=-1,rev=-1,loc=-1,address=-1,iface=-1,alt=-1;
    bool exclusiveOwner=false;
    std::string line() const {
        char b[2048];
        snprintf(b,sizeof(b),"USB id=%s class=%s name=\"%s\" vid=%04lx pid=%04lx bcd=%04lx location=%ld address=%ld interface=%ld alt=%ld exclusiveOwner=%d userClient=\"%s\" pluginTypes=\"%s\" serial=\"%s\"",
          id.c_str(),klass.c_str(),name.c_str(),vid,pid,rev,loc,address,iface,alt,exclusiveOwner?1:0,userClientClass.c_str(),pluginTypes.c_str(),serial.c_str());
        return b;
    }
};
static std::map<std::string,USB> usbSnapshot() {
    std::map<std::string,USB> out;
    const char* classes[]={"IOUSBHostDevice","IOUSBHostInterface","IOUSBDevice","IOUSBInterface"};
    for(const char* cls:classes) {
        CFMutableDictionaryRef match=IOServiceMatching(cls); if(!match) continue;
        io_iterator_t it=IO_OBJECT_NULL;
        if(IOServiceGetMatchingServices(kIOMainPortDefault,match,&it)!=KERN_SUCCESS) continue;
        io_registry_entry_t e;
        while((e=IOIteratorNext(it))) {
            USB u; u.id=registryID(e); u.klass=cls;
            // Interface services do not always duplicate the parent device's
            // VID/PID/product properties. Walk upward read-only to find them.
            io_registry_entry_t ancestor=e;
            IOObjectRetain(ancestor);
            for(int depth=0; depth<8 && ancestor; ++depth) {
                if(u.vid<0) u.vid=propNumber(ancestor,CFSTR("idVendor"));
                if(u.pid<0) u.pid=propNumber(ancestor,CFSTR("idProduct"));
                if(u.rev<0) u.rev=propNumber(ancestor,CFSTR("bcdDevice"));
                if(u.loc<0) u.loc=propNumber(ancestor,CFSTR("locationID"));
                if(u.address<0) u.address=propNumber(ancestor,CFSTR("USB Address"));
                if(u.name.empty()) u.name=propString(ancestor,CFSTR("USB Product Name"));
                if(u.serial.empty()) u.serial=propString(ancestor,CFSTR("USB Serial Number"));
                if(u.vid>=0 && u.pid>=0 && !u.name.empty()) break;
                io_registry_entry_t parent=IO_OBJECT_NULL;
                if(IORegistryEntryGetParentEntry(ancestor,kIOServicePlane,&parent)!=KERN_SUCCESS) break;
                IOObjectRelease(ancestor); ancestor=parent;
            }
            if(ancestor) IOObjectRelease(ancestor);
            if(u.name.empty()) u.name=propString(e,CFSTR("IOName"));
            u.iface=propNumber(e,CFSTR("bInterfaceNumber")); u.alt=propNumber(e,CFSTR("bAlternateSetting"));
            u.userClientClass=propString(e,CFSTR("IOUserClientClass"));
            u.pluginTypes=propDictionary(e,CFSTR("IOCFPlugInTypes"));
            // Presence of UsbExclusiveOwner is the same ownership marker
            // inspected by the existing read-only ownership diagnostics.
            CFTypeRef owner=IORegistryEntryCreateCFProperty(
                e,CFSTR("UsbExclusiveOwner"),kCFAllocatorDefault,0);
            u.exclusiveOwner=(owner!=nullptr);
            if(owner) CFRelease(owner);
            if(u.vid==0x0dba && u.pid==0x3000) out[u.id]=u;
            IOObjectRelease(e);
        }
        IOObjectRelease(it);
    }
    return out;
}
static std::string deviceUID(AudioDeviceID d) {
    AudioObjectPropertyAddress a={kAudioDevicePropertyDeviceUID,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    CFStringRef s=nullptr; UInt32 n=sizeof(s);
    if(AudioObjectGetPropertyData(d,&a,0,nullptr,&n,&s)!=noErr || !s) return "";
    std::string r=cfString(s); CFRelease(s); return r;
}
static std::string deviceName(AudioDeviceID d) {
    AudioObjectPropertyAddress a={kAudioObjectPropertyName,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    CFStringRef s=nullptr; UInt32 n=sizeof(s);
    if(AudioObjectGetPropertyData(d,&a,0,nullptr,&n,&s)!=noErr || !s) return "";
    std::string r=cfString(s); CFRelease(s); return r;
}
static UInt32 count(AudioDeviceID d, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress a={kAudioDevicePropertyStreams,scope,kAudioObjectPropertyElementMain};
    UInt32 bytes=0;
    if(AudioObjectGetPropertyDataSize(d,&a,0,nullptr,&bytes)!=noErr) return 0;
    return bytes/sizeof(AudioStreamID);
}
static UInt32 channels(AudioDeviceID d, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress a={kAudioDevicePropertyStreamConfiguration,scope,kAudioObjectPropertyElementMain};
    UInt32 bytes=0; if(AudioObjectGetPropertyDataSize(d,&a,0,nullptr,&bytes)!=noErr || !bytes) return 0;
    // AudioBufferList requires normal object alignment; byte-vector storage
    // does not promise that alignment. uint64_t storage is suitably aligned.
    std::vector<uint64_t> storage((bytes + sizeof(uint64_t) - 1) / sizeof(uint64_t));
    if(AudioObjectGetPropertyData(d,&a,0,nullptr,&bytes,storage.data())!=noErr) return 0;
    auto* list=reinterpret_cast<AudioBufferList*>(storage.data()); UInt32 total=0;
    for(UInt32 i=0;i<list->mNumberBuffers;i++) total+=list->mBuffers[i].mNumberChannels;
    return total;
}
struct Audio { AudioDeviceID id=0; std::string uid,name; UInt32 inStreams=0,outStreams=0,inCh=0,outCh=0; UInt32 alive=0; };
static std::map<AudioDeviceID,Audio> audioSnapshot() {
    std::map<AudioDeviceID,Audio> out;
    AudioObjectPropertyAddress a={kAudioHardwarePropertyDevices,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    UInt32 bytes=0; if(AudioObjectGetPropertyDataSize(kAudioObjectSystemObject,&a,0,nullptr,&bytes)!=noErr) return out;
    std::vector<AudioDeviceID> ds(bytes/sizeof(AudioDeviceID)); if(ds.empty()) return out;
    if(AudioObjectGetPropertyData(kAudioObjectSystemObject,&a,0,nullptr,&bytes,ds.data())!=noErr) return out;
    for(auto d:ds) {
        Audio x; x.id=d; x.uid=deviceUID(d); x.name=deviceName(d);
        x.inStreams=count(d,kAudioDevicePropertyScopeInput); x.outStreams=count(d,kAudioDevicePropertyScopeOutput);
        x.inCh=channels(d,kAudioDevicePropertyScopeInput); x.outCh=channels(d,kAudioDevicePropertyScopeOutput);
        AudioObjectPropertyAddress alive={kAudioDevicePropertyDeviceIsAlive,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
        UInt32 n=sizeof(x.alive); AudioObjectGetPropertyData(d,&alive,0,nullptr,&n,&x.alive);
        out[d]=x;
    }
    return out;
}
int main(int argc,char**argv) {
    int interval=250;
    if(argc==3 && strcmp(argv[1],"--interval-ms")==0) interval=std::min(60000,std::max(100,atoi(argv[2])));
    printf("Mbox2 lifecycle observer: READ ONLY; Ctrl-C to stop; interval=%dms\n",interval);
    printf("No USB interfaces are opened and no USB requests are sent.\n"); fflush(stdout);
    auto oldUSB=usbSnapshot(); auto oldAudio=audioSnapshot();
    for(const auto& p:oldUSB) printf("%llu BASELINE %s\n",(unsigned long long)nowMs(),p.second.line().c_str());
    for(const auto& p:oldAudio) { const auto& a=p.second; printf("%llu AUDIO_BASELINE id=%u name=\"%s\" uid=\"%s\" alive=%u in=%u/%u out=%u/%u\n",(unsigned long long)nowMs(),a.id,a.name.c_str(),a.uid.c_str(),a.alive,a.inStreams,a.inCh,a.outStreams,a.outCh); }
    fflush(stdout);
    while(true) {
        usleep(interval*1000);
        auto u=usbSnapshot();
        for(const auto& p:u) {
            auto previous=oldUSB.find(p.first);
            if(previous==oldUSB.end())
                printf("%llu USB_APPEARED %s\n",(unsigned long long)nowMs(),p.second.line().c_str());
            else if(p.second.line()!=previous->second.line())
                printf("%llu USB_CHANGED %s (was %s)\n",(unsigned long long)nowMs(),p.second.line().c_str(),previous->second.line().c_str());
        }
        for(const auto& p:oldUSB) if(!u.count(p.first)) printf("%llu USB_TERMINATED %s\n",(unsigned long long)nowMs(),p.second.line().c_str());
        oldUSB.swap(u);
        auto a=audioSnapshot();
        for(const auto& p:a) {
            auto i=oldAudio.find(p.first); const auto& x=p.second;
            if(i==oldAudio.end()) printf("%llu AUDIO_ADDED id=%u name=\"%s\" uid=\"%s\" alive=%u in=%u/%u out=%u/%u\n",(unsigned long long)nowMs(),x.id,x.name.c_str(),x.uid.c_str(),x.alive,x.inStreams,x.inCh,x.outStreams,x.outCh);
            else { const auto& o=i->second;
                if(o.alive!=x.alive||o.inStreams!=x.inStreams||o.outStreams!=x.outStreams||o.inCh!=x.inCh||o.outCh!=x.outCh||o.name!=x.name||o.uid!=x.uid)
                    printf("%llu AUDIO_CHANGED id=%u name=\"%s\" uid=\"%s\" alive=%u in=%u/%u out=%u/%u (was alive=%u in=%u/%u out=%u/%u)\n",(unsigned long long)nowMs(),x.id,x.name.c_str(),x.uid.c_str(),x.alive,x.inStreams,x.inCh,x.outStreams,x.outCh,o.alive,o.inStreams,o.inCh,o.outStreams,o.outCh);
            }
        }
        for(const auto& p:oldAudio) if(!a.count(p.first)) printf("%llu AUDIO_REMOVED id=%u name=\"%s\" uid=\"%s\"\n",(unsigned long long)nowMs(),p.second.id,p.second.name.c_str(),p.second.uid.c_str());
        oldAudio.swap(a); fflush(stdout);
    }
}
