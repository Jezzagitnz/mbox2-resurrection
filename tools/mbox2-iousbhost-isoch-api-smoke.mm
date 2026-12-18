// Compile-only API surface checks for app-process IOUSBHost isochronous I/O.
// These functions are never called: no IOUSBHost objects or USB transfers occur.
#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>

// Original per-frame-list API (macOS 10.15+).
__attribute__((used))
static BOOL Mbox2CompileOnlyFrameListEnqueue(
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

// Newer transaction-list API (macOS 12+).
__attribute__((used))
static BOOL Mbox2CompileOnlyTransactionListEnqueue(
    IOUSBHostPipe *pipe,
    NSMutableData *data,
    IOUSBHostIsochronousTransaction *transactionList,
    NSError **error) {
    return [pipe enqueueIORequestWithData:data
                          transactionList:transactionList
                     transactionListCount:1
                         firstFrameNumber:1
                                  options:IOUSBHostIsochronousTransferOptionsNone
                                     error:error
                         completionHandler:^(IOReturn status,
                                             IOUSBHostIsochronousTransaction *completedTransactions) {
        (void)status;
        (void)completedTransactions;
    }];
}

int main(void) {
    // Compile check only. Neither function is called.
    return 0;
}
