#include <MarioKartWii/Item/ItemManager.hpp>
#include <MarioKartWii/CourseMgr.hpp>
#include <MarioKartWii/Race/RaceInfo/RaceInfo.hpp>
#include </MarioKartWii/Race/RaceData.hpp>
#include <MarioKartWii/UI/Ctrl/CtrlRace/CtrlRaceTime.hpp>
#include <PulsarEngine/SlotExpansion/CupsConfig.hpp>
#include <PulsarEngine/SlotExpansion/UI/ExpansionUIMisc.hpp>
#include <PulsarEngine/Settings/Settings.hpp>
#include <PulsarEngine/IO/IO.hpp>
#include <PulsarEngine/UI/UI.hpp>
#include <MarioKartWii/Archive/ArchiveHolder.hpp>
#include <Logging/CSVLogger.hpp>

namespace CTTP {
namespace Logging {

namespace {
    u32 time;
    float raceComp;
    u16 kclFlag;
    u16 kclVariant;

    u8 canTrick;
    u8 canDrop;

    Vec3 position;

    float curSpeed;
    float curMult;

    u8 isOffroad;
    u8 isOnBoostRamp;
    u8 isOnJumpPad;
    u8 hasMTBoost;
    u8 isOverZipper;
    u8 isInCannon;

    u16 boostDuration;

    float rotationSpeed;

    Vec3 acceleration0;
    
