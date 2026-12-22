#include "Generation/Courtyard/Layout/CourtyardRoomShapes.h"

namespace
{
    const FIntPoint Steps[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

    bool Connected(const TSet<FIntPoint>& Floor)
    {
        if (Floor.IsEmpty())
        {
            return false;
        }
        TArray<FIntPoint> Queue{*Floor.CreateConstIterator()};
        TSet<FIntPoint> Seen{Queue[0]};
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            for (const auto Step : Steps)
            {
                const FIntPoint Next = Queue[Head] + Step;
                if (Floor.Contains(Next) && !Seen.Contains(Next))
                {
                    Seen.Add(Next);
                    Queue.Add(Next);
                }
            }
        }
        return Seen.Num() == Floor.Num();
    }

    bool HasTwoCellWidth(const TSet<FIntPoint>& Floor)
    {
        for (const auto P : Floor)
        {
            bool Supported = false;
            for (int32 X : {-1, 1})
            {
                for (int32 Y : {-1, 1})
                {
                    Supported |= Floor.Contains(P + FIntPoint(X, 0)) &&
                                 Floor.Contains(P + FIntPoint(0, Y)) &&
                                 Floor.Contains(P + FIntPoint(X, Y));
                }
            }
            if (!Supported)
            {
                return false;
            }
        }
        return true;
    }
}

TArray<FIntPoint> UCourtyardRoomShapes::MakeHybridRoomFloor(
    const TArray<FIntPoint>& OriginalFloor, int32 LayoutSeed, int32 RoomId, int32 NarrowingLength)
{
    // BPの既存ノードとの互換性のため入口は残す。
    // 通常区画は生成元の幅2セルを維持し、1セルへの削り込みは行わない。
    // 1×1小部屋や区画間の接続経路を拡大する処理ではない。
    return OriginalFloor;
}

int32 UCourtyardRoomShapes::FillEnclosedRoomHoles(FCourtyardPlan& Plan)
{
    TSet<FIntPoint> Floor;
    for (const auto& Cell : Plan.Cells)
    {
        Floor.Add(Cell.Position);
    }
    int32 Filled = 0;
    for (auto& Node : Plan.Nodes)
    {
        // 他区画が近くにあっても、自室の外へ開くU字のくぼみは埋めない。
        const TSet<FIntPoint> RoomFloor(Node.FloorCells);
        const FIntPoint Min = Node.Min - FIntPoint(1, 1);
        const FIntPoint Max = Node.Min + Node.Size;
        if (int64(Node.Size.X + 2) * (Node.Size.Y + 2) > 262144)
        {
            continue;
        }
        TArray<FIntPoint> Queue;
        TSet<FIntPoint> Outside;
        // 「部屋の外へ開く」と「マップ全体の外へ開く」は別。
        // 部屋の周囲1セルへ達するくぼみは、遠くの周回路に囲まれていても埋めない。
        for (int32 X = Min.X; X <= Max.X; ++X)
        {
            for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
            {
                const FIntPoint P(X, Y);
                if ((X == Min.X || X == Max.X || Y == Min.Y || Y == Max.Y) && !RoomFloor.Contains(P))
                {
                    Outside.Add(P);
                    Queue.Add(P);
                }
            }
        }
        for (int32 Head = 0; Head < Queue.Num(); ++Head)
        {
            for (const auto Step : Steps)
            {
                const auto Next = Queue[Head] + Step;
                if (Next.X >= Min.X && Next.X <= Max.X && Next.Y >= Min.Y && Next.Y <= Max.Y &&
                    !RoomFloor.Contains(Next) && !Outside.Contains(Next))
                {
                    Outside.Add(Next);
                    Queue.Add(Next);
                }
            }
        }
        for (int32 X = Node.Min.X; X < Node.Min.X + Node.Size.X; ++X)
        {
            for (int32 Y = Node.Min.Y; Y < Node.Min.Y + Node.Size.Y; ++Y)
            {
                const FIntPoint P(X, Y);
                if (!Floor.Contains(P) && !Outside.Contains(P))
                {
                    Node.FloorCells.Add(P);
                    FCourtyardCell Cell;
                    Cell.Position = P;
                    Cell.Kind = Node.Kind;
                    Cell.NodeId = Node.Id;
                    Plan.Cells.Add(Cell);
                    Floor.Add(P);
                    ++Filled;
                }
            }
        }
    }
    if (!Filled)
    {
        return 0;
    }

    // 穴を埋めた結果、既存トンネルの側面へ床が接したら、その経路は屋外通路へ戻す。
    // 横へ道があるのに直線トンネルの側壁で塞ぐ事故を防ぐ。
    for (auto& Link : Plan.Links)
    {
        if (Link.bAlley || Link.Direction < 0 || Link.Direction >= 4)
        {
            continue;
        }
        const auto Step = Steps[Link.Direction];
        const FIntPoint Side(-Step.Y, Step.X);
        bool SideOpened = false;
        for (const auto P : Link.Cells)
        {
            SideOpened |= Floor.Contains(P + Side) || Floor.Contains(P - Side);
        }
        if (SideOpened)
        {
            Link.bAlley = true;
        }
    }
    for (auto& Cell : Plan.Cells)
    {
        if (Cell.Kind == ECourtyardCellKind::Tunnel && Plan.Links.IsValidIndex(Cell.LinkId) &&
            Plan.Links[Cell.LinkId].bAlley)
        {
            Cell.Kind = ECourtyardCellKind::Street;
            Cell.LinkId = INDEX_NONE;
        }
    }
    return Filled;
}

