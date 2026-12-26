import CoreAudio
import Foundation

func address(_ selector: AudioObjectPropertySelector,
             _ scope: AudioObjectPropertyScope = kAudioObjectPropertyScopeGlobal)
    -> AudioObjectPropertyAddress {
    AudioObjectPropertyAddress(mSelector: selector, mScope: scope,
                               mElement: kAudioObjectPropertyElementMain)
}
func channels(_ device: AudioDeviceID, _ scope: AudioObjectPropertyScope) -> UInt32? {
    var a = address(kAudioDevicePropertyStreamConfiguration, scope)
    var size: UInt32 = 0
    guard AudioObjectGetPropertyDataSize(device, &a, 0, nil, &size) == noErr, size > 0 else { return nil }
    let memory = UnsafeMutableRawPointer.allocate(byteCount: Int(size), alignment: MemoryLayout<AudioBufferList>.alignment)
    defer { memory.deallocate() }
    guard AudioObjectGetPropertyData(device, &a, 0, nil, &size, memory) == noErr else { return nil }
    let buffers = UnsafeMutableAudioBufferListPointer(memory.assumingMemoryBound(to: AudioBufferList.self))
    return buffers.reduce(0) { $0 + $1.mNumberChannels }
}
var listAddress = address(kAudioHardwarePropertyDevices)
var size: UInt32 = 0
guard AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject), &listAddress, 0, nil, &size) == noErr else {
    print("Unable to query Core Audio device list"); exit(1)
}
var devices = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
guard !devices.isEmpty else { print("Core Audio listed 0 total devices"); exit(0) }
let status = devices.withUnsafeMutableBytes {
    AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &listAddress, 0, nil, &size, $0.baseAddress!)
}
guard status == noErr else { print("Device list query failed: \(status)"); exit(1) }
for device in devices {
    var nameAddress = address(kAudioObjectPropertyName)
    var name: Unmanaged<CFString>?
    var nameSize = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
    guard AudioObjectGetPropertyData(device, &nameAddress, 0, nil, &nameSize, &name) == noErr,
          let name else { continue }
    let label = name.takeRetainedValue() as String
    guard label.lowercased().contains("mbox") else { continue }
    var rateAddress = address(kAudioDevicePropertyNominalSampleRate)
    var rate: Float64 = 0
    var rateSize = UInt32(MemoryLayout<Float64>.size)
    let rateStatus = AudioObjectGetPropertyData(device, &rateAddress, 0, nil, &rateSize, &rate)
    print("\(label): input channels \(channels(device, kAudioDevicePropertyScopeInput).map(String.init) ?? "unknown"), output channels \(channels(device, kAudioDevicePropertyScopeOutput).map(String.init) ?? "unknown"), sample rate \(rateStatus == noErr ? String(rate) : "unknown")")
}
print("Core Audio listed \(devices.count) total devices")
