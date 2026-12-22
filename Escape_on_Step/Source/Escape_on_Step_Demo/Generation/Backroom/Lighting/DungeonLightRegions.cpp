#include "Generation/Backroom/Lighting/DungeonLightRegions.h"
#include "Generation/Backroom/Lighting/DungeonLightPlacementLibrary.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

namespace DungeonLightRegions
{
	static const FIntPoint Directions[] = {{1,0},{0,1},{-1,0},{0,-1}};

	void Partition(const TArray<FCell>& Cells, TArray<int32>& Labels, TArray<FRegion>& Regions)
	{
		Labels.Init(INDEX_NONE, Cells.Num());
		Regions.Reset();
		TMap<FIntPoint, int32> Lookup;
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			Lookup.Add(Cells[I].Key, I);
		}
		TArray<bool> Core;
		Core.Init(false,Cells.Num());
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			bool Open = true;
			for (int32 X = -1; X <= 1 && Open; ++X)
			{
				for (int32 Y = -1; Y <= 1 && Open; ++Y)
				{
					const int32* J = Lookup.Find(Cells[I].Key + FIntPoint(X, Y));
					if (!J)
					{
						Open = false; 
						break;
					}
					if ((X < 1 && Cells[*J].Neighbors[0] == INDEX_NONE) ||
						(Y < 1 && Cells[*J].Neighbors[1] == INDEX_NONE))
					{
						Open = false;
					}
				}
			}
			Core[I]=Open;
		}
		for (int32 I=0; I<Cells.Num(); ++I)
		{
			if (!Core[I] || Labels[I] != INDEX_NONE) { continue; }
			const int32 Id = Regions.AddDefaulted();
			TArray<int32> Queue{ I };
			Labels[I] = Id;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				for (int32 J : Cells[Queue[Head]].Neighbors)
				{

					if (J != INDEX_NONE && Core[J] && Labels[J] == INDEX_NONE) 
					{
						Labels[J] = Id; Queue.Add(J);
					}
				}
			}
		}
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			if (!Core[I]) { continue; }
			TArray<int32> Queue{I};
			for (int32 Head=0; Head<Queue.Num(); ++Head)
			{
				for (int32 J:Cells[Queue[Head]].Neighbors)
				{
					if (J == INDEX_NONE || Queue.Contains(J)) { continue; }
					const FIntPoint Offset = Cells[J].Key - Cells[I].Key;
					if (FMath::Abs(Offset.X) > 1 || FMath::Abs(Offset.Y) > 1) { continue; }
					if (Labels[J] != INDEX_NONE && Labels[J] != Labels[I]) { continue; }
					Labels[J] = Labels[I]; Queue.Add(J);
				}
			}
		}
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			if (Labels[I] != INDEX_NONE) { continue; }
			const int32 Id = Regions.AddDefaulted();
			TArray<int32> Queue{ I };
			Labels[I] = Id;
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				for (int32 J : Cells[Queue[Head]].Neighbors)
				{
					if (J != INDEX_NONE && Labels[J] == INDEX_NONE) 
					{
						Labels[J] = Id; Queue.Add(J); 
					}
				}
			}
		}
		for (int32 I = 0; I < Cells.Num(); ++I)
		{
			Regions[Labels[I]].Cells.Add(I);
		}
		for (FRegion& Region : Regions)
		{
			FVector Centre = FVector::ZeroVector;
			bool HasCore = false;
			for (int32 I:Region.Cells)
			{
				Centre += Cells[I].Position; 
				HasCore |= Core[I];
			}
			Centre /= Region.Cells.Num();
			double Best = TNumericLimits<double>::Max();
			for (int32 I : Region.Cells)
			{
				if (HasCore && !Core[I]) { continue; }
				const double D = FVector::DistSquared2D(Cells[I].Position, Centre);
				if (D < Best) 
				{
					Best = D;
					Region.Representative = I; 
				}
			}
		}
	}
}

