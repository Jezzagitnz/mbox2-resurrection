import Foundation
import IOKit
import IOUSBHost
import Darwin

private let targetVendorID: UInt16 = 0x0DBA
private let targetProductID: UInt16 = 0x3000

private func numberProperty(_ key: String, from service: io_service_t) -> UInt16? {
    guard let value = IORegistryEntryCreateCFProperty(
        service,
        key as CFString,
        kCFAllocatorDefault,
        0
    )?.takeRetainedValue() as? NSNumber else {
        return nil
    }
    return value.uint16Value
}

private func hexCode(_ code: Int) -> String {
    let value = String(UInt32(truncatingIfNeeded: code), radix: 16, uppercase: true)
    return "0x" + String(repeating: "0", count: max(0, 8 - value.count)) + value
}


private func printRegistryDescendants(of service: io_service_t) {
    var iterator: io_iterator_t = 0
    let result = IORegistryEntryCreateIterator(
        service,
        kIOServicePlane,
        IOOptionBits(kIORegistryIterateRecursively),
        &iterator
    )

    guard result == KERN_SUCCESS else {
        print("REGISTRY TREE: unavailable (\(hexCode(Int(result)))).")
        return
    }
    defer { _ = IOObjectRelease(iterator) }

    print("REGISTRY TREE: recursively listing current service-plane descendants (read-only).")
    var count = 0
    while true {
        let child = IOIteratorNext(iterator)
        if child == 0 { break }
        defer { _ = IOObjectRelease(child) }

        var className = [CChar](repeating: 0, count: 128)
        let classResult = IOObjectGetClass(child, &className)
        let classLabel = classResult == KERN_SUCCESS
            ? String(cString: className)
            : "unknown-class"

        let interfaceNumber = numberProperty("bInterfaceNumber", from: child)
        let alternateSetting = numberProperty("bAlternateSetting", from: child)
        if let interfaceNumber {
            print("REGISTRY CHILD: class=\(classLabel), interface=\(interfaceNumber), alternate=\(alternateSetting.map { $0.stringValue } ?? "unknown")")
        } else {
            print("REGISTRY CHILD: class=\(classLabel)")
        }
        count += 1
    }
    print("REGISTRY TREE: \(count) descendant service entries.")
}

private func runProbe() -> Int32 {
    guard geteuid() != 0 else {
        fputs("REFUSED: run this probe as your normal logged-in user, not as root.\n", stderr)
        return 10
    }

    guard let matching = IOServiceMatching("IOUSBHostDevice") else {
        fputs("ERROR: could not create IOUSBHostDevice matching dictionary.\n", stderr)
        return 11
    }

    var iterator: io_iterator_t = 0
    let matchResult = IOServiceGetMatchingServices(
        kIOMainPortDefault,
        matching,
        &iterator
    )
    guard matchResult == KERN_SUCCESS else {
        fputs("ERROR: IOServiceGetMatchingServices failed: \(hexCode(Int(matchResult))).\n", stderr)
        return 12
    }
    defer { _ = IOObjectRelease(iterator) }

    var targetService: io_service_t = 0
    while true {
        let service = IOIteratorNext(iterator)
        if service == 0 { break }

        let vendor = numberProperty("idVendor", from: service)
        let product = numberProperty("idProduct", from: service)
        let release = numberProperty("bcdDevice", from: service)

        if vendor == targetVendorID && product == targetProductID {
            targetService = service
            print("Found Digidesign Mbox 2 USB service (VID 0x0DBA, PID 0x3000, bcdDevice \(release.map { String(format: "0x%04X", $0) } ?? "unknown")).")
            break
        }

        _ = IOObjectRelease(service)
    }

    guard targetService != 0 else {
        fputs("NOT FOUND: no standard Digidesign Mbox 2 IOUSBHostDevice service is currently registered.\n", stderr)
        return 13
    }
    defer { _ = IOObjectRelease(targetService) }

    printRegistryDescendants(of: targetService)

    print("Attempting an ordinary IOUSBHostDevice client with options=none.")
    print("This test sends no USB request and does not reset, reconfigure, capture, seize, or open an interface.")

    do {
        let hostDevice = try IOUSBHostDevice(
            __ioService: targetService,
            options: IOUSBHostObjectInitOptions(rawValue: 0),
            queue: nil,
            interestHandler: nil
        )
        hostDevice.destroy()
        print("RESULT: SUCCESS — the ordinary IOUSBHostDevice client was created and immediately destroyed.")
        print("This confirms parent-device client access only; it does not prove that configuration changes or audio-interface opens will succeed.")
        return 0
    } catch {
        let nsError = error as NSError
        fputs("RESULT: FAILED — IOUSBHostDevice client creation was rejected.\n", stderr)
        fputs("NSError domain: \(nsError.domain)\n", stderr)
        fputs("NSError code: \(nsError.code) (\(hexCode(nsError.code)))\n", stderr)
        fputs("Description: \(nsError.localizedDescription)\n", stderr)
        fputs("A failure may reflect App Sandbox policy or USB ownership; this result alone does not distinguish them.\n", stderr)
        return 1
    }
}

exit(runProbe())
