#ifndef _ATOMIC_S32_
#define _ATOMIC_S32_

#include <kamek.hpp>

namespace CTTP {
namespace Logging {

class AtomicS32 {
private:
    volatile s32 value_ __attribute__((aligned(4)));

public:
    AtomicS32() : value_(0) {}
    explicit AtomicS32(s32 v) : value_(v) {}

    s32 loadRelaxed() const { 
        return value_; 
    }
    
    void storeRelaxed(s32 val) { 
        value_ = val; 
    }

    s32 loadAcquire() const {
        s32 v = value_;
        asm volatile("sync" ::: "memory");
        return v;
    }

    void storeRelease(s32 val) {
        asm volatile("sync" ::: "memory");
        value_ = val;
    }
};

class AtomicBool {
private:
    // we use s32 instead of bool/s8 to guarantee 4-byte alignment
    // LL/SC only work on 32-bit words and byte stores are not atomic
    // so this is just to have a cleaner interface
    volatile s32 value_ __attribute__((aligned(4)));

public:
    AtomicBool() : value_(0) {}
    explicit AtomicBool(bool v) : value_(v ? 1 : 0) {}

    bool loadRelaxed() const { 
        return value_ != 0; 
    }
    
    void storeRelaxed(bool val) { 
        value_ = val ? 1 : 0; 
    }

    bool loadAcquire() const {
        s32 v = value_;
        asm volatile("sync" ::: "memory");
        return v != 0;
    }
    
    void storeRelease(bool val) {
        asm volatile("sync" ::: "memory");
        value_ = val ? 1 : 0;
    }
};

} // namespace Logging
} // namespace CTTP

#endif // _ATOMIC_S32_