int32 UCourtyardRoomShapes::RemovePlainRectangularRooms(FCourtyardPlan& Plan, const TArray<FIntPoint>& ProtectedCells)
{
    TSet<FIntPoint> All;
    TMap<FIntPoint, int32> Owners;
    for (const auto& Cell : Plan.Cells)
    {
        All.Add(Cell.Position);
        Owners.Add(Cell.Position, Cell.NodeId);
    }
    int32 Changed = 0;
    for (auto& Node : Plan.Nodes)
    {
        TSet<FIntPoint> Floor(Node.FloorCells);
        const auto BroadCount = [](const TSet<FIntPoint>& Cells)
        {
            int32 Count = 0;
            for (const auto P : Cells)
            {
                bool Full = true;
                for (int32 X = 0; X < 3 && Full; ++X)
                {
                    for (int32 Y = 0; Y < 3; ++Y)
                    {
                        Full &= Cells.Contains(P + FIntPoint(X, Y));
                    }
                }
                Count += Full;
            }
            return Count;
        };
        const FIntPoint Min = Node.Min - FIntPoint(1, 1);
        const FIntPoint Max = Node.Min + Node.Size;
        TSet<FIntPoint> Outside;
        TArray<FIntPoint> Open;
        for (int32 X = Min.X; X <= Max.X; ++X)
        {
            for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
            {
                const FIntPoint P(X, Y);
                if ((X == Min.X || X == Max.X || Y == Min.Y || Y == Max.Y) && !All.Contains(P))
                {
                    Outside.Add(P);
                    Open.Add(P);
                }
            }
        }
        const auto ExpandOutside = [&]()
        {
            for (int32 Head = 0; Head < Open.Num(); ++Head)
            {
                for (const auto Step : Steps)
                {
                    const auto Next = Open[Head] + Step;
                    if (Next.X >= Min.X && Next.X <= Max.X && Next.Y >= Min.Y && Next.Y <= Max.Y &&
                        !All.Contains(Next) && !Outside.Contains(Next))
                    {
                        Outside.Add(Next);
                        Open.Add(Next);
                    }
                }
            }
        };
        if (BroadCount(Floor) > 0)
        {
            ExpandOutside();
        }
        bool NodeChanged = false;
        // 3×3以上の見通せる広場を、外へ開いた切り欠きで細いL/U字の輪郭へ戻す。
        // 既存の幅1～2セルの帯は対象外。入口・開始・ゴールを残し、削除後の室内接続も確認する。
        // 床のない島を部屋の中に作るのではなく、壁の輪郭そのものをL/U字へ戻す。
        for (int32 Pass = 0; Pass < 8 && BroadCount(Floor) > 0; ++Pass)
        {
            TSet<FIntPoint> Protected{Plan.StartCell, Plan.GoalCell};
            Protected.Append(ProtectedCells);
            for (const auto P : Floor)
            {
                for (const auto Step : Steps)
                {
                    if (const auto Owner = Owners.Find(P + Step); Owner && *Owner != Node.Id)
                    {
                        Protected.Add(P);
                    }
                }
            }
            TArray<FIntPoint> Best;
            int32 BestBroad = BroadCount(Floor);
            for (int32 Direction = 0; Direction < 4; ++Direction)
            {
                const FIntPoint Inward = Steps[Direction];
                const bool AlongX = Inward.X != 0;
                const int32 Length = AlongX ? Node.Size.X : Node.Size.Y;
                const int32 SideLength = AlongX ? Node.Size.Y : Node.Size.X;
                // 幅1・2の切り欠きを比較し、残る床が幅2セルを保つものだけ採用する。
                for (int32 CutWidth = 1; CutWidth <= 2; ++CutWidth)
                for (int32 Offset = 0; Offset + CutWidth <= SideLength; ++Offset)
                {
                    for (int32 Depth = 1; Depth <= FMath::Min(4, Length - 1); ++Depth)
                    {
                        TArray<FIntPoint> Remove;
                        bool Safe = true;
                        for (int32 Side = 0; Side < CutWidth && Safe; ++Side)
                        {
                            FIntPoint Edge = Node.Min;
                            if (AlongX)
                            {
                                Edge.X += Inward.X > 0 ? 0 : Node.Size.X - 1;
                                Edge.Y += Offset + Side;
                            }
                            else
                            {
                                Edge.Y += Inward.Y > 0 ? 0 : Node.Size.Y - 1;
                                Edge.X += Offset + Side;
                            }
                            // 外側に別の床があれば、空白を作っても穴になるため採用しない。
                            if (!Outside.Contains(Edge - Inward))
                            {
                                Safe = false;
                                break;
                            }
                            for (int32 D = 0; D < Depth; ++D)
                            {
                                const auto P = Edge + Inward * D;
                                if (Protected.Contains(P) || (All.Contains(P) && !Floor.Contains(P)))
                                {
                                    Safe = false;
                                    break;
                                }
                                if (Floor.Contains(P))
                                {
                                    Remove.Add(P);
                                }
                            }
                        }
                        if (!Safe || Remove.IsEmpty())
                        {
                            continue;
                        }
                        TSet<FIntPoint> Candidate = Floor;
                        for (const auto P : Remove)
                        {
                            Candidate.Remove(P);
                        }
                        if (!Connected(Candidate) || !HasTwoCellWidth(Candidate))
                        {
                            continue;
                        }
                        const int32 Broad = BroadCount(Candidate);
                        if (Broad < BestBroad || (Broad == BestBroad && !Best.IsEmpty() && Remove.Num() < Best.Num()))
                        {
                            BestBroad = Broad;
                            Best = MoveTemp(Remove);
                        }
                    }
                }
            }
            if (Best.IsEmpty())
            {
                break;
            }
            TSet<FIntPoint> Removed(Best);
            for (const auto P : Best)
            {
                Floor.Remove(P);
                All.Remove(P);
                Owners.Remove(P);
                Outside.Add(P);
                Open.Add(P);
            }
            Node.FloorCells.RemoveAll([&](FIntPoint P) { return Removed.Contains(P); });
            Plan.Cells.RemoveAll([&](const FCourtyardCell& Cell) { return Removed.Contains(Cell.Position); });
            ExpandOutside();
            NodeChanged = true;
        }
        Changed += NodeChanged;
    }
    return Changed;
}

