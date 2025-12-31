#ifndef _CSVLOGGER_
#define _CSVLOGGER_

#include <kamek.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/Effect/EffectMgr.hpp>
#include <MarioKartWii/UI/SectionMgr/SectionMgr.hpp>
#include <PulsarEngine/UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <CTTP.hpp>
#include <MarioKartWii/Audio/RaceMgr.hpp>
#include <Logging/Logger.hpp>
#include <Logging/AtomicS32.cpp>

#define VEC3_FIELD(name, func, vec) \
    { name " X", func, &(vec)->x }, \
    { name " Y", func, &(vec)->y }, \
    { name " Z", func, &(vec)->z }

#define QUAT_FIELD(name, func, quat) \
    { name " X", func, &(quat)->x }, \
    { name " Y", func, &(quat)->y }, \
    { name " Z", func, &(quat)->z }, \
    { name " W", func, &(quat)->w }

#define VEC3_NAME(name) \
    name " X", \
    name " Y", \
    name " Z"

#define QUAT_NAME(name) \
    name " X", \
    name " Y", \
    name " Z", \
    name " W"

#define CACHE_LINE 32

namespace CTTP {
namespace Logging {

#pragma pack(push, 1)
struct MemSeqVec3 {
    float x, y, z;
    inline void set(const Vec3& v) {
        x = v.x;
        y = v.y;
        z = v.z;
    }
};
#pragma pack(pop)

#pragma pack(push, 1)
struct MemSeqQuat { // dont need to store x,y,z,w since x+y+z+w=1 so can store and save only 3 of them
    float x, y, z, w;
    inline void set(const Quat& q) {
        x = q.x;
        y = q.y;
        z = q.z;
        w = q.w;
    }
};
#pragma pack(pop)

#pragma pack(push, 1)
struct CSVTestRow {
    u32 time;

    float raceComp;
    float curSpeed;
    float curMult;
    float rotationSpeed;
    float speedNorm;

    u16 kclFlag;
    u16 kclVariant;
    u16 boostDuration;

    u8 canTrick;
    u8 canDrop;
    u8 isOnBoostRamp;
    u8 isOnJumpPad;
    u8 hasMTBoost;
    u8 isOverZipper;
    u8 isInCannon;
    u8 isOffroad;

    MemSeqVec3 position;
    MemSeqVec3 speed;
    MemSeqVec3 acceleration0;
    MemSeqVec3 normalAcceleration;
    MemSeqVec3 rotVec0;
    MemSeqVec3 rotVec1;
    MemSeqQuat specialRot;
    MemSeqQuat fullRot;
};
#pragma pack(pop)

static const char* const fieldnames[] = {
    "Time",
    "Race Completion %",
    "Engine Speed",
    "Speed Multiplier",
    "Rotation Speed",
    "Normalized Speed",
    
    "KCL Flag",
    "KCL Variant",
    "Boost Duration",
    
    "Can Trick",
    "Can Drop",
    "Is On Boost Ramp",
    "Is On JumpPad",
    "Has MT Boost",
    "Is Over Zipper",
    "Is In Cannon",
    "Is Offroad",
    
    VEC3_NAME("Position"),
    VEC3_NAME("Speed"),
    VEC3_NAME("acceleration0"),
    VEC3_NAME("Normal Acceleration"),
    VEC3_NAME("rotVec0"),
    VEC3_NAME("rotVec1"),
    QUAT_NAME("Special Rot"),
    QUAT_NAME("Full Rot"),
};

static const char* const fieldTypes[] = {
    "u32",
    "float",
    "float",
    "float",
    "float",
    "float",
    "u16",
    "u16",
    "u16",
    "u8",
    "u8",
    "u8",
    "u8",
    "u8",
    "u8",
    "u8",
    "u8",
    "vec3",
    "vec3",
    "vec3",
    "vec3",
    "vec3",
    "vec3",
    "quat",
    "quat",
};

typedef struct {
    const char* name;
    int (*formatter)(char* buffer, size_t bufferSize, void* value);
    void* value;
} FieldInfo;

class CSVLogger : public Logger {
private:
    Pulsar::PulsarId lastPulsarId;
    u32 lastCourseSize;
    u32 lastVrcornSize;

    Pulsar::PulsarId curPulsarId;
    u32 curCourseSize;
    u32 curVrcornSize;

    Effects::Player* playerEffect;

    void WriteRaceConstData(); //TODO fix

public:
    u8 playerId;
    int lenLine; //TODO remove
    char logLine[1024];
    CSVTestRow row;
    static const FieldInfo fields[];
    // static constexpr size_t numFields = sizeof(fields) / sizeof(FieldInfo);

    CSVLogger::CSVLogger(const int _NUM_BUFFERS = 8, const int _BUFFER_SIZE = 1024*64, const bool _preferAsync = true);
    ~CSVLogger() override;

    void StartSession() override;
    void GenerateLog();
    void Update();
    void GenerateFileName() override;

    // void EndSession() override;
    void RotateFileOnRaceChange();
};

static int utf16_to_utf8(const wchar_t* wstr, char* out, int out_size);

static int formatFloat(char* buffer, size_t bufferSize, void* value);
static int formatU32(char* buffer, size_t bufferSize, void* value);
static int formatU16(char* buffer, size_t bufferSize, void* value);
static int formatU8(char* buffer, size_t bufferSize, void* value);

} // namespace Logging
} // namespace CTTP


#endif // _CSVLOGGER_