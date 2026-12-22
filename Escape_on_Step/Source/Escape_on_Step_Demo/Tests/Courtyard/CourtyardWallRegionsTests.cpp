#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Courtyard/Layout/CourtyardWallRegions.h"
#include "Misc/AutomationTest.h"
#include "Generation/Courtyard/ISM/CourtyardISMGenerator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardWallRegionsTest,
    "EscapeOnStep.Dungeon.CourtyardWallRegions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardWallRegionsTest::RunTest(const FString&)
{
    const FIntPoint TestSteps[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    FCourtyardPlan Simple;
    for (int32 X = -2; X <= 3; ++X)
    {
        FCourtyardCell Cell;
        Cell.Position = FIntPoint(X, 0);
        Cell.NodeId = X < 0 ? 0 : X > 1 ? 1 : INDEX_NONE;
        Simple.Cells.Add(Cell);
    }
    FCourtyardLink Route;
    Route.From = 0;
    Route.To = 1;
    Route.bAlley = true;
    Route.Cells = {FIntPoint(0, 0), FIntPoint(1, 0)};
    Simple.Links.Add(Route);
    const auto Split = CourtyardWallRegions::Build(Simple);
    TestEqual(TEXT("Straight alley gets one short separator"), Split.AddedTunnels.Num(), 1);
    TestEqual(TEXT("The connected rooms become separate spaces"), Split.RegionCount, 2);
    TestNotEqual(TEXT("Each side keeps its own wall choice"),
        Split.StyleOwnerByCell.FindChecked(FIntPoint(-1, 0)),
        Split.StyleOwnerByCell.FindChecked(FIntPoint(2, 0)));

    const auto EntranceProtected = CourtyardWallRegions::Build(Simple, TSet<FIntPoint>{FIntPoint(0, 0)});
    TestEqual(TEXT("Introduction opening never gets a perpendicular tunnel side wall"), EntranceProtected.AddedTunnels.Num(), 0);
    TestEqual(TEXT("Without a safe separator both sides share one wall style"),
        EntranceProtected.StyleOwnerByCell.FindChecked(FIntPoint(-1, 0)),
        EntranceProtected.StyleOwnerByCell.FindChecked(FIntPoint(2, 0)));

    FCourtyardPlan Touching = Simple;
    Touching.Links.Reset();
    const auto Merged = CourtyardWallRegions::Build(Touching);
    TestEqual(TEXT("Without a tunnel direct contact shares one owner"),
        Merged.StyleOwnerByCell.FindChecked(FIntPoint(-1, 0)),
        Merged.StyleOwnerByCell.FindChecked(FIntPoint(2, 0)));

    // 小部屋と通常部屋の間の3セル通路で、追加トンネルが重なった実例を再現する。
    // 小部屋が接続元・接続先のどちらでも、必須の1本だけを残す。
    for (const bool bSmallAtEnd : {false, true})
    {
        FCourtyardPlan SmallRoomPlan;
        const int32 SmallId = bSmallAtEnd ? 1 : 0;
        const int32 NormalId = 1 - SmallId;
        const FIntPoint SmallPosition(bSmallAtEnd ? 4 : 0, 0);
        const FIntPoint NormalPosition(bSmallAtEnd ? 0 : 4, 0);
        const int32 NormalExpansion = bSmallAtEnd ? -1 : 1;
        SmallRoomPlan.Nodes.SetNum(2);
        auto& SmallNode = SmallRoomPlan.Nodes[SmallId];
        SmallNode.Id = SmallId;
        SmallNode.Min = SmallPosition;
        SmallNode.Size = FIntPoint(1, 1);
        SmallNode.FloorCells = {SmallPosition};
        auto& NormalNode = SmallRoomPlan.Nodes[NormalId];
        NormalNode.Id = NormalId;
        NormalNode.Min = NormalPosition + FIntPoint(FMath::Min(0, NormalExpansion), 0);
        NormalNode.Size = FIntPoint(2, 2);
        NormalNode.FloorCells = {NormalPosition, NormalPosition + FIntPoint(NormalExpansion, 0),
            NormalPosition + FIntPoint(0, 1), NormalPosition + FIntPoint(NormalExpansion, 1)};
        for (const auto& Node : SmallRoomPlan.Nodes)
        {
            for (const FIntPoint P : Node.FloorCells)
            {
                FCourtyardCell Cell;
                Cell.Position = P;
                Cell.NodeId = Node.Id;
                SmallRoomPlan.Cells.Add(Cell);
            }
        }
        FCourtyardLink SmallRoute;
        SmallRoute.From = 0;
        SmallRoute.To = 1;
        SmallRoute.bAlley = true;
        for (int32 X = 1; X <= 3; ++X)
        {
            FCourtyardCell Cell;
            Cell.Position = FIntPoint(X, 0);
            SmallRoomPlan.Cells.Add(Cell);
            SmallRoute.Cells.Add(Cell.Position);
        }
        SmallRoomPlan.Links.Add(SmallRoute);
        const int32 OriginalCellCount = SmallRoomPlan.Cells.Num();
        const auto SmallSplit = CourtyardWallRegions::Build(SmallRoomPlan);
        const FIntPoint RequiredPosition(bSmallAtEnd ? 3 : 1, 0);
        TestTrue(TEXT("Small room separator can be planned"), SmallSplit.Error.IsEmpty());
        TestEqual(TEXT("No second separator on the small-room route"), SmallSplit.AddedTunnels.Num(), 1);
        TestTrue(TEXT("The mandatory small-room tunnel remains"), SmallSplit.AddedTunnels.Contains(RequiredPosition));
        TestEqual(TEXT("Only the small room and normal side form regions"), SmallSplit.RegionCount, 2);
        TestEqual(TEXT("Small room keeps its independent wall owner"),
            SmallSplit.StyleOwnerByCell.FindChecked(SmallPosition), SmallId);
        for (const FIntPoint P : SmallRoute.Cells)
        {
            if (P != RequiredPosition)
            {
                TestEqual(TEXT("Remaining alley belongs to the normal room without an isolated pocket"),
                    SmallSplit.StyleOwnerByCell.FindChecked(P), NormalId);
            }
        }
        TestEqual(TEXT("No floor cells are removed"), SmallRoomPlan.Cells.Num(), OriginalCellCount);

        const auto DoubleSplit = CourtyardWallRegions::Build(SmallRoomPlan, {},
            [](const FCourtyardLink&) { return true; });
        TestTrue(TEXT("Double tunnel remains valid"), DoubleSplit.Error.IsEmpty());
        TestEqual(TEXT("Forced double tunnel occupies two consecutive cells"), DoubleSplit.AddedTunnels.Num(), 2);
        TestEqual(TEXT("No one-cell pocket appears between double tunnel parts"), DoubleSplit.RegionCount, 2);
        for (const auto& Pair : DoubleSplit.AddedTunnels)
        {
            TestEqual(TEXT("Both tunnel pieces refer to the same two-cell link"), Pair.Value.Cells.Num(), 2);
            const auto Delta = Pair.Value.Cells[1] - Pair.Value.Cells[0];
            TestEqual(TEXT("Two tunnel pieces are adjacent"), FMath::Abs(Delta.X) + FMath::Abs(Delta.Y), 1);
        }
    }

    // 分岐・導入保護セルへは、100%指定でもトンネルを延長しない。
    FCourtyardPlan BlockedExtension = Simple;
    const auto NoExtension = CourtyardWallRegions::Build(BlockedExtension, {FIntPoint(1, 0)},
        [](const FCourtyardLink&) { return true; });
    TestTrue(TEXT("Protected cells prevent unsafe double tunnel extension"), NoExtension.AddedTunnels.Num() <= 1);

    // 新しい編集ポイントはBPから呼び出せ、判断関数はBPで上書きできる。
    auto* GeneratorClass = ACourtyardISMGenerator::StaticClass();
    for (const FName Name : {FName(TEXT("SelectNarrowAlleyFacade")), FName(TEXT("ShouldUseDoubleTunnel")),
        FName(TEXT("SpreadSmallBlueprintRooms")), FName(TEXT("CourtyardCellRandom"))})
    {
        const auto* Function = GeneratorClass->FindFunctionByName(Name);
        TestTrue(TEXT("Policy and search helpers are Blueprint callable"), Function && Function->HasAnyFunctionFlags(FUNC_BlueprintCallable));
    }
    auto* Defaults = GetMutableDefault<ACourtyardISMGenerator>();
    const float OldChance = Defaults->DoubleTunnelChance;
    Defaults->DoubleTunnelChance = 0;
    TestFalse(TEXT("Zero tunnel chance never requests two pieces"), Defaults->ShouldUseDoubleTunnel(FIntPoint(3, 7), 0, 1));
    Defaults->DoubleTunnelChance = 1;
    TestTrue(TEXT("Full tunnel chance always requests two pieces before safety checks"), Defaults->ShouldUseDoubleTunnel(FIntPoint(3, 7), 0, 1));
    Defaults->DoubleTunnelChance = OldChance;

    TArray<FCourtyardNode> SpreadRooms;
    SpreadRooms.SetNum(4);
    const FIntPoint Starts[] = {{0,0},{10,0},{4,3},{6,3}};
    for (int32 I = 0; I < 4; ++I)
    {
        auto& Node = SpreadRooms[I]; Node.Id = I; Node.Min = Starts[I];
        Node.Size = I < 2 ? FIntPoint(3,3) : FIntPoint(1,1);
        for (int32 X=0; X<Node.Size.X; ++X)
            for (int32 Y=0; Y<Node.Size.Y; ++Y) Node.FloorCells.Add(Node.Min + FIntPoint(X,Y));
    }
    ACourtyardISMGenerator::SpreadSmallBlueprintRooms(SpreadRooms, 20, 6);
    const auto SmallDelta = SpreadRooms[2].Min - SpreadRooms[3].Min;
    TestTrue(TEXT("Small rooms spread by the requested distance where space is available"), FMath::Abs(SmallDelta.X) + FMath::Abs(SmallDelta.Y) >= 6);
    TestEqual(TEXT("Normal rooms do not move during small-room spreading"), SpreadRooms[0].Min, Starts[0]);
    TestEqual(TEXT("Spreading preserves single-cell room geometry"), SpreadRooms[2].FloorCells.Num(), 1);

    // 元の位置が通常部屋へ接していても、近さの評価値より安全な余白を優先する。
    SpreadRooms[2].Min = FIntPoint(3, 1);
    SpreadRooms[2].FloorCells = {SpreadRooms[2].Min};
    ACourtyardISMGenerator::SpreadSmallBlueprintRooms(SpreadRooms, 20, 6);
    for (const auto& Other : SpreadRooms)
    {
        if (Other.Id == 2) continue;
        const FIntPoint P = SpreadRooms[2].Min;
        const bool bTouches = P.X >= Other.Min.X - 1 && P.X <= Other.Min.X + Other.Size.X &&
            P.Y >= Other.Min.Y - 1 && P.Y <= Other.Min.Y + Other.Size.Y;
        TestFalse(TEXT("An initially touching small room moves to a safe position even if farther from normal rooms"), bTouches);
    }

    // 実際の迷路でも、元の床・経路・周回条件を変えずに境界を作れることを確認する。
    int32 PlansWithMultipleRooms = 0;
    int32 TotalAddedTunnels = 0;
    for (int32 Seed = 0; Seed < 24; ++Seed)
    {
        FCourtyardSettings Settings;
        Settings.RoomChance = 0;
        Settings.MaxRooms = 0;
        FCourtyardPlan Plan;
        FString Error;
        if (!TestTrue(TEXT("Organic layout builds"),
            UCourtyardLayoutLibrary::BuildOrganicCourtyardPlan(Settings, Seed, Plan, Error)))
        {
            AddError(Error);
            continue;
        }
        const auto Regions = CourtyardWallRegions::Build(Plan);
        const auto Again = CourtyardWallRegions::Build(Plan);
        PlansWithMultipleRooms += Regions.RegionCount > 1;
        TotalAddedTunnels += Regions.AddedTunnels.Num();
        TMap<FIntPoint, const FCourtyardCell*> Floors;
        for (const auto& Cell : Plan.Cells)
        {
            Floors.Add(Cell.Position, &Cell);
        }
        for (const auto& Cell : Plan.Cells)
        {
            if (Cell.Kind == ECourtyardCellKind::Tunnel || Regions.AddedTunnels.Contains(Cell.Position))
            {
                continue;
            }
            const int32* Owner = Regions.StyleOwnerByCell.Find(Cell.Position);
            TestTrue(TEXT("Every room and outdoor alley has a valid BP room ID"), Owner && Plan.Nodes.IsValidIndex(*Owner));
            if (!Owner)
            {
                continue;
            }
            TestEqual(TEXT("Region ownership is deterministic"), *Owner, Again.StyleOwnerByCell.FindChecked(Cell.Position));
            for (const auto Step : TestSteps)
            {
                if (const auto NeighborOwner = Regions.StyleOwnerByCell.Find(Cell.Position + Step))
                {
                    TestEqual(TEXT("No wall type boundary without a tunnel"), *Owner, *NeighborOwner);
                }
            }
        }
        for (const auto& Link : Plan.Links)
        {
            if (!Link.bAlley || Link.Cells.IsEmpty()) continue;
            TestTrue(TEXT("Both outdoor ends have tunnels"),
                Regions.AddedTunnels.Contains(Link.Cells[0]) &&
                Regions.AddedTunnels.Contains(Link.Cells.Last()));
        }
        for (const auto& Pair : Regions.AddedTunnels)
        {
            const auto P = Pair.Key;
            const auto Step = TestSteps[Pair.Value.Direction];
            const FIntPoint Side(-Step.Y, Step.X);
            const auto& Segment = Pair.Value.Cells;
            if (Segment.Num() == 2)
            {
                TestTrue(TEXT("Double separator only bridges facing rooms"),
                    Segment[1] == Segment[0] + Step &&
                    Floors.FindChecked(Segment[0] - Step)->NodeId != INDEX_NONE &&
                    Floors.FindChecked(Segment[1] + Step)->NodeId != INDEX_NONE);
            }
            else
            {
                TestEqual(TEXT("Single outdoor separator"), Segment.Num(), 1);
            }
            TestTrue(TEXT("Never converts room floor to a tunnel"), Floors.FindChecked(P)->NodeId == INDEX_NONE);
            TestTrue(TEXT("Both tunnel exits have floor"), Floors.Contains(P - Step) && Floors.Contains(P + Step));
            TestFalse(TEXT("No branch on tunnel left"), Floors.Contains(P + Side));
            TestFalse(TEXT("No branch on tunnel right"), Floors.Contains(P - Side));
            TestTrue(TEXT("Same seed chooses the same separators"), Again.AddedTunnels.Contains(P));
        }
        TestTrue(TEXT("Original floor connectivity and return loops remain valid"),
            UCourtyardLayoutLibrary::ValidateOrganicCourtyardPlan(Plan, Error));
    }
    TestTrue(TEXT("Real layouts keep distinct spaces instead of merging everything"), PlansWithMultipleRooms >= 20);
    TestTrue(TEXT("Real layouts receive short tunnel boundaries"), TotalAddedTunnels > 0);
    AddInfo(FString::Printf(TEXT("24 layouts: %d separated layouts; %d short tunnels"), PlansWithMultipleRooms, TotalAddedTunnels));
    return true;
}
#endif