/** 原点基準で部屋の床を作る */
bool UCourtyardRoomShapes::BuildRoomFloorShape(
	ECourtyardRoomFloorShape	Shape, 
	FIntPoint					BaseSize,
	int32						QuarterTurns, 
	FIntPoint&					ActualSize,
	TArray<FIntPoint>&			LocalFloorCells)
{
	ActualSize = FIntPoint::ZeroValue;
	LocalFloorCells.Reset();

	constexpr int32 LaneWidth = 2;

	if (Shape == ECourtyardRoomFloorShape::Small)
	{
		BaseSize = FIntPoint(1, 1);
	}
	else
	{
		// 不正な寸法や、極端に大きい配列をはじく
		if (BaseSize.X < 0 || BaseSize.Y < 0 ||
			BaseSize.X >= 128 || BaseSize.Y >= 128)
		{
			return false;
		}

		switch (Shape)
		{
			// 使わない
		case ECourtyardRoomFloorShape::Small:
			break;
		case ECourtyardRoomFloorShape::Rectanble:
			// 正方形は認めず、短辺2の長方形に限定
			if (FMath::Min(BaseSize.X, BaseSize.Y) != LaneWidth ||
				FMath::Max(BaseSize.X, BaseSize.Y) <= LaneWidth)
			{
				return false;
			}
			break;
		case ECourtyardRoomFloorShape::LShape:
			// 両方向に曲がりとして認識できる長さを確保する
			if (BaseSize.X < LaneWidth * 2 ||
				BaseSize.Y < LaneWidth * 2)
			{
				return false;
			}
			break;
		case ECourtyardRoomFloorShape::UShape:
			// 上下の帯が重ならず、間に空白を残せる寸法が必要
			if (BaseSize.X < LaneWidth * 2 ||
				BaseSize.Y < LaneWidth * 2 + 1)
			{
				return false;
			}
			break;
		default:
			return false;
			break;
		}
	}

	// 下側の帯と上側の帯を組み合わせ、U字だけ上側も追加する
	for (int32 X = 0; X < BaseSize.X; ++X)
	{
		for (int32 Y = 0; Y < BaseSize.Y; ++Y)
		{
			bool bInclude = false;

			switch (Shape)
			{
			case ECourtyardRoomFloorShape::Small:
			case ECourtyardRoomFloorShape::Rectanble:
				bInclude = true;
				break;
			case ECourtyardRoomFloorShape::LShape:
				bInclude = Y < LaneWidth || X >= BaseSize.X - LaneWidth;
				break;
			case ECourtyardRoomFloorShape::UShape:
				bInclude = Y < LaneWidth || X >= BaseSize.X - LaneWidth || Y >= BaseSize.Y - LaneWidth;
				break;
			default:
				break;
			}
			if (bInclude)
			{
				LocalFloorCells.Add(FIntPoint(X, Y));
			}
		}
	}

	ActualSize = BaseSize;

	// 長方形でも座標が外形の範囲内に収まるように回転する
	const int32 Turns = ((QuarterTurns % 4) + 4) % 4;

	for (int32 Turn = 0; Turn < Turns; ++Turn)
	{
		const int32 PreviousHeight = ActualSize.Y;

		for (FIntPoint& Cell : LocalFloorCells)
		{
			Cell = FIntPoint(PreviousHeight - 1 - Cell.Y, Cell.X);
		}
		ActualSize = FIntPoint(ActualSize.Y, ActualSize.X);
	}

	return !LocalFloorCells.IsEmpty();
}

/** 原点基準の床セルを、部屋の配置座標へ移動する */
TArray<FIntPoint> UCourtyardRoomShapes::OffsetRoomFloorCells(
	const TArray<FIntPoint>&	LocalFloorCells,
	FIntPoint					RoomPosition)
{
	TArray<FIntPoint> Result;
	Result.Reserve(LocalFloorCells.Num());

	for (const FIntPoint& Cell : LocalFloorCells)
	{
		Result.Add(Cell + RoomPosition);
	}

	return Result;
}

bool UCourtyardRoomShapes::CanUseSmallRoomApproachCell(const TArray<FCourtyardNode>& Rooms, FIntPoint Cell)
{
    for (const auto& Room : Rooms)
    {
        if (Room.Size == FIntPoint(1, 1) && Room.FloorCells.Num() == 1)
        {
            const FIntPoint Delta = Cell - Room.FloorCells[0];
            // 角を空けることで、上下左右の入口セルは曲がり・分岐のない直線になる。
            if (FMath::Abs(Delta.X) == 1 && FMath::Abs(Delta.Y) == 1)
            {
                return false;
            }
        }
    }
    return true;
}
