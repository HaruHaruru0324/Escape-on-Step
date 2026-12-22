#include "Generation/Courtyard/Layout/CourtyardConnectionLibrary.h"

// BPはMap、内部探索はSetと配列。存在判定だけを共通化し、経路ごとのコピーを避ける。
template <typename TRoads, typename TEntrances>
static void CollectCourtyardPorts(
    int32 RoomId, const TArray<FCourtyardNode>& Rooms,
    const TMap<FIntPoint, int32>& Owners, const TRoads& RoadCells,
    const TEntrances& UsedEntrances, int32 Limit,
    TArray<FCourtyardTunnelPort>& Ports)
{
    Ports.Reset();

    if (!Rooms.IsValidIndex(RoomId) || Limit <= 0)
    {
        return;
    }

    const FCourtyardNode& Room = Rooms[RoomId];

    // 既存の経路探索と同じ方向番号を使う
    static const FIntPoint Directions[] =
    {
        FIntPoint(1,0),
        FIntPoint(0,1),
        FIntPoint(-1,0),
        FIntPoint(0,-1)
    };

    // 既存経路探索と同じく、部屋の配置範囲外の外側にも余白を認める
    const auto IsInsideSearchArea = [Limit](FIntPoint Cell)
        {
            return    Cell.X >= -3        &&
                    Cell.Y >= -3        &&
                    Cell.X < Limit + 6    &&
                    Cell.Y < Limit + 6;
        };

    for (const FIntPoint& InsideCell : Room.FloorCells)
    {
        // 1マス部屋だけは同じ床から別の面に出られる。
        if (Room.FloorCells.Num() > 1 && UsedEntrances.Contains(InsideCell))
        {
            continue;
        }

        for (int32 Direction = 0; Direction < 4; ++Direction)
        {
            const FIntPoint Step        = Directions[Direction];
            const FIntPoint TunnelCell    = InsideCell + Step;
            const FIntPoint RoadCell    = TunnelCell + Step;

            if (!IsInsideSearchArea(TunnelCell) ||
                !IsInsideSearchArea(RoadCell))
            {
                continue;
            }

            // 室内への折り返しを除く
            if (Owners.Contains(TunnelCell) ||
                (Owners.Contains(RoadCell) && Owners.FindChecked(RoadCell) == RoomId))
            {
                continue;
            }

            // すでに道になっているセルへ、新しいトンネルを重ねない
            // RoadCellは既存の道との合流先にできるため除外しない
            if (RoadCells.Contains(TunnelCell))
            {
                continue;
            }

            const FIntPoint Side(-Step.Y, Step.X);

            const FIntPoint SideA = TunnelCell + Side;
            const FIntPoint SideB = TunnelCell - Side;
            if (Owners.Contains(SideA) || Owners.Contains(SideB) ||
                RoadCells.Contains(SideA) || RoadCells.Contains(SideB))
            {
                continue;
            }

            // 直向かいが別室なら、両室で共有する1マストンネルの候補になる。
            FCourtyardTunnelPort& Port = Ports.AddDefaulted_GetRef();
            Port.RoomId = RoomId;
            Port.InsideCell = InsideCell;
            Port.TunnelCell = TunnelCell;
            Port.RoadCell = RoadCell;
            Port.Direction = Direction;
        }
    }
}

void UCourtyardConnectionLibrary::CollectTunnelPorts(
	int32							RoomId,
	const TArray<FCourtyardNode>&	Rooms,
	const TMap<FIntPoint, int32>&	Owners,
	const TMap<FIntPoint, bool>&	RoadCells,
	const TMap<FIntPoint, int32>&	UsedEntrances,
	int32							Limit,
	TArray<FCourtyardTunnelPort>&	Ports)
{
    CollectCourtyardPorts(RoomId, Rooms, Owners, RoadCells, UsedEntrances, Limit, Ports);
}

void UCourtyardConnectionLibrary::CollectNativeTunnelPorts(
    int32 RoomId, const TArray<FCourtyardNode>& Rooms,
    const TMap<FIntPoint, int32>& Owners, const TSet<FIntPoint>& RoadCells,
    const TArray<FIntPoint>& UsedEntrances, int32 Limit,
    TArray<FCourtyardTunnelPort>& Ports)
{
    CollectCourtyardPorts(RoomId, Rooms, Owners, RoadCells, UsedEntrances, Limit, Ports);
}
