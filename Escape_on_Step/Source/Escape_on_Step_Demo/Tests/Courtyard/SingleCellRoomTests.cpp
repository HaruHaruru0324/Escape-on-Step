#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Courtyard/Layout/CourtyardOrganicSearch.h"
#include "Misc/AutomationTest.h"
#include "Generation/Courtyard/Layout/CourtyardWallRegions.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardSingleCellRouteTest,
    "EscapeOnStep.Dungeon.Courtyard.SingleCellRoomRoutes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardSingleCellRouteTest::RunTest(const FString&)
{
    TArray<FCourtyardNode> Rooms;
    TMap<FIntPoint, int32> Owners;
    for (int32 Id = 0; Id < 2; ++Id)
    {
        FCourtyardNode Room;
        Room.Id = Id;
        Room.Min = FIntPoint(3 + Id * 5, 3);
        Room.Size = FIntPoint(1, 1);
        Room.FloorCells.Add(Room.Min);
        Owners.Add(Room.Min, Id);
        Rooms.Add(Room);
    }
    TArray<TArray<FIntPoint>> Used;
    Used.SetNum(2);
    Used[0].Add(Rooms[0].Min);
    Used[1].Add(Rooms[1].Min);
    TSet<FIntPoint> Roads;
    Roads.Add(FIntPoint(3, 2));
    Roads.Add(FIntPoint(8, 2));

    // 室内セルが使用済みでも、未使用の別の面から経路を作れる必要がある。
    CourtyardOrganic::FRoute Route;
    if (!TestTrue(TEXT("Single-cell rooms can acquire a second exit"),
        CourtyardOrganic::FindRoomConnectionRoute(0, 1, Rooms, Owners, Roads, Used, 16, 42, Route)))
    {
        return false;
    }
    TestTrue(TEXT("Route has outside cells"), Route.Cells.Num() > 0);
    if (Route.Cells.Num() > 0)
    {
        TestTrue(TEXT("Start uses a different side"), Route.Cells[0] != FIntPoint(3, 2));
        TestTrue(TEXT("End uses a different side"), Route.Cells.Last() != FIntPoint(8, 2));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardSingleCellWallStyleTest,
    "EscapeOnStep.Dungeon.Courtyard.SingleCellRoomWallIsolation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardSingleCellWallStyleTest::RunTest(const FString&)
{
    FCourtyardPlan Plan;
    FCourtyardNode Normal;
    Normal.Id = 0;
    Normal.Min = FIntPoint(-3, 0);
    Normal.Size = FIntPoint(4, 4);
    Normal.FloorCells.Add(Normal.Min);
    Plan.Nodes.Add(Normal);
    FCourtyardNode Small;
    Small.Id = 1;
    Small.Min = FIntPoint(0, 0);
    Small.Size = FIntPoint(1, 1);
    Small.FloorCells.Add(Small.Min);
    Plan.Nodes.Add(Small);
    for(int32 X=-3; X<=3; ++X)
    {
        FCourtyardCell Cell;
        Cell.Position=FIntPoint(X,0);
        Cell.NodeId=X==-3?0:X==0?1:INDEX_NONE;
        Plan.Cells.Add(Cell);
    }
    const auto Regions=CourtyardWallRegions::Build(Plan);
    TestTrue(TEXT("Every exit can be a straight tunnel"),Regions.Error.IsEmpty());
    TestEqual(TEXT("Both single-room exits get mandatory tunnels"),Regions.AddedTunnels.Num(),2);
    TestEqual(TEXT("Single cell keeps its own wall style"),Regions.StyleOwnerByCell.FindChecked(FIntPoint(0,0)),1);
    TestEqual(TEXT("Road before the room stays Normal"),Regions.StyleOwnerByCell.FindChecked(FIntPoint(-2,0)),0);
    TestEqual(TEXT("Road after the room stays Normal"),Regions.StyleOwnerByCell.FindChecked(FIntPoint(2,0)),0);
    return true;
}
#endif
