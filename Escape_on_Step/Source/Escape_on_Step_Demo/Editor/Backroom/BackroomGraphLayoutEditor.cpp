#if WITH_EDITOR
#include "Editor/Courtyard/Layout/CourtyardCompactGraphEditor.h"
#include "Engine/Blueprint.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"

namespace BackroomGraphLayout
{
    void Apply()
    {
        const TCHAR* Assets[] =
        {
            TEXT("/Game/AutoCreateMap/Room/AutoMapData/Blueprints/BP_Dungeon_Generator_BackRoom"),
            TEXT("/Game/AutoCreateMap/Room/AutoMapData/Blueprints/BP_Backroom_Renderer")
        };
        for (const TCHAR* Path : Assets)
        {
            UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
            if (!BP || !CourtyardCompactGraph::CompactBlueprint(BP,
                FPaths::ProjectSavedDir() / (FString(TEXT("BackroomLayout_")) + BP->GetName() + TEXT(".json")), true))
            {
                UE_LOG(LogTemp, Error, TEXT("BACKROOM_LAYOUT_FAILED %s"), Path);
                return;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("BACKROOM_LAYOUT_COMPLETE"));
    }
}
static FAutoConsoleCommand BackroomLayoutCommand(TEXT("BackroomGraph.Compact"),
    TEXT("Arrange only owned Backroom generator/renderer nodes; preserve every wire and value."),
    FConsoleCommandDelegate::CreateStatic(&BackroomGraphLayout::Apply));
#endif