TArray<FVector> UDungeonLightPlacementLibrary::PlanRegionLightPositions(
	const UObject*			WorldContextObject,
	const TArray<FVector>&	CandidateWorldPositions,
	const TArray<FVector>&	ExistingLightWorldPositions,
	double					GridSize,
	TArray<int32>&			CandidateRegionIds, 
	TArray<double>&			AttenuationRadii,
	bool&					bLimitReached, 
	int32					MaxNewLights, 
	bool					bCheckPlacementCollision)
{
	using namespace DungeonLightRegions;
	TArray<FVector> Result;
	CandidateRegionIds.Reset();
	AttenuationRadii.Reset();
	bLimitReached = false;

	if (!IsInGameThread() || !GEngine || !FMath::IsFinite(GridSize) || GridSize < 1.0) { return Result; }
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World || CandidateWorldPositions.IsEmpty()) { return Result; }
	if (CandidateWorldPositions.Num() > 16384)
	{
		bLimitReached = true; 
		return Result; 
	}

	CandidateRegionIds.Init(INDEX_NONE, CandidateWorldPositions.Num());
	TArray<FVector> Sorted = CandidateWorldPositions;
	Sorted.RemoveAll([](const FVector& P) 
		{
			return P.ContainsNaN(); 
		});
	Sorted.Sort([](const FVector& A, const FVector& B)
		{
			return A.X != B.X ? A.X < B.X : (A.Y != B.Y ? A.Y < B.Y : A.Z < B.Z);
		});
	if (Sorted.IsEmpty()) { return Result; }

	const FVector Origin = Sorted[0];
	auto KeyFor = [&](const FVector& P, FIntPoint& Key)
	{
			if (P.ContainsNaN() || FMath::Abs(P.Z - Origin.Z) > 1.0) { return false; }
			const double X = (P.X - Origin.X) / GridSize;
			const double Y = (P.Y - Origin.Y) / GridSize;
			if (!FMath::IsFinite(X) || !FMath::IsFinite(Y) || 
				FMath::Abs(X) > 1000000 || FMath::Abs(Y) > 1000000) { return false; }
			Key = FIntPoint(FMath::RoundToInt(X), FMath::RoundToInt(Y));
			return FMath::Abs(X - Key.X) < 0.01 && FMath::Abs(Y - Key.Y) < 0.01;
	};

	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DungeonLightRegions), false);
	const float Clearance = static_cast<float>(FMath::Min(40.0, GridSize * 0.15));
	TArray<FCell> Cells;
	TMap<FIntPoint,int32> Lookup;
	for (const FVector& P : Sorted)
	{
		FIntPoint Key;
		if (!KeyFor(P, Key) || Lookup.Contains(Key)) continue;
		// Reject walls/pillars at body height and clearance around the ceiling fixture.
		if (bCheckPlacementCollision && (World->OverlapAnyTestByObjectType(P - FVector(0, 0, 120), FQuat::Identity, Objects,
			FCollisionShape::MakeBox(FVector(Clearance, Clearance, 10)), Params) ||
			World->OverlapAnyTestByObjectType(P, FQuat::Identity, Objects,
				FCollisionShape::MakeBox(FVector(Clearance, Clearance, 5)), Params))) 
		{
			continue;
		}
		FCell Cell; Cell.Key = Key; Cell.Position = P;
		Lookup.Add(Key, Cells.Add(Cell));
	}
	int32 BlockedEdges = 0;
	for (int32 I = 0; I < Cells.Num(); ++I) for (int32 D = 0; D < 2; ++D)
	{
		const int32* J=Lookup.Find(Cells[I].Key+Directions[D]);
		if (!J) continue;
		const FVector A = Cells[I].Position - FVector(0, 0, 120);
		const FVector B = Cells[*J].Position - FVector(0, 0, 120);
		if (World->LineTraceTestByObjectType(A,B,Objects,Params)) { ++BlockedEdges; continue; }
		Cells[I].Neighbors[D] = *J; 
		Cells[*J].Neighbors[D + 2] = I;
	}

	TArray<int32> Labels;
	TArray<FRegion> Regions;
	Partition(Cells, Labels, Regions);
	for (int32 I = 0; I < CandidateWorldPositions.Num(); ++I)
	{
		FIntPoint Key;
		if (!KeyFor(CandidateWorldPositions[I], Key)) { continue; }
		if (const int32* J = Lookup.Find(Key))
		{
			CandidateRegionIds[I] = Labels[*J];
		}
	}

	// 追加可能なライトの最大数を制限する
	const int32 Limit = FMath::Clamp(MaxNewLights, 0, 256);
	for (int32 Id = 0; Id < Regions.Num(); ++Id)
	{
		/*if (Occupied.Contains(Id)) continue;*/
		if (Result.Num() >= Limit) { bLimitReached = true; break; }
		const FRegion& Region=Regions[Id];

		// この領域の横幅と奥行をグリッド単位で調べる
		const FIntPoint FirstKey = Cells[Region.Cells[0]].Key;

		int32 MinX = FirstKey.X;
		int32 MaxX = FirstKey.X;
		int32 MinY = FirstKey.Y;
		int32 MaxY = FirstKey.Y;

		for (int32 CellIndex : Region.Cells)
		{
			const FIntPoint Key = Cells[CellIndex].Key;

			MinX = FMath::Min(MinX, Key.X);
			MaxX = FMath::Max(MaxX, Key.X);
			MinY = FMath::Min(MinY, Key.Y);
			MaxY = FMath::Max(MaxY, Key.Y);
		}

		const int32 WidthCells	= MaxX - MinX + 1;
		const int32 HeightCells = MaxY - MinY + 1;

		// 横も奥行も1マス以下なら、ライトを作らない
		if (WidthCells <= 1 && HeightCells <= 1)
		{
			continue;
		}

		const FVector P=Cells[Region.Representative].Position;
		double RadiusSquared=0;
		for (int32 I:Region.Cells) RadiusSquared=FMath::Max(RadiusSquared,FVector::DistSquared2D(P,Cells[I].Position));
		Result.Add(P);
		// Broaden the cutoff without increasing the light's intensity or source size.
		// Keep the existing upper bound to limit overlapping dynamic-light coverage.
		const double BaseRadius=FMath::Clamp(FMath::Sqrt(RadiusSquared)+GridSize,1000.0,20000.0);
		AttenuationRadii.Add(FMath::Min(BaseRadius*1.5,20000.0));
	}
	UE_LOG(LogTemp, Display, TEXT("LIGHT_REGIONS: candidates=%d clear=%d blockedEdges=%d regions=%d newLights=%d limited=%d"),
		CandidateWorldPositions.Num(), Cells.Num(), BlockedEdges, Regions.Num(), Result.Num(), bLimitReached);
	return Result;
}

