/**
 * BP生成とISM描画の連携、および共有する重い探索の呼び出し口。
 * 部屋の形・処理順・接続の採否はBPで決め、C++側は指定された計算だけを行う。
 */

#include "Generation/Courtyard/ISM/CourtyardISMGenerator.h"
#include "Generation/Courtyard/Layout/CourtyardOrganicSearch.h"

/** 生成開始時に前回の表示を消し、床ができるまでプレイヤーの落下を防ぐ。 */
bool ACourtyardISMGenerator::BeginBlueprintLayout()
{
    bBlueprintEntranceReady = false;
    // 前回生成したISMや小物と、描画待ちの作業を消し、今回の生成状態を初期化する。
    ClearCourtyardISM();
    // まだ床がない生成中にプレイヤーが落ちないよう、移動を一時停止する。
    FreezePrototypePlayer(true);
    return true;
}

/** BPが再試行上限に達した場合の終了処理。エラー記録と暗転・移動制限の解除をまとめる。 */
// BPから受け取った失敗理由を使い、生成失敗時の終了処理を行う。
bool ACourtyardISMGenerator::FailBlueprintLayout(const FString& Reason)
{
    // エラーを記録し、タイマー・暗転・移動制限を解除する共通処理へ理由を渡す。
    return PrototypeFail(Reason);
}

/** セルとSeedから0〜6の固定コストを返す。乱数列を進めないため、抽選順には影響しない。 */
// セル座標とSeedを入力に、経路コストへ加える小さな固定値を返す。
int32 ACourtyardISMGenerator::RouteCellNoise(FIntPoint Cell, int32 LayoutSeed)
{
    // 座標のハッシュとSeedを組み合わせ、7で割った余りを0〜6のコストとして返す。乱数列は進めない。
    return int32(HashCombineFast(GetTypeHash(Cell), uint32(LayoutSeed)) % 7);
}

/** 部屋の輪郭を変えず、位置だけを詰める。探索の内訳はCourtyardOrganicLayout.cppを参照。 */
// 部屋配列の位置を詰める共有探索を呼ぶ。戻り値ではなくRoomsを書き換えて返す。
void ACourtyardISMGenerator::CompactBlueprintRooms(
    // 入力兼出力の部屋配列、配置可能な一辺のセル数、再現用Seedを受け取る。
    TArray<FCourtyardNode>& Rooms, int32 Limit, int32 LayoutSeed)
{
    // 移動相手になる部屋があり、配置範囲も正の場合だけ位置の圧縮を行う。
    if (Rooms.Num() > 1 && Limit > 0)
    {
        // 部屋の輪郭や面積を変えず、位置だけを詰める元のC++探索を実行する。
        CourtyardOrganic::CompactRooms(Rooms, Limit, LayoutSeed);
    }
}

/** 2室間の経路候補を返す。接続する室の選択や、入口・周回の最低条件はBPの責務。 */
bool ACourtyardISMGenerator::FindBlueprintRoomRoute(int32 FromRoom,
    int32 ToRoom,
    const TArray<FCourtyardNode>& Rooms,
    const TMap<FIntPoint, int32>& Owners,
    const TMap<FIntPoint, bool>& RoadCells,
    const TMap<FIntPoint, int32>& UsedEntrances,
    int32 Limit,
    int32 LayoutSeed,
    FCourtyardLink& Route)
{
    Route = FCourtyardLink();

    if (!Rooms.IsValidIndex(FromRoom) || !Rooms.IsValidIndex(ToRoom) || FromRoom == ToRoom ||
        Limit <= 0)
    {
        return false;
    }

    // BPのMapでは値に関係なくキーが存在すれば道路として扱う。
    TSet<FIntPoint> Roads;
    Roads.Reserve(RoadCells.Num());
    for (const auto& Entry : RoadCells)
    {
        Roads.Add(Entry.Key);
    }

    TArray<TArray<FIntPoint>> Used;
    Used.SetNum(Rooms.Num());
    for (const auto& Entry : UsedEntrances)
    {
        if (Entry.Value == FromRoom || Entry.Value == ToRoom)
        {
            Used[Entry.Value].Add(Entry.Key);
        }
    }

    CourtyardOrganic::FRoute Candidate;
    if (!CourtyardOrganic::FindRoomConnectionRoute(
            FromRoom, ToRoom, Rooms, Owners, Roads, Used, Limit, LayoutSeed, Candidate))
    {
        return false;
    }

    Route.From = FromRoom;
    Route.To = ToRoom;
    Route.Cells = MoveTemp(Candidate.Cells);
    Route.bAlley = true;
    return true;
}

