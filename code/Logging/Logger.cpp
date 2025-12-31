#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/CourseMgr.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceTime.hpp>
#include <PulsarEngine/SlotExpansion/CupsConfig.hpp>
#include <PulsarEngine/SlotExpansion/UI/ExpansionUIMisc.hpp>
#include <PulsarEngine/Settings/Settings.hpp>
#include <PulsarEngine/IO/IO.hpp>
#include <PulsarEngine/UI/UI.hpp>
#include <Logging/Logger.hpp>
#include <PulsarEngine/PulsarSystem.hpp>
#include <CTTP.hpp>

namespace CTTP {
namespace Logging {


Logger::Logger(s32 numBuffers, s32 bufferSize, bool preferAsync)
    : numBuffers_(numBuffers)
    , bufferSize_(bufferSize)
    , currentBuffer_(0)
    , preferAsync_(preferAsync)
    , isFileOpen(false)
{
    buffers_ = new (System::Get().heap) Buffer[numBuffers_];

    for (s32 i = 0; i < numBuffers_; ++i) {
        buffers_[i].data = new (System::Get().heap) char[bufferSize_];
        buffers_[i].capacity = bufferSize_;
        buffers_[i].writePos = 0;
        buffers_[i].state.storeRelaxed(BUFFER_EMPTY);
    }
    
    strncpy(this->filePath, "_logger_default.log", sizeof(this->filePath) - 1);
    this->filePath[sizeof(this->filePath) - 1] = '\0';

    loggerTaskThread = EGG::TaskThread::Create(
        numBuffers+1,           // queue size
        18,                     // lower priority than main/system (0 it highest, 31 lowest)
        0x4000,
        System::Get().heap
    );
}

Logger::~Logger() {
    EndSession();

    //? repeated so that even if a subclass override EndSession then the destructor is still valid 
    ForceFlushAll();

    if (isFileOpen.loadRelaxed()) {
        Pulsar::IO::sInstance->Close();
        isFileOpen.storeRelease(false);
    }
    
    for (s32 i = 0; i < numBuffers_; ++i) {
        delete[] buffers_[i].data;
    }
    delete[] buffers_;
}


void Logger::StartSession() {
    this->isFileOpen.storeRelease(Pulsar::IO::sInstance->OpenFile(this->filePath, Pulsar::FILE_MODE_WRITE));
    if (!this->isFileOpen.loadRelaxed()) {
        this->isFileOpen.storeRelease(Pulsar::IO::sInstance->CreateAndOpen(this->filePath, Pulsar::FILE_MODE_WRITE));
        //maybe if needed could pre allocate like 20MB of file size because overwritting is faster and more deterministic
    }
    if (this->isFileOpen.loadRelaxed()) {
        s32 fileSize = Pulsar::IO::sInstance->GetFileSize();
        Pulsar::IO::sInstance->Seek(fileSize);
    }
    
    // Reset all buffers
    currentBuffer_ = 0;
    for (s32 i = 0; i < numBuffers_; ++i) {
        buffers_[i].writePos = 0;
        buffers_[i].state.storeRelaxed(BUFFER_EMPTY);
    }
}

void Logger::EndSession() {
    ForceFlushAll();
    stats_.reset();

    if (isFileOpen.loadRelaxed()) {
        Pulsar::IO::sInstance->Close();
        isFileOpen.storeRelease(false);
    }
}


void Logger::WriteLog(const void* data, size_t length) {
    if (!data || length == 0) return;
    if (!isFileOpen.loadAcquire()) return;

    const char* src = static_cast<const char*>(data);
    size_t remaining = length;

    s32 spinCount = 0;

    while (remaining > 0) {
        Buffer& buf = buffers_[currentBuffer_];
        s32 state = buf.state.loadAcquire();

        if (state == BUFFER_FLUSHING) {
            spinCount++;
            
            if (spinCount > numBuffers_) {
                // tried all buffers, none available, give up on this write
                // stats_.droppedWrites.storeRelaxed(droppedWrites.loadRelaxed()+1); //TODO not equivalent to .increment but idk if necessary
                stats_.droppedWrites++;
                return;
            }
            
            advanceBuffer();
            continue;
        }


        if (state == BUFFER_EMPTY) {
            // claim this buffer for writing
            buf.writePos = 0;
            buf.state.storeRelease(BUFFER_FILLING);
        }

        // now in FILLING state, we own this buffer
        s32 available = buf.capacity - buf.writePos;

        if (available <= 0) {
            // buffer is full, flush it and move on
            flushCurrentBuffer();
            continue; //! CRITICAL
        }

        // Copy what fits
        size_t toCopy = (remaining < static_cast<size_t>(available)) 
                        ? remaining 
                        : static_cast<size_t>(available);

        memcpy(buf.data + buf.writePos, src, toCopy);
        buf.writePos += static_cast<s32>(toCopy);

        src += toCopy;
        remaining -= toCopy;
    }
}


// Buffer Flushing (MAIN THREAD initiates)
void Logger::flushCurrentBuffer() {
    Buffer& buf = buffers_[currentBuffer_];
    
    if (buf.writePos == 0) {
        // Nothing to flush
        advanceBuffer();
        return;
    }

    s32 bytesToWrite = buf.writePos;

    // release barrier: ensure all memcpy writes are visible before state change
    buf.state.storeRelease(BUFFER_FLUSHING);

    if (preferAsync_) {        
        FlushTaskArgs* args = new (System::Get().heap) 
            FlushTaskArgs(this, currentBuffer_, bytesToWrite);
        bool queued = loggerTaskThread->Request(FlushBufferTask, args, 0);
        if (!queued) {} // should never happen if queue size > number of buffers (enforced)
    } else {
        // synchronous flush
        if (isFileOpen.loadRelaxed()) {
            Pulsar::IO::sInstance->Write(bytesToWrite, buf.data);
        }
        
        buf.writePos = 0;
        buf.state.storeRelease(BUFFER_EMPTY);
    }

    advanceBuffer();
}

void Logger::advanceBuffer() {
    currentBuffer_ = (currentBuffer_ + 1) % numBuffers_;
}


// Async Flush Task (WORKER THREAD)
void Logger::FlushBufferTask(FlushTaskArgs* args) {
    if (!args) return;

    Logger* logger = args->logger;
    s32 bufferIndex = args->bufferIndex;
    s32 bytesToWrite = args->bytesToWrite;
    Buffer& buf = logger->buffers_[bufferIndex];

    // acquire barrier: ensure we see all data written by main thread
    s32 state = buf.state.loadAcquire();
    bool success = false;

    if (state == BUFFER_FLUSHING && logger->isFileOpen.loadAcquire() && bytesToWrite > 0) {
        success = Pulsar::IO::sInstance->Write(bytesToWrite, buf.data);
    }
    if (!success) {
        //? retry once
        success = Pulsar::IO::sInstance->Write(args->bytesToWrite, buf.data);
    }
    if (!success) {
        logger->stats_.failedFlushes++;
    }

    delete args; //? allocated in main thread, deleted in worker, could cause problems

    // release barrier: main thread will see clean state
    buf.writePos = 0;
    buf.state.storeRelease(BUFFER_EMPTY);
}


void Logger::ForceFlushAll() {
    if (!isFileOpen.loadAcquire()) return;

    for (s32 i = 0; i < numBuffers_; ++i) {
        int fails = 0;
        while (buffers_[i].state.loadAcquire() == BUFFER_FLUSHING && fails > 1000) {
            fails++;
        }
        // too bad, trying to write it now would be a race condition
        if (fails > 1000) {
            buffers_[i].writePos = 0; 
            buffers_[i].state.storeRelease(BUFFER_EMPTY);
        }
    }

    // if current buffer has data, submit it
    Buffer& current = buffers_[currentBuffer_];
    if (current.state.loadRelaxed() == BUFFER_FILLING && current.writePos > 0) {
        // synchronously flush current buffer
        s32 bytesToWrite = current.writePos;
        current.state.storeRelaxed(BUFFER_FLUSHING);
        
        Pulsar::IO::sInstance->Write(bytesToWrite, current.data);
        
        current.writePos = 0;
        current.state.storeRelease(BUFFER_EMPTY);
    }

    currentBuffer_ = 0;
}


}
}