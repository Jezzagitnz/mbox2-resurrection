// Compile-only API surface check for app-process IOUSBHost isochronous I/O.
// This file deliberately does not instantiate IOUSBHost objects or access USB.
#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>

__attribute__((used))
static BOOL Mbox2CompileOnlyIsochronousEnqueue(
    IOUSBHostPipe *pipe,
    NSMutableData *data,
    IOUSBHostIsochronousFrame *frameList,
    NSError **error) {
    return [pipe enqueueIORequestWithData:data
                                 frameList:frameList
                            frameListCount:1
                          firstFrameNumber:1
                                     error:error
                         completionHandler:^(IOReturn status,
                                             IOUSBHostIsochronousFrame *completedFrames) {
        (void)status;
        (void)completedFrames;
    }];
}

int main(void) {
    // API compile check only. The function above is never called.
    return 0;
}
