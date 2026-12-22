#include "Generation/Courtyard/Layout/CourtyardWallRegions.h"

namespace
{
    const FIntPoint WallRegionSteps[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
}

FCourtyardWallRegions CourtyardWallRegions::Build(const FCourtyardPlan& Plan, const TSet<FIntPoint>& ProtectedCells,
    TFunction<bool(const FCourtyardLink&)> UseDoubleTunnel)
{
    FCourtyardWallRegions Result;
    TMap<FIntPoint, const FCourtyardCell*> Floors;
    for (const auto& Cell : Plan.Cells)
    {
        Floors.Add(Cell.Position, &Cell);
    }

    // 1セルの小部屋は、隣の細道と同じ空間に統合しない。壁・出入口で独立した輪郭を作る。
    TSet<FIntPoint> SingleRoomCells;
    TSet<int32> SingleRoomIds;
    for (const auto& Node : Plan.Nodes)
    {
        if (Node.Size == FIntPoint(1, 1) && Node.FloorCells.Num() == 1)
        {
            SingleRoomCells.Add(Node.FloorCells[0]);
            SingleRoomIds.Add(Node.Id);
        }
    }

    TSet<FIntPoint> RequiredTunnels;
    for (const FIntPoint Small : SingleRoomCells)
    {
        for (int32 Direction=0; Direction<4; ++Direction)
        {
            const FIntPoint Step=WallRegionSteps[Direction];
            const FIntPoint P=Small+Step;
            const auto Neighbor=Floors.Find(P);
            if(!Neighbor)continue;
            const FIntPoint Side(-Step.Y,Step.X);
            if((*Neighbor)->NodeId != INDEX_NONE || !Floors.Contains(P+Step) ||
                Floors.Contains(P+Side) || Floors.Contains(P-Side) || ProtectedCells.Contains(P))
            {
                Result.Error=FString::Printf(TEXT("Small room requires a straight tunnel at %s"),*P.ToString());
                return Result;
            }
            RequiredTunnels.Add(P);
            if((*Neighbor)->Kind==ECourtyardCellKind::Tunnel)continue;
            FCourtyardLink Tunnel;
            Tunnel.From=Floors.FindChecked(Small)->NodeId;
            Tunnel.To=Floors.FindChecked(P+Step)->NodeId;
            Tunnel.Cells.Add(P);Tunnel.bAlley=false;Tunnel.Direction=Direction;Tunnel.Axis=Direction%2;
            Result.AddedTunnels.Add(P,MoveTemp(Tunnel));
        }
    }

    // 曲がったリンク全体は屋外道のまま保持し、両端だけを直線モジュールにする。
    if (Plan.bOrganicLayout)
    {
        for (const auto& Route : Plan.Links)
        {
            if (!Route.bAlley || Route.Cells.IsEmpty()) continue;
            const int32 Count = Route.Cells.Num();
            for (int32 End = 0; End < 2; ++End)
            {
                const int32 Id = End == 0 ? Route.From : Route.To;
                const auto P = Route.Cells[End == 0 ? 0 : Count-1];
                const auto* Floor = Floors.Find(P);
                if (!Floor || (*Floor)->Kind == ECourtyardCellKind::Tunnel) continue;
                for (int32 D = 0; D < 4; ++D)
                {
                    const auto Step = WallRegionSteps[D];
                    const auto* Room = Floors.Find(P-Step);
                    if (!Room || (*Room)->NodeId != Id) continue;
                    const FIntPoint Side(-Step.Y, Step.X);
                    if (!Floors.Contains(P+Step) || Floors.Contains(P+Side) || Floors.Contains(P-Side) ||
                        ProtectedCells.Contains(P) || (Count > 1 && Route.Cells[End == 0 ? 1 : Count-2] != P+Step))
                        continue;

                    FCourtyardLink Segment;
                    Segment.From = Id;
                    Segment.To = End == 0 ? Route.To : Route.From;
                    Segment.Direction = D;
                    Segment.Axis = D % 2;
                    Segment.Cells.Add(P);
                    // 2マス直結は一体として扱い、内部に開口を重ねない。
                    if (Count == 2 && Floors.Contains(P+Step*2) &&
                        Floors.FindChecked(P+Step*2)->NodeId == Segment.To &&
                        !Floors.Contains(P+Step+Side) && !Floors.Contains(P+Step-Side))
                        Segment.Cells.Add(P+Step);
                    for (auto Cell : Segment.Cells)
                    {
                        RequiredTunnels.Add(Cell);
                        Result.AddedTunnels.Add(Cell, Segment);
                    }
                    break;
                }
            }
        }
    }

    // 既存の経路1本につき、中央に近い安全な直線部分を最大1か所選ぶ。
    // 壁だけで段差を隠すのではなく、実際のトンネルモデルと両端の開口を配置する。
    for (const auto& Route : Plan.Links)
    {
        if (!Route.bAlley || Route.Cells.IsEmpty())
        {
            continue;
        }
        // 小部屋の接続用トンネルだけで、この経路の空間はすでに分かれている。
        // さらに中央へ追加すると、2本の間に1セルだけの高い壁の区画が残るため省く。
        const bool bHasRequiredTunnel = Route.Cells.ContainsByPredicate(
            [&RequiredTunnels](const FIntPoint P) { return RequiredTunnels.Contains(P); });
        if (bHasRequiredTunnel)
        {
            continue;
        }

        int32 BestIndex = INDEX_NONE;
        int32 BestDirection = 0;
        int32 BestDistance = MAX_int32;
        for (int32 Index = 0; Index < Route.Cells.Num(); ++Index)
        {
            const FIntPoint P = Route.Cells[Index];
            const FCourtyardCell* const* Found = Floors.Find(P);
            if (!Found || (*Found)->Kind != ECourtyardCellKind::Street ||
                (*Found)->NodeId != INDEX_NONE || Result.AddedTunnels.Contains(P) || ProtectedCells.Contains(P))
            {
                continue;
            }

            int32 NeighborCount = 0;
            bool NearTunnel = false;
            for (const auto Step : WallRegionSteps)
            {
                if (const auto Neighbor = Floors.Find(P + Step))
                {
                    ++NeighborCount;
                    NearTunnel |= (*Neighbor)->Kind == ECourtyardCellKind::Tunnel ||
                                  (*Neighbor)->Kind == ECourtyardCellKind::Room ||
                                  Result.AddedTunnels.Contains(P + Step) || ProtectedCells.Contains(P + Step);
                }
            }
            // 分岐や曲がりに直線モデルを置くと、既存の道を塞いでしまう。
            if (NeighborCount != 2 || NearTunnel)
            {
                continue;
            }
            for (int32 Direction = 0; Direction < 2; ++Direction)
            {
                if (Floors.Contains(P - WallRegionSteps[Direction]) && Floors.Contains(P + WallRegionSteps[Direction]))
                {
                    const int32 Distance = FMath::Abs(2 * Index - (Route.Cells.Num() - 1));
                    if (Distance < BestDistance)
                    {
                        BestIndex = Index;
                        BestDistance = Distance;
                        BestDirection = Direction;
                    }
                }
            }
        }
        if (BestIndex != INDEX_NONE)
        {
            FCourtyardLink Tunnel;
            Tunnel.From = Route.From;
            Tunnel.To = Route.To;
            Tunnel.Cells.Add(Route.Cells[BestIndex]);
            Tunnel.bAlley = false;
            Tunnel.Direction = BestDirection;
            Tunnel.Axis = BestDirection;
            Result.AddedTunnels.Add(Tunnel.Cells[0], MoveTemp(Tunnel));
        }
    }

    // 追加済みの1本を隣接セルへ延長する。離れた2本にはしないため、小さな区画を挟まない。
    // 必須トンネルを先に処理し、候補順も固定して同じSeedの結果を再現する。
    TArray<FIntPoint> TunnelStarts;
    Result.AddedTunnels.GetKeys(TunnelStarts);
    TunnelStarts.Sort([&](FIntPoint A, FIntPoint B)
    {
        if (RequiredTunnels.Contains(A) != RequiredTunnels.Contains(B)) return RequiredTunnels.Contains(A);
        return A.X == B.X ? A.Y < B.Y : A.X < B.X;
    });
    for (const FIntPoint P : TunnelStarts)
    {
        if (!UseDoubleTunnel || !Result.AddedTunnels.Contains(P)) continue;
        const FCourtyardLink Original = Result.AddedTunnels.FindChecked(P);
        if (Original.Cells.Num() != 1 || !UseDoubleTunnel(Original)) continue;
        const FIntPoint Step = WallRegionSteps[Original.Direction];
        const FIntPoint Side(-Step.Y, Step.X);
        for (const int32 Sign : {1, -1})
        {
            const FIntPoint Q = P + Step * Sign;
            const auto Next = Floors.Find(Q);
            if (!Next || (*Next)->Kind != ECourtyardCellKind::Street || (*Next)->NodeId != INDEX_NONE ||
                Result.AddedTunnels.Contains(Q) || ProtectedCells.Contains(Q) ||
                Floors.Contains(Q + Side) || Floors.Contains(Q - Side)) continue;
            const FIntPoint Exit = Q + Step * Sign;
            const auto ExitFloor = Floors.Find(Exit);
            if (!ExitFloor || (*ExitFloor)->Kind == ECourtyardCellKind::Tunnel || Result.AddedTunnels.Contains(Exit)) continue;
            // 延長先の向こうに別トンネルが近い場合、1セルの小区画を新しく残さない。
            const FIntPoint Beyond = Exit + Step * Sign;
            const auto BeyondFloor = Floors.Find(Beyond);
            if ((*ExitFloor)->NodeId == INDEX_NONE &&
                (Result.AddedTunnels.Contains(Beyond) || (BeyondFloor && (*BeyondFloor)->Kind == ECourtyardCellKind::Tunnel))) continue;
            FCourtyardLink Extended = Original;
            Extended.Cells = Sign > 0 ? TArray<FIntPoint>{P, Q} : TArray<FIntPoint>{Q, P};
            Result.AddedTunnels.Add(P, Extended);
            Result.AddedTunnels.Add(Q, Extended);
            break;
        }
    }

    // 「部屋IDが違う」ではなく「トンネルなしで歩いてつながる」を同じ空間の基準にする。
    // 部屋から細道へ進んでも、開けた空間の途中で壁の高さが切り替わらない。
    TMap<FIntPoint, int32> RegionByCell;
    TArray<TArray<FIntPoint>> Regions;
    TArray<int32> Owners;
    for (const auto& Cell : Plan.Cells)
    {
        if (Cell.Kind == ECourtyardCellKind::Tunnel ||
            Result.AddedTunnels.Contains(Cell.Position) || RegionByCell.Contains(Cell.Position))
        {
            continue;
        }
        const int32 RegionId = Regions.Num();
        TArray<FIntPoint> Queue{Cell.Position};
        RegionByCell.Add(Cell.Position, RegionId);
        int32 Owner = INDEX_NONE;
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            const FIntPoint P = Queue[Head];
            const int32 NodeId = Floors.FindChecked(P)->NodeId;
            if (NodeId >= 0 && (Owner == INDEX_NONE || NodeId < Owner))
            {
                Owner = NodeId;
            }
            for (const auto Step : WallRegionSteps)
            {
                const FIntPoint Next = P + Step;
                const auto Neighbor = Floors.Find(Next);
                if (Neighbor && (*Neighbor)->Kind != ECourtyardCellKind::Tunnel &&
                    !Result.AddedTunnels.Contains(Next) && !RegionByCell.Contains(Next) &&
                    !SingleRoomCells.Contains(P) && !SingleRoomCells.Contains(Next))
                {
                    RegionByCell.Add(Next, RegionId);
                    Queue.Add(Next);
                }
            }
        }
        Regions.Add(MoveTemp(Queue));
        Owners.Add(Owner);
    }