const TArray<FVector> UDungeonLightPlacementLibrary::PlanMissingRoomLightPositions(
	const TArray<int32>&	GridRoomIds, 
	const TArray<FVector>&	CandidateWorldPositions, 
	const TArray<int32>&	CandidateRegionIds,
	const TArray<FVector>&	ExistingLightWorldPositions, 
	int32					MapWidth, 
	double					GridSize,
	int32&					MissingRoomCount,
	int32					MinRoomCells)
{
	TArray<FVector> Result;

	MissingRoomCount = 0;

	// 座標変換や配列参照ができない場合は処理を終了する
	if (MapWidth <= 0						||
		!FMath::IsFinite(GridSize)			||
		GridSize <= 0.0						||
		GridRoomIds.IsEmpty()				||
		CandidateWorldPositions.IsEmpty()	||
		CandidateRegionIds.Num() != CandidateWorldPositions.Num())
	{
		return Result;
	}

	// 部屋ごとにライト配置候補を管理する
	struct FRoomLightData
	{
		TArray<FVector> FloorPositions;
		FVector PositionSum = FVector::ZeroVector;
		bool	bHasLight	= false;
	};

	TMap<int32, FRoomLightData> RoomDataMap;

	// 同じ床を複数回登録しないために使用
	TSet<int32> RegisteredCells;
	RegisteredCells.Reserve(CandidateWorldPositions.Num());

	// ① ワールド座標をグリッドのIndexに変換する

	// グリッドの縦幅は座標変換中には変化しない
	const int32 MapHeight = FMath::DivideAndRoundUp(GridRoomIds.Num(), MapWidth);

	const auto GetCellIndex = [&](const FVector& Position) -> int32
		{
			if (Position.ContainsNaN())
			{
				return INDEX_NONE;
			}
			const double X = Position.X / GridSize;
			const double Y = Position.Y / GridSize;

			if (X < -0.5f || X >= MapWidth - 0.5f ||
				Y < -0.5f || Y >= MapHeight - 0.5f)
			{
				return INDEX_NONE;
			}

			const int32 GridX = FMath::RoundToInt(X);
			const int32 GridY = FMath::RoundToInt(Y);

			const int64 Index = static_cast<int64>(GridY) * MapWidth + GridX;

			if (Index < 0 || Index >= GridRoomIds.Num())
			{
				return INDEX_NONE;
			}

			return static_cast<int32>(Index);
		};

	// ② 配置可能な床を部屋ごとに分類する

	for (int32 I = 0; I < CandidateWorldPositions.Num(); ++I)
	{
		// 既存の空間判定で除外された候補は使用しない
		if (CandidateRegionIds[I] == INDEX_NONE)
		{
			continue;
		}

		const FVector&	Position	= CandidateWorldPositions[I];
		const int32		CellIndex	= GetCellIndex(Position);

		if (CellIndex == INDEX_NONE)
		{
			continue;
		}

		const int32 RoomId = GridRoomIds[CellIndex];

		// 負のIDは部屋として扱わない
		if (RoomId < 0)
		{
			continue;
		}

		// 登録と重複判定を同時に行う
		bool bAlreadyRegistered = false;

		RegisteredCells.Add(CellIndex, &bAlreadyRegistered);

		if (bAlreadyRegistered) { continue; }

		// 対応する部屋がなければ新規作成する
		FRoomLightData& Room = RoomDataMap.FindOrAdd(RoomId);

		Room.FloorPositions.Add(Position);

		// 後で部屋の中央を計算するために合計する
		Room.PositionSum += Position;
	}

	// ③ 既にライトが配置されている部屋を調べる

	for (const FVector& LightPosition : ExistingLightWorldPositions)
	{
		const int32 CellIndex = GetCellIndex(LightPosition);

		if (CellIndex == INDEX_NONE)
		{
			continue;
		}

		const int32 RoomId = GridRoomIds[CellIndex];

		// 登録済みの部屋だけを対象にする
		if (FRoomLightData* Room = RoomDataMap.Find(RoomId))
		{
			Room->bHasLight = true;
		}
	}

	// ④ ライトがない部屋の中央に近い床を選択する

	const int32 RequiredCells = FMath::Max(1, MinRoomCells);

	// 部屋ID順に処理し、同じ入力なら同じ順序で返す
	TArray<int32> RoomIds;

	RoomDataMap.GetKeys(RoomIds);
	RoomIds.Sort();

	for (const int32 RoomId : RoomIds)
	{
		const FRoomLightData& Room = RoomDataMap.FindChecked(RoomId);

		// 既にライトが存在する部屋には追加しない
		if (Room.bHasLight)
		{
			continue;
		}

		if (Room.FloorPositions.Num() < RequiredCells)
		{
			continue;
		}

		// 配置可能な床の平均座標を求める
		const FVector RoomCenter = Room.PositionSum / Room.FloorPositions.Num();

		double BestDistanceSquared = TNumericLimits<double>::Max();

		FVector BestPosition = FVector::ZeroVector;

		for (const FVector& Position : Room.FloorPositions)
		{
			// 距離の計算だけなので平方根の計算は不要
			const double DistanceSquared = FVector::DistSquaredXY(Position, RoomCenter);

			if (DistanceSquared < BestDistanceSquared)
			{
				BestDistanceSquared = DistanceSquared;
				BestPosition = Position;
			}
		}
		Result.Add(BestPosition);
	}
	MissingRoomCount = Result.Num();

	return Result;
}
