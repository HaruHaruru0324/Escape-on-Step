// Fill out your copyright notice in the Description page of Project Settings.


#include "Generation/Backroom/DungeonPlacement/DungeonPlacementLibrary.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	/**
	* 高さを無視し、指定した位置群から十分離れているか調べる
	* 半径0なら、この距離制限を無効として扱う
	*/
	bool IsFarEnough(
		const FVector&			Candidate,
		const TArray<FVector>&	Locations,
		float					MinimumDistance)
	{
		// 平方距離同士を比較し、平方根の計算を避ける
		const double Distance			= FMath::Max(0.0f, MinimumDistance);
		const double DistanceSquared	= Distance * Distance;

		for (const FVector& Location : Locations)
		{
			// 1つでも近すぎる位置があれば、この候補は使用できない
			if (FVector::DistSquaredXY(Candidate, Location) < DistanceSquared)
			{
				return false;
			}
		}
		// 配列が空の場合も、距離制限に違反しないのでtrueになる。
		return true;
	}
}

/**
 * 部屋の床候補と、抽選に使用する状態を準備する
 * 
 * この関数は、部屋ごとの配置処理を開始する時に1回呼ぶ
 * 1個配置するたびに呼び直すと、候補と試行回数が復活してしまう
 */
void UDungeonPlacementLibrary::BuildRoomPlacementState(
	const TArray<int32>&	GridRoomIds, 
	int32					MapWidth, 
	int32					RoomIndex, 
	FIntPoint				RoomMin,
	FIntPoint				RoomSize, 
	int32					MaxAttempts, 
	int32					Seed,
	FDungeonPlacementState& State)
{
	State.RemainingIndices.Reset();
	State.AttemptsRemaining = FMath::Max(0, MaxAttempts);
	// 同じSeedと同じ候補・条件なら同じ順序で抽選できる
	State.Random.Initialize(Seed);

	if (MapWidth	<= 0 ||
		RoomSize.X	<= 0 ||
		RoomSize.Y	<= 0 ||
		GridRoomIds.IsEmpty())
	{
		return;
	}

	// Xが範囲外の時、隣の行のIndexとして扱わないように制限する
	const int64 MinX = FMath::Max<int64>(0, RoomMin.X);
	const int64 MaxX = FMath::Min<int64>(MapWidth, static_cast<int64>(RoomMin.X) + RoomSize.X);

	// 配列の要素数から行数を求める。最後の不完全な行も含める
	const int64 MapHeight = (static_cast<int64>(GridRoomIds.Num()) + MapWidth - 1) / MapWidth;

	const int64 MinY = FMath::Max<int64>(0, RoomMin.Y);
	const int64 MaxY = FMath::Min<int64>(MapHeight, static_cast<int64>(RoomMin.Y) + RoomSize.Y);

	for (int64 Y = MinY; Y < MaxY; ++Y)
	{
		for (int64 X = MinX; X < MaxX; ++X)
		{
			// 2次元グリッドで座標を、1次元配列のIndexへ変換する
			// 途中の計算でint32の上限を超えてもいいよう、int64で計算する
			const int64 Index = X + Y * MapWidth;

			if (Index >= GridRoomIds.Num())
			{
				continue;
			}

			// 外接四角形の中でも、現在の部屋に属する床だけを集める
			// L字の欠け・通路・別の部屋は、部屋IDの違いで除外する
			if (GridRoomIds[int32(Index)] == RoomIndex)
			{
				State.RemainingIndices.Add(int32(Index));
			}
		}
	}


}