    // トンネルを挟んだ細道だけの空間にも、最寄りの部屋の有効なIDを割り当てる。
    // -1をBPのMapへ渡して、勝手にNormalへ戻る従来の経路をなくす。
    TMap<FIntPoint, int32> NearestOwner;
    TArray<FIntPoint> Queue;
    for (const auto& Cell : Plan.Cells)
    {
        const auto Region = RegionByCell.Find(Cell.Position);
        if (Region && Owners[*Region] != INDEX_NONE && !SingleRoomIds.Contains(Owners[*Region]))
        {
            NearestOwner.Add(Cell.Position, Owners[*Region]);
            Queue.Add(Cell.Position);
        }
    }
    for (int32 Head = 0; Head < Queue.Num(); ++Head)
    {
        const FIntPoint P = Queue[Head];
        const int32 Owner = NearestOwner.FindChecked(P);
        for (const auto Step : WallRegionSteps)
        {
            const FIntPoint Next = P + Step;
            if (Floors.Contains(Next) && !NearestOwner.Contains(Next))
            {
                NearestOwner.Add(Next, Owner);
                Queue.Add(Next);
            }
        }
    }
    for (int32 RegionId = 0; RegionId < Regions.Num(); ++RegionId)
    {
        const auto& Region = Regions[RegionId];
        const int32* Nearest = NearestOwner.Find(Region[0]);
        const int32 Owner = Owners[RegionId] != INDEX_NONE ? Owners[RegionId] :
                            (Nearest ? *Nearest : INDEX_NONE);
        for (const auto P : Region)
        {
            Result.StyleOwnerByCell.Add(P, Owner);
        }
    }
    Result.RegionCount = Regions.Num();

