// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DungeonPlacementLibrary.generated.h"

class AActor;

/**
 * 敵・小道具で共有する配置条件
 * BP側で種類ごとに別の値を用意する
 */
USTRUCT(BlueprintType)
struct ESCAPE_ON_STEP_DEMO_API FDungeonPlacementSettings
{
	GENERATED_BODY()

	/** この部屋で配置を試す合計回数。成功例とは別 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0"))
	int32	MaxAttempts			= 20;

	/** 記録済みの配置位置から確保する水平距離。単位はcm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0"))
	float	MinSpacing			= 150.0f;

	/** 禁止位置の周囲に配置しない水平距離。単位はcm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0"))
	float	ExclusionRadius		= 300.0f;

	/** 空き確認に使うBoxの半サイズ。Actorの大きさに合わせる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement", meta = (ClampMin = "0.1"))
	FVector CheckHalfSize		= FVector(40.0f, 40.0f, 60.0f);

	/**
	* 床基準位置から検査Boxの中心までの差分
	* 半高60ならZ=65など、底面が床に触れない値にする
	*/
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	FVector CheckCenterOffset	= FVector(0.0f, 0.0f, 65.0f);

	/**
	* 床基準位置から生成するActorの原点までの差分
	* Characterなら通常、小道具ならZ=0など、Actorの原点に合わせる
	*/
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	FVector SpawnOffset			= FVector::ZeroVector;
};

/**
* 1部屋・1回の配置処理で使用する抽選回数
* TryFindPlacementを呼ぶたびに候補と残り回数が減る
*/
USTRUCT(BlueprintType)
struct ESCAPE_ON_STEP_DEMO_API FDungeonPlacementState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Placement")
	TArray<int32>	RemainingIndices;

	UPROPERTY(BlueprintReadOnly, Category = "Placement")
	int32			AttemptsRemaining = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Placement")
	FRandomStream	Random;
};

UCLASS()
class ESCAPE_ON_STEP_DEMO_API UDungeonPlacementLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/**
	* 部屋の範囲から、その部屋IDが記録されている床だけを取得する
	* RoomMin・RoomSizeはワールド座標ではなくグリッド単位
	*/
	UFUNCTION(BlueprintCallable, Category = "Dungeon|Placement")
	static void BuildRoomPlacementState(
		const TArray<int32>&	GridRoomIds,
		int32					MapWidth,
		int32					RoomIndex,
		FIntPoint				RoomMin,
		FIntPoint				RoomSize,
		int32					MaxAttempts,
		int32					Seed,
		FDungeonPlacementState& State);

	/**
	* 条件を満たす場所を一つ探す
	* 成功・失敗にかかわらず、試した候補はStateから取り除く
	* 
	* GridToWorldは、床生成と同じ座標変換を渡す
	* ローカル座標(X*CellSize, Y*CellSize, 0)をワールドへ変換する
	*/
	UFUNCTION(BlueprintCallable, Category = "Dungeon|Placement", meta = (WorldContext = "WorldContextObject"))
	static bool TryFindPlacement(
		const UObject*						WorldContextObject,
		UPARAM(ref) FDungeonPlacementState& State,
		int32								MapWidth,
		float								CellSize,
		const FTransform&					GridToWorld,
		const FDungeonPlacementSettings&	Settings,
		const TArray<FVector>&				ExclusionLocations,
		const TArray<FVector>&				OccupiedLocations,
		const TArray<AActor*>&				ActorsToIgnore,
		FVector&							FloorLocation,
		FVector&							SpawnLocation);

	/**
	* 外周壁につながっていない壁の集合を検索する
	* 
	* WallKeys 
	* X・Yはグリッド座標、Zは壁の向き
	* 
	* InteriorFlags 
	* 壁の両側に床があればtrue
	* 
	* MaxRemoveWallCount 
	* 削除対象にする壁の最大枚数。0の場合は削除制限なし
	* 
	* RemoveIndices
	* 削除対象となる元配列のIndex
	*/
	UFUNCTION(BlueprintCallable, Category = "Dungeon|Placement")
	static void FindIsolatedWallIndices(
		const TArray<FIntVector>&	WallKeys,
		const TArray<bool>&			InteriorFlags,
		int32						MaxRemoveWallCount,
		TArray<int32>&				RemoveIndices);

};
