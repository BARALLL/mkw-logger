#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <Logging/AtomicS32.cpp>
#include <core/egg/Thread.hpp>

namespace CTTP {
namespace Logging {

// logger is designed as a single producer, single consumer (SPSC) lock free n-buffer ring

enum BufferState {
    BUFFER_EMPTY = 0,
    BUFFER_FILLING = 1,
    // BUFFER_READY = 2,
    BUFFER_FLUSHING = 2
};

struct Buffer {
    char* data;
    s32 writePos;       // Only main thread accesses during FILLING
    s32 capacity;
    AtomicS32 state;

    Buffer() : data(nullptr), writePos(0), capacity(0), state(BUFFER_EMPTY) {}
};

class Logger {
public:
    struct FlushTaskArgs {
        Logger* logger;
        s32 bufferIndex;
        s32 bytesToWrite;  // Capture at submission time
        
        FlushTaskArgs(Logger* l, s32 idx, s32 bytes) 
            : logger(l), bufferIndex(idx), bytesToWrite(bytes) {}
    };

    struct Stats {
        int droppedWrites;      // Times we gave up on a write
        int failedFlushes;      // IO errors
        
        void reset() {
            droppedWrites = 0;
            failedFlushes = 0;
        }
    };


protected:
    Buffer* buffers_;
    const s32 numBuffers_;
    const s32 bufferSize_;
    s32 currentBuffer_;     // Main thread only - NOT atomic
    Stats stats_;
    
    // const because WriteLog have a async and a sync logic. if we start in async, and change midway, there'll be 2 threads writing
    const bool preferAsync_;

    // atomic because used in thread
    AtomicBool isFileOpen;
    
public:
    char filePath[48];

    Logger(s32 numBuffers = 2, s32 bufferSize = 4096, bool preferAsync = true);
    virtual ~Logger();

    virtual void StartSession();
    virtual void EndSession();
    virtual void GenerateFileName() {}

    void WriteLog(const void* data, size_t length);
    void ForceFlushAll();

private:
    void flushCurrentBuffer();
    void advanceBuffer();
    // bool waitForBuffer(s32 index);
    
    static void FlushBufferTask(FlushTaskArgs* args);
    EGG::TaskThread* loggerTaskThread;
};

}
}

// EMPTY ──(main: claim)──> FILLING ──(main: full)──> FLUSHING ──(worker: done)──> EMPTY
//   ↑                                                                               │
//   └───────────────────────────────────────────────────────────────────────────────┘

// Invariants:
// - Only main thread transitions: EMPTY->FILLING, FILLING->FLUSHING
// - Only worker thread transitions: FLUSHING->EMPTY
// - Main thread writes data ONLY in FILLING state
// - Worker thread reads data ONLY in FLUSHING state
// - No concurrent access to data[]


#endif // LOGGER_HPP