/** 小部屋同士が固まらないよう、既存の配置範囲内で位置を調整する。 */
void ACourtyardISMGenerator::SpreadSmallBlueprintRooms(TArray<FCourtyardNode>& Rooms, int32 Limit, int32 MinimumSpacing)
{
    if (MinimumSpacing <= 0 || Rooms.Num() < 2 || Limit <= 0) return;
    const auto IsSmall = [](const FCourtyardNode& Room)
    { return Room.Size == FIntPoint(1, 1) && Room.FloorCells.Num() == 1; };
    int32 MaxX = 0, MaxY = 0;
    for (const auto& Room : Rooms)
    {
        MaxX = FMath::Max(MaxX, Room.Min.X + Room.Size.X);
        MaxY = FMath::Max(MaxY, Room.Min.Y + Room.Size.Y);
    }
    MaxX = FMath::Min(Limit, MaxX + 1);
    MaxY = FMath::Min(Limit, MaxY + 1);
    for (int32 Pass = 0; Pass < 3; ++Pass)
    {
        for (auto& Room : Rooms)
        {
            if (!IsSmall(Room)) continue;
            const auto Score = [&](FIntPoint P)
            {
                int32 NearestSmall = MinimumSpacing, NearestNormal = MAX_int32;
                for (const auto& Other : Rooms)
                {
                    if (Other.Id == Room.Id) continue;
                    const int32 Distance = FMath::Abs(P.X - Other.Min.X) + FMath::Abs(P.Y - Other.Min.Y);
                    if (IsSmall(Other)) NearestSmall = FMath::Min(NearestSmall, Distance);
                    else
                    {
                        const int32 DX = FMath::Max3(Other.Min.X - P.X, P.X - (Other.Min.X + Other.Size.X - 1), 0);
                        const int32 DY = FMath::Max3(Other.Min.Y - P.Y, P.Y - (Other.Min.Y + Other.Size.Y - 1), 0);
                        NearestNormal = FMath::Min(NearestNormal, DX + DY);
                    }
                }
                // 小部屋間の不足距離を最優先。通常部屋に近い場所を使い、長い接続道を増やさない。
                return (MinimumSpacing - NearestSmall) * 100000 +
                    FMath::Min(NearestNormal, 100) * 100 + FMath::Abs(P.X - Room.Min.X) + FMath::Abs(P.Y - Room.Min.Y);
            };
            const auto Fits = [&](FIntPoint P)
            {
                for (const auto& Other : Rooms)
                {
                    if (Other.Id != Room.Id && P.X >= Other.Min.X - 1 && P.X <= Other.Min.X + Other.Size.X &&
                        P.Y >= Other.Min.Y - 1 && P.Y <= Other.Min.Y + Other.Size.Y) return false;
                }
                return true;
            };
            FIntPoint Best = Room.Min;
            // 詰める前の位置が他室へ接していたら、評価値が良くても残さない。
            // 斜め隣の床も避け、小部屋の接続用トンネルの側面に余白を確保する。
            int32 BestScore = Fits(Best) ? Score(Best) : MAX_int32;
            for (int32 X = 0; X < MaxX; ++X)
            {
                for (int32 Y = 0; Y < MaxY; ++Y)
                {
                    const FIntPoint P(X, Y);
                    if (!Fits(P)) continue;
                    const int32 CandidateScore = Score(P);
                    if (CandidateScore < BestScore) { Best = P; BestScore = CandidateScore; }
                }
            }
            const FIntPoint Delta = Best - Room.Min;
            Room.Min = Best;
            for (auto& Cell : Room.FloorCells) Cell += Delta;
        }
    }
}