    Vec3 rotVec0;
    Vec3 rotVec1;
    float speedNorm;
    Vec3 speed;
    Quat fullRot;
    Vec3 normalAcceleration;
    Quat specialRot;
}


CSVLogger::CSVLogger(const int _NUM_BUFFERS, const int _BUFFER_SIZE, const bool _preferAsync) : 
    Logger(_NUM_BUFFERS, _BUFFER_SIZE, _preferAsync), 
    lastPulsarId(Pulsar::PULSARID_NONE), lastCourseSize(-1), lastVrcornSize(-1), lenLine(0) {}


CSVLogger::~CSVLogger() {
    EndSession();
}

void CSVLogger::Update() {
    this->curPulsarId = Pulsar::CupsConfig::sInstance->winningCourse;
    #define COURSEMGR_INSTANCE_ADDR 0x809c2f44
    CourseMgr* courseMgr = *reinterpret_cast<CourseMgr**>(COURSEMGR_INSTANCE_ADDR);
    this->curCourseSize = courseMgr->courseBRRES.data->fileHeader.fileSize;
    this->curVrcornSize = courseMgr->vrcornBRRES.data->fileHeader.fileSize;

    if(this->curPulsarId != this->lastPulsarId || this->curCourseSize != this->lastCourseSize || this->curVrcornSize != this->lastVrcornSize) {
        RotateFileOnRaceChange();
    }
}

void CSVLogger::GenerateLog() {
    lenLine = 0;

    // from DebugPanel
    const RaceInfoPlayer* raceinfoPlayer = RaceInfo::sInstance->players[this->playerId];
    row.raceComp = raceinfoPlayer->raceCompletion;
    const u8 ITPT = Item::Manager::sInstance->players[this->playerId].itemPoint.ITPT;

    const Kart::Pointers& pointers = Kart::Manager::sInstance->players[this->playerId]->pointers;
    const Audio::KartActor* kartActor = pointers.kartActor;
    row.kclFlag = kartActor->kclFlag;
    row.kclVariant = kartActor->variant;

    const u32 frontCollisionType = pointers.wheels[0]->wheelPhysics->hitboxGroup->collisionData.types;
    const u32 backCollisionType = pointers.wheels[1]->wheelPhysics->hitboxGroup->collisionData.types;
    row.canTrick = (kclFlag == 0x7 || kclFlag == 0x6 || (frontCollisionType & 0x8) || (backCollisionType & 0x8)) ? 1 : 0;
    row.canDrop = KMP::Manager::sInstance->itptSection->holdersArray[ITPT]->raw->setting2 & 1 != 0 ? 0 : 1;

    Kart::Physics* kartPhysics = pointers.kartBody->kartPhysicsHolder->physics;
    // position = kartPhysics->position;
    row.position.set(kartPhysics->position);
    const Kart::Movement* mov = pointers.kartMovement;
    row.curSpeed = nw4r::ut::Abs(mov->engineSpeed);
    row.curMult = mov->kclSpeedFactor * 100.0f;

    row.isOffroad = (kclFlag >= 2 && kclFlag <= 4 && curMult < 100.0f && curSpeed < mov->baseSpeed) ? 1 : 0;
    
    row.time = (static_cast<u32>(RaceInfo::sInstance->timerMgr->timers[0].minutes) * 60 * 1000) +
            (static_cast<u32>(RaceInfo::sInstance->timerMgr->timers[0].seconds) * 1000) +
            static_cast<u32>(RaceInfo::sInstance->timerMgr->timers[0].milliseconds);


    #define EFFECTSMGR_INSTANCE_ADDR 0x809c21d0
    Effects::Mgr* effectsMgr = *reinterpret_cast<Effects::Mgr**>(EFFECTSMGR_INSTANCE_ADDR);

    for (u32 i = 0; i < effectsMgr->playerCount; ++i) {
        if (effectsMgr->players[i]->playerId == this->playerId) {
            this->playerEffect = effectsMgr->players[i];
            break;
        }
    }

    // bit pack this
    row.isOnBoostRamp = this->playerEffect->isOnBoostRamp ? 1 : 0; // was "true" : "false"; before but can save 3-4 char*5*12 ~180 per frame is good+allow bitpack so ~ /8
    row.isOnJumpPad = this->playerEffect->isOnJumpPad ? 1 : 0; //static_cast<u>(this->playerEffect->isOnJumpPad ? 1 : 0);
    row.hasMTBoost = this->playerEffect->hasMTBoost ? 1 : 0;
    row.isOverZipper = this->playerEffect->isOverZipper ? 1 : 0;
    row.isInCannon = this->playerEffect->isInCannon ? 1 : 0;
    row.boostDuration = this->playerEffect->boostDuration;

    row.speed.set(kartPhysics->speed);
    row.speedNorm = kartPhysics->speedNorm;
    row.acceleration0.set(kartPhysics->acceleration0);
    row.normalAcceleration.set(kartPhysics->normalAcceleration);
    row.rotationSpeed = kartPhysics->rotationSpeed;
    row.rotVec0.set(kartPhysics->rotVec0);
    row.rotVec1.set(kartPhysics->rotVec1);
    row.fullRot.set(kartPhysics->fullRot);
    row.specialRot.set(kartPhysics->specialRot);

    WriteLog(&row, sizeof(CSVTestRow));
}

void CSVLogger::WriteRaceConstData() {
    const u8 maxLap = RaceData::sInstance->racesScenario.settings.lapCount;

    char dataFilePath[64];
    strcpy(dataFilePath, this->filePath);
    strcat(dataFilePath, "_const.json");
    
    bool ret = Pulsar::IO::sInstance->OpenFile(dataFilePath, Pulsar::FILE_MODE_WRITE);
    if (!ret) {
        ret = Pulsar::IO::sInstance->CreateAndOpen(dataFilePath, Pulsar::FILE_MODE_WRITE);
    }
    if (ret) {
        int len = 0;
        char csvHeaders[1024];
        len += snprintf(csvHeaders, sizeof(csvHeaders), "{\"header\":\"");
        
        // for (int i = 1; i <= RaceData::sInstance->racesScenario.playerCount; ++i) {
        // }
        size_t numHeaders = sizeof(fieldnames) / sizeof(fieldnames[0]);
        for (int j = 0; j < numHeaders; ++j) {
            len += snprintf(csvHeaders + len, sizeof(csvHeaders) - len, "%s%s", fieldnames[j], 
            (j < numHeaders - 1) ? "," : "\","); //fields[j].name    
        }
        Pulsar::IO::sInstance->Write(len, csvHeaders);
        len = 0;

        // len = snprintf(csvHeaders-1, sizeof(csvHeaders), "\",");
        len += snprintf(csvHeaders + len, sizeof(csvHeaders) - len, "\"format\":\"");

        size_t numTypes = sizeof(fieldTypes) / sizeof(fieldTypes[0]); // should be equal to numHeaders
        for (int i = 0; i < numTypes; ++i) {
            len += snprintf(csvHeaders + len, sizeof(csvHeaders) - len, "%s%s", fieldTypes[i], 
            (i < numTypes - 1) ? "," : "\",");    
        }

        Pulsar::IO::sInstance->Write(len, csvHeaders);

        // Item::Manager::sInstance->players[this->playerId].itemPoint.position may not need ITPT stuff
        // const u8 ITPTPoint = Item::Manager::sInstance->players[this->playerId].itemPoint.ITPT;
        // const Vec3& position = KMP::Manager::sInstance->itptSection->holdersArray[ITPTPoint]->raw->position;
        // key: initialITPTPoint

        nw4r::g3d::ResFile file;
        nw4r::g3d::ResMdl mdl;
        file.data = reinterpret_cast<nw4r::g3d::ResFileData*>(ArchiveRoot::sInstance->GetFile(ARCHIVE_HOLDER_COURSE, "map_model.brres", 0));
        mdl = file.GetResMdl("map");
        const nw4r::math::VEC3& mapMinVol =  mdl.data->info.minVolume;
        const nw4r::math::VEC3& mapMaxVol =  mdl.data->info.maxVolume;

        file.data = reinterpret_cast<nw4r::g3d::ResFileData*>(ArchiveRoot::sInstance->GetFile(ARCHIVE_HOLDER_COURSE, "course_model.brres", 0));
        mdl = file.GetResMdl("course");
        const nw4r::math::VEC3& courseMinVol =  mdl.data->info.minVolume;
        const nw4r::math::VEC3& courseMaxVol =  mdl.data->info.maxVolume;

        char line[4096];
        int lineLength = 0;
        // char& path = ArchiveRoot::sInstance->loadHandles[ARCHIVE_HOLDER_COURSE].archivePath; => this holds "/Scene/UI/Race"
        
        // shouldnt need y coords but why not add them
        lineLength += snprintf(line + lineLength, sizeof(line) - lineLength, "\"mapMinVolume\":[%f,%f,%f], \"mapMaxVolume\":[%f,%f,%f], \"courseMinVolume\":[%f,%f,%f], \"courseMaxVolume\":[%f,%f,%f], ", mapMinVol.x,mapMinVol.y,mapMinVol.z, mapMaxVol.x,mapMaxVol.y,mapMaxVol.z, courseMinVol.x,courseMinVol.y,courseMinVol.z, courseMaxVol.x,courseMaxVol.y,courseMaxVol.z);

        lineLength += snprintf(line + lineLength, sizeof(line) - lineLength, "\"maxLap\":%d,\"players\":{", maxLap);
        
        // KMP::Manager::sInstance->ktptSection->holdersArray[KTPT]->raw->playerId;
        for (u32 i = 0; i < RaceData::sInstance->racesScenario.playerCount; ++i) {
            // RaceDataPlayer player = RaceData::sInstance->racesScenario.players[i];
            char playerKey[64];
            snprintf(playerKey, sizeof(playerKey), "%d", i);

            int kartId = RaceData::sInstance->racesScenario.players[i].kartId;
            int characterId = RaceData::sInstance->racesScenario.players[i].characterId;

            lineLength += snprintf(line + lineLength, sizeof(line) - lineLength,
                                "\"%s\":{\"kartId\":%d,\"characterId\":%d,\"PlayerType\":%d}%s",
                                playerKey, kartId, characterId, RaceData::sInstance->racesScenario.players[i].playerType,
                                (i < RaceData::sInstance->racesScenario.playerCount - 1) ? "," : ""); // Add comma if not the last player
        }

        lineLength += snprintf(line + lineLength, sizeof(line) - lineLength, "}}");

        Pulsar::IO::sInstance->Write(lineLength, line);
        Pulsar::IO::sInstance->Close();
    }
}

void CSVLogger::StartSession() {
    WriteRaceConstData();

    char dataFilePath[64];
    strcpy(dataFilePath, this->filePath);
    strcat(dataFilePath, ".csv"); // '.bin'
    this->isFileOpen.storeRelease(Pulsar::IO::sInstance->OpenFile(dataFilePath, Pulsar::FILE_MODE_WRITE));
    if (!this->isFileOpen.loadRelaxed()) {
        this->isFileOpen.storeRelease(Pulsar::IO::sInstance->CreateAndOpen(dataFilePath, Pulsar::FILE_MODE_WRITE));
    }
    if (!this->isFileOpen.loadRelaxed()) return;
}


void CSVLogger::RotateFileOnRaceChange() {
    GenerateFileName();
    this->lastPulsarId = this->curPulsarId;
    this->lastCourseSize = this->curCourseSize;
    this->lastVrcornSize = this->curVrcornSize;
    EndSession();
    StartSession();
}


//TODO (fixed soon) this is a track signature, we are missing a race instance id, it'll collide the moment a track is played twice
void CSVLogger::GenerateFileName() { // playerId was part of it
    snprintf(this->filePath, sizeof(this->filePath), "%u_%u_%u", 
    this->curPulsarId, this->curCourseSize, this->curVrcornSize);
}

static int formatFloat(char* buffer, size_t bufferSize, void* value) {
    return snprintf(buffer, bufferSize, "%f", *(float*)value);
}

static int formatU32(char* buffer, size_t bufferSize, void* value) {
    return snprintf(buffer, bufferSize, "%u", *(u32*)value);
}

static int formatU16(char* buffer, size_t bufferSize, void* value) {
    return snprintf(buffer, bufferSize, "%u", *(u16*)value);
}

static int formatU8(char* buffer, size_t bufferSize, void* value) {
    return snprintf(buffer, bufferSize, "%u", *(u8*)value);
}
} // namespace Logging
} // namespace CTTP