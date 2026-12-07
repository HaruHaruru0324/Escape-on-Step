#include "Generation/Courtyard/Layout/CourtyardGoalPortals.h"

TArray<FCourtyardLink> UCourtyardGoalPortals::FindGoalUTunnelRuns(
    const TArray<FIntPoint>& OrderedRoute, const FCourtyardPlan& Plan)
{
    if (OrderedRoute.Num()<8 || OrderedRoute.Last()!=Plan.GoalCell) return {};
    TSet<FIntPoint> Floors;
    for (const auto& Cell : Plan.Cells) Floors.Add(Cell.Position);
    for (const auto Cell : OrderedRoute) if (!Floors.Contains(Cell)) return {};
    const FIntPoint Steps[]={{1,0},{0,1},{-1,0},{0,-1}};
    TArray<int32> Directions, Counts;
    // Routeの先頭は部屋の1マス外。最初の区間だけ、その最初の1マスも長さへ数える。
    for (int32 Index=1; Index<OrderedRoute.Num(); ++Index)
    {
        const FIntPoint Delta=OrderedRoute[Index]-OrderedRoute[Index-1];
        int32 Direction=INDEX_NONE;
        for (int32 Side=0; Side<4; ++Side) if (Steps[Side]==Delta) Direction=Side;
        if (Direction==INDEX_NONE) return {};
        if (Directions.IsEmpty() || Directions.Last()!=Direction)
        { Directions.Add(Direction); Counts.Add(Index==1 ? 2 : 1); }
        else ++Counts.Last();
    }
    if (Directions.Num()!=3 || (Directions[0]+2)%4!=Directions[2] ||
        Directions[0]%2==Directions[1]%2 || Counts[1]<2 ||
        Counts[0]!=Counts[2]+2 || Counts[2]<2) return {};

    TArray<FCourtyardLink> Runs;
    FCourtyardLink In, Out;
    In.Direction=Directions[0]; Out.Direction=Directions[2];
    // 曲がるセルは横通路として残す。トンネルの側壁で横方向の出口を塞がない。
    // 手前2マスは迷路からの接近路、最後の1マスはテレビ・椅子の置き場。
    for (int32 Index=2; Index<Counts[0]-1; ++Index) In.Cells.Add(OrderedRoute[Index]);
    for (int32 Index=Counts[0]+Counts[1]; Index<OrderedRoute.Num()-1; ++Index)
        Out.Cells.Add(OrderedRoute[Index]);
    if (In.Cells.IsEmpty() || In.Cells.Num()!=Out.Cells.Num()) return {};
    Runs.Add(In); Runs.Add(Out);
    return Runs;
}