    // 別ルートで同じ空間につながるだけの仕切りは不要なので、屋外の道へ戻す。
    TArray<FIntPoint> RedundantCells;
    for (const auto& Pair : Result.AddedTunnels)
    {
        const auto& Tunnel = Pair.Value;
        if (Pair.Key != Tunnel.Cells[0]) continue;
        const FIntPoint Step = WallRegionSteps[Tunnel.Direction];
        // 2連の場合は後半だけが必須のこともある。区間全体で判定する。
        if (Tunnel.Cells.ContainsByPredicate(
            [&RequiredTunnels](FIntPoint Cell) { return RequiredTunnels.Contains(Cell); })) continue;
        const int32 A = RegionByCell.FindChecked(Tunnel.Cells[0] - Step);
        const int32 B = RegionByCell.FindChecked(Tunnel.Cells.Last() + Step);
        if (A == B)
        {
            const int32 Owner = Result.StyleOwnerByCell.FindChecked(Tunnel.Cells[0] - Step);
            for (const FIntPoint Cell : Tunnel.Cells)
            {
                Result.StyleOwnerByCell.Add(Cell, Owner);
                RedundantCells.Add(Cell);
            }
        }
    }
    for (const FIntPoint Cell : RedundantCells) Result.AddedTunnels.Remove(Cell);
    return Result;
}
