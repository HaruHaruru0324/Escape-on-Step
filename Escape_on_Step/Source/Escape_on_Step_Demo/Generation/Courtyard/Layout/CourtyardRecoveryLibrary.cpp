#include "Generation/Courtyard/Layout/CourtyardRecoveryLibrary.h"

bool UCourtyardRecoveryLibrary::BuildFallbackPlan(FCourtyardPlan& Plan, FString& Error)
{
    // 通常の乱数条件を再利用せず、固定条件・固定Seedの曲がる道と周回路を使う。
    // 屋内部屋や広場を追加せず、物理描画はカタログに依存しない別経路で行う。
    FCourtyardSettings Safe;
    Safe.StreetCount = 9;
    Safe.StreetWidth = 2;
    Safe.MinStreetLength = 4;
    Safe.MaxStreetLength = 4;
    Safe.MinRoomSections = 2;
    Safe.MaxRoomSections = 2;
    Safe.MaxTunnelCells = 1;
    Safe.RoomChance = 0;
    Safe.MaxRooms = 0;
    Safe.ExtraConnectionChance = 1;
    return UCourtyardLayoutLibrary::BuildCourtyardPlan(Safe, 0, Plan, Error);
}

void UCourtyardRecoveryLibrary::OffsetPlan(FCourtyardPlan& Plan, FIntPoint Offset)
{
    for (auto& Node : Plan.Nodes)
    {
        Node.Min += Offset;
        for (auto& Cell : Node.FloorCells) Cell += Offset;
        for (auto& Cell : Node.DetailCells) Cell += Offset;
        for (auto& Section : Node.Sections) Section.Min += Offset;
    }
    for (auto& Link : Plan.Links)
        for (auto& Cell : Link.Cells) Cell += Offset;
    for (auto& Room : Plan.RoomAreas)
    {
        Room.Min += Offset;
        for (auto& Cell : Room.FloorCells) Cell += Offset;
        for (auto& Cell : Room.DoorCells) Cell += Offset;
    }
    for (auto& Cell : Plan.Cells) Cell.Position += Offset;
    Plan.StartCell += Offset;
    Plan.GoalCell += Offset;
}