/**
* 残っている床候補から、配置条件を満たす場所を1つ探す
* 
* この関数はActorを生成せず、配置可能な座標だけを返す
* 実際の生成と、成功位置の記録はBP側で行う
*/
bool UDungeonPlacementLibrary::TryFindPlacement(
	const UObject*						WorldContextObject, 
	UPARAM(ref)FDungeonPlacementState&	State, 
	int32								MapWidth,
	float								CellSize,
	const FTransform&					GridToWorld, 
	const FDungeonPlacementSettings&	Settings, 
	const TArray<FVector>&				ExclusionLocations,
	const TArray<FVector>&				OccupiedLocations, 
	const TArray<AActor*>&				ActorsToIgnore,
	FVector&							FloorLocation,
	FVector&							SpawnLocation)
{
	// 失敗した際に、以前の呼び出し結果を使わないよう初期化する
	FloorLocation = FVector::ZeroVector;
	SpawnLocation = FVector::ZeroVector;

	// BPの呼び出し元が所属するWorldを取得する
	UWorld* World = GEngine 
		?	GEngine->GetWorldFromContextObject(
			WorldContextObject,
			EGetWorldErrorMode::ReturnNull)
		:	nullptr;

	if (!World || MapWidth <= 0 || !FMath::IsFinite(CellSize) || CellSize <= 0.0f)
	{
		return false;
	}

	// ゼロや負のサイズを使って、不正な衝突形状を作らないようにする
	const FVector HalfSize(
		FMath::Max(0.1f, FMath::Abs(Settings.CheckHalfSize.X)),
		FMath::Max(0.1f, FMath::Abs(Settings.CheckHalfSize.Y)),
		FMath::Max(0.1f, FMath::Abs(Settings.CheckHalfSize.Z)));

	const FCollisionShape Shape = FCollisionShape::MakeBox(HalfSize);

	FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonPlacement), false);

	// BPから明示的に渡されたActorだけを検査対象から外す
	// 壁を持つRenderer自身を排除すると、壁との重なりを見逃すため注意
	for (AActor* Actor : ActorsToIgnore)
	{
		if (IsValid(Actor))
		{
			Query.AddIgnoredActor(Actor);
		}
	}

	// 候補と試行回数の両方が有限なので、必ず終了する
	while (State.AttemptsRemaining > 0 && !State.RemainingIndices.IsEmpty())
	{
		--State.AttemptsRemaining;

		const int32 PickIndex = State.Random.RandRange(0, State.RemainingIndices.Num() - 1);

		const int32 FloorIndex = State.RemainingIndices[PickIndex];

		// 順番の維持は不要。末尾との交換で候補を取り除く
		State.RemainingIndices.RemoveAtSwap(PickIndex);

		if (FloorIndex < 0)
		{
			continue;
		}

		// 床Indexを、マップ全体の幅を使ってグリッド座標へ戻す
		const int32 GridX = FloorIndex % MapWidth;
		const int32 GridY = FloorIndex / MapWidth;

		const FVector LocalFloor(double(GridX) * CellSize, double(GridY) * CellSize, 0.0f);

		// 床生成と同じTransformで、ワールド座標へ変換する
		const FVector Candidate = GridToWorld.TransformPosition(LocalFloor);

		// プレイヤー開始地点など、配置禁止位置の周辺を避ける
		if (!IsFarEnough(
			Candidate,
			ExclusionLocations,
			Settings.ExclusionRadius))
		{
			continue;
		}

		// BPが記録した、生成済みの敵・小道具等との距離間隔を確保する
		if (!IsFarEnough(
			Candidate,
			OccupiedLocations,
			Settings.MinSpacing))
		{
			continue;
		}

		// offsetとHalfSizeはワールド単位。床の高さに合わせてBPで調整する
		const FVector CheckCenter = Candidate + Settings.CheckCenterOffset;

		// Pawnをブロックする物体との重なりを調べる。
		// Boxはワールド軸に沿っており、候補の回転には追従しない。
		if (World->OverlapBlockingTestByChannel(
			CheckCenter,
			FQuat::Identity,
			ECC_Pawn,
			Shape,
			Query))
		{
			continue;
		}

		// 間隔管理には床位置、Actorの生成にはSpawnLocationを使う
		FloorLocation = Candidate;
		SpawnLocation = Candidate + Settings.SpawnOffset;

		return true;
	}

	// 条件を満たす候補が見つからなかった。
	// BP側では、この戻り値がfalseならSpawnを実行しない
	return false;
}

/**
* 外周壁につながっていない壁の集合を検索する
 */
