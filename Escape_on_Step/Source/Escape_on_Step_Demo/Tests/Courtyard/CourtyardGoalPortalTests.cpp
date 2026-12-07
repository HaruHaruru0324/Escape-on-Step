#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Courtyard/Layout/CourtyardGoalPortals.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardGoalUTest,"EscapeOnStep.Dungeon.CourtyardGoalUShape",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardGoalUTest::RunTest(const FString&)
{
    // 接近路2 + 直線トンネル2 + 曲がり角1 + 横2 + 直線トンネル2 + ゴール1。
    const TArray<FIntPoint> Route={{1,0},{2,0},{3,0},{4,0},{5,0},{5,1},{5,2},{4,2},{3,2},{2,2}};
    for (int32 Rotation=0; Rotation<4; ++Rotation)
    {
        TArray<FIntPoint> Rotated;
        for (auto P : Route)
        {
            for (int32 Turn=0; Turn<Rotation; ++Turn) P=FIntPoint(-P.Y,P.X);
            Rotated.Add(P);
        }
        FCourtyardPlan Plan; Plan.GoalCell=Rotated.Last();
        for (const auto P : Rotated) { FCourtyardCell C; C.Position=P; Plan.Cells.Add(C); }
        const auto Runs=UCourtyardGoalPortals::FindGoalUTunnelRuns(Rotated,Plan);
        if (!TestEqual(TEXT("U has exactly two straight tunnel blocks"),Runs.Num(),2)) return false;
        TestEqual(TEXT("Entry block is two cells"),Runs[0].Cells.Num(),2);
        TestEqual(TEXT("Goal block matches entry block"),Runs[1].Cells.Num(),2);
        TestEqual(TEXT("Blocks are parallel in opposite travel directions"),(Runs[0].Direction+2)%4,Runs[1].Direction);
        TestTrue(TEXT("Goal remains outside tunnel on its own floor"),!Runs[1].Cells.Contains(Plan.GoalCell));
        TestEqual(TEXT("No floor changes"),Plan.Cells.Num(),Route.Num());
        Plan.Cells.RemoveAt(5);
        TestTrue(TEXT("Missing connector floor rejects stale route"),UCourtyardGoalPortals::FindGoalUTunnelRuns(Rotated,Plan).IsEmpty());
    }
    return true;
}
#endif
