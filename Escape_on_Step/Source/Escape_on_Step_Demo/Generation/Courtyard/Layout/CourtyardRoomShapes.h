#pragma once

#include "CoreMinimal.h"
#include "Generation/Courtyard/Layout/CourtyardLayout.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CourtyardRoomShapes.generated.h"

/** 部屋単体の床形状。接続トンネル、通路は含めない */
UENUM(BlueprintType)
enum class ECourtyardRoomFloorShape : uint8
{
	Small		UMETA(DisplayName = "Small 1x1"),
	Rectanble	UMETA(DisplayName = "Rectangle"),
	LShape		UMETA(DisplayName = "L Shape"),
	UShape		UMETA(DisplayName = "U Shape")
};

/** 部屋の床形状を補助する。配置・接続・壁タイプの判断は既存BPが担当する。 */
UCLASS()
class ESCAPE_ON_STEP_DEMO_API UCourtyardRoomShapes : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** 1セル小部屋の斜め隣を道に使わず、各入口の直線トンネル用セルを保護する。 */
    UFUNCTION(BlueprintPure, Category = "Courtyard BP|Room Shape")
    static bool CanUseSmallRoomApproachCell(const TArray<FCourtyardNode>& Rooms, FIntPoint Cell);

    /** 既存BP互換の床入力。1セルへの削り込みをせず、曲がりと元の幅2セルを維持する。NarrowingLengthは互換用。 */
    UFUNCTION(BlueprintPure, Category = "Courtyard BP|Room Shape")
    static TArray<FIntPoint> MakeHybridRoomFloor(const TArray<FIntPoint>& OriginalFloor,
        int32 LayoutSeed, int32 RoomId, int32 NarrowingLength = 2);

    /** 外側から空白を探索し、部屋の外接範囲内にある閉じた穴だけを床へ変える。 */
    UFUNCTION(BlueprintCallable, Category = "Courtyard BP|Room Shape")
    static int32 FillEnclosedRoomHoles(UPARAM(ref) FCourtyardPlan& Plan);
    /** 大きな四角い床には、入口を壊さない外向きの切り欠きを作る。 */
    static int32 RemovePlainRectangularRooms(FCourtyardPlan& Plan,
        const TArray<FIntPoint>& ProtectedCells = {});

	/**
	* 原点基準で部屋の床を作る
	* BaseSizeは回転前の外形寸法
	*/
	UFUNCTION(BlueprintCallable, Category = "Courtyard BP|Room Shape")
	static bool BuildRoomFloorShape(
		ECourtyardRoomFloorShape	Shape,
		FIntPoint					BaseSize,
		int32						QuarterTurns,
		FIntPoint&					ActualSize,
		TArray<FIntPoint>&			LocalFloorCells);

	/** 原点基準の床セルを、部屋の配置座標へ移動する */
	UFUNCTION(BlueprintPure, Category = "Courtyard BP|Room Shape")
	static TArray<FIntPoint> OffsetRoomFloorCells(
		const TArray<FIntPoint>&	LocalFloorCells,
		FIntPoint					RoomPosition);
};