void UDungeonPlacementLibrary::FindIsolatedWallIndices(
	const TArray<FIntVector>&	WallKeys,
	const TArray<bool>&			InteriorFlags, 
	int32						MaxRemoveWallCount,
	TArray<int32>&				RemoveIndices)
{
	// 削除対象のインデックス配列を初期化
	RemoveIndices.Reset();

	const int32 WallCount = WallKeys.Num();

	// 壁と判定結果の対応が崩れている場合は削除しない
	if (WallCount == 0						||
		WallCount != InteriorFlags.Num()	||
		MaxRemoveWallCount < 0)
	{
		return;
	}

	// 各頂点に接続している壁のIndexを記録する
	TMap<FIntPoint, TArray<int32>> CornerWalls;

	// 壁のIndexから頂点の座標を取得するよう
	TArray<FIntPoint> StartCorners;
	TArray<FIntPoint> EndCorners;

	StartCorners.Reserve(WallCount);
	EndCorners.Reserve(WallCount);

	// ①壁の始点と終点を登録
	for (int32 I = 0; I < WallCount; ++I)
	{
		const FIntVector& Wall = WallKeys[I];

		// 壁の管理の仕組み
		/*		Axis = 1
			┌━━━━┓
			│         ┃
			│ 床マス  ┃ Axis = 0
			│(X, Y)   ┃
			└────┘
		*/

		// Wall.Zには壁の向きが格納されている
		// 0なら縦方向、1なら横方向、 0,1以外なら不正な値
		if (Wall.Z != 0 && Wall.Z != 1)
		{
			return;
		}

		// 壁の始点を求める
		const FIntPoint Start =
		{
			Wall.X + (Wall.Z == 0 ? 1 : 0),
			Wall.Y + (Wall.Z == 1 ? 1 : 0)
		};

		// 壁の終点を求める
		const FIntPoint End =
		{
			Wall.X + 1,
			Wall.Y + 1
		};

		// 角の開始位置
		StartCorners.Add(Start);
		// 角の終了位置
		EndCorners.Add(End);

		// CornerWallsへの登録(頂点から壁を検索するためのMapへの登録)
		CornerWalls.FindOrAdd(Start).Add(I);
		CornerWalls.FindOrAdd(End).Add(I);
	}

	// ②接続している壁をグループ化

	// その壁をすでに発見しているかどうかを管理する配列
	TBitArray<> Visited(false, WallCount);

	// これから接続先を調べる壁のIndexを登録
	TArray<int32> Queue;

	for (int32 I = 0; I < WallCount; ++I)
	{
		// すでに別の探索で除外した壁は除外する
		if (Visited[I])
		{
			continue;
		}

		// 新しいグループの探索準備

		// 前回探索したグループの情報を削除
		Queue.Reset();
		// 今回の探索開始地点となる壁の登録
		Queue.Add(I);
		// 探索開始地点を発見済みとして記録
		Visited[I] = true;

		// 現在のグループが外周に接続しているかどうかを管理する
		bool bConnectedToOutSide = false;

		// 接続している壁を幅優先探索(BFS : Breadth First Search)で収集する
		for (int32 Q = 0; Q < Queue.Num(); ++Q)
		{
			// 今回接続先を調べる壁のIndexを取得
			const int32 Current = Queue[Q];

			// 外周壁が1枚でも含まれていれば削除しない
			if (!InteriorFlags[Current])
			{
				bConnectedToOutSide = true;
			}

			// 始点と終点の両方で同じ処理をするためラムダ式にまとめている
			// 接続している壁を調べる
			const auto VisitCorner = [&](const FIntPoint& Corner)
				{
					// 頂点につながっている壁を探す
					// TMap::Find()はKeyが見つからなかった場合にnullptrを返すのでポインタで受け取る
					const TArray<int32>* Connected = CornerWalls.Find(Corner);

					// ConnectedがnullptrならVisitCornerを終了
					if (!Connected)
					{
						return;
					}

					// 接続している壁を順番に確認
					for (const int32 Next : *Connected)
					{
						if (Visited[Next])
						{
							continue;
						}

						// 未探索の壁をVisitedに追加する
						Visited[Next] = true;
						Queue.Add(Next);
					}
				};
			// 始点と終点の両方を探索
			VisitCorner(StartCorners[Current]);
			VisitCorner(EndCorners[Current]);
		}

		// ③削除条件を確認
		if (bConnectedToOutSide)
		{
			continue;
		}

		// 大きな仕切りまで削除しないための制限
		if (MaxRemoveWallCount > 0 && Queue.Num() > MaxRemoveWallCount)
		{
			continue;
		}

		// 削除対象に登録
		RemoveIndices.Append(Queue);
	}
}
