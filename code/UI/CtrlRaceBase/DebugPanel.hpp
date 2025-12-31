#ifndef _DEBUGPANEL_
#define _DEBUGPANEL_
#include <kamek.hpp>
#include <MarioKartWii/Kart/KartManager.hpp>
#include <MarioKartWii/UI/SectionMgr/SectionMgr.hpp>
#include <PulsarEngine/UI/CtrlRaceBase/CustomCtrlRaceBase.hpp>
#include <CTTP.hpp>

#include <Logging/CSVLogger.hpp>

//Debug Panel
namespace CTTP {
namespace UI {
class CtrlRaceDebug : public CtrlRaceBase {
public:
    void OnUpdate() override;
    void InitSelf() override;
    static u32 Count();
    static void Create(Page& page, u32 index, u32 count);

    CtrlRaceDebug() : framesOffroad(0) {}
    void Load(DebugSettingPANEL type);
    DebugSettingPANEL type;
    u32 framesOffroad;
    float minOffSpeed;

    // logging is here FOR NOW because this allows to only log during races
    // this will be removed from debugpanel in order to decouple them and allow debugpanel to only serve it's purpose
    // once proper module / system registering will be set up
    CTTP::Logging::CSVLogger logger;
    u8* playerIds;
};
}//namespace UI
}//namespace CTTP

#endif