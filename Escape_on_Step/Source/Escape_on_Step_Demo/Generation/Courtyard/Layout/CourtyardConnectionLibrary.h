#pragma once

#include "CoreMinimal.h"
#include "CourtyardLayout.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CourtyardConnectionLibrary.generated.h"

/** 部屋から、トンネルを通って細道へ出る接続口候補 */
USTRUCT(BlueprintType)
struct FCourtyardTunnelPort
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Connection")
	int32 RoomId = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Connection")
	FIntPoint InsideCell = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Connection")
	FIntPoint TunnelCell = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Connection")
	FIntPoint RoadCell = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Connection")
	int32 Direction = 0;
};

/** 部屋の入口候補をBPと経路探索に供給する。 */
UCLASS()
class ESCAPE_ON_STEP_DEMO_API UCourtyardConnectionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
	
public:

	/**
	* 部屋の外周から、1セルのトンネルとその外側の道を
	* 確保できる接続口候補を列挙する
	* データの登録や部屋の変更は行わない
	*/
	UFUNCTION(BlueprintCallable, Category = "Courtyard BP|Connection")
	static void CollectTunnelPorts(
		int32 RoomId,
		const TArray<FCourtyardNode>&	Rooms,
		const TMap<FIntPoint, int32>&	Owners,
		const TMap<FIntPoint, bool>&	RoadCells,
		const TMap<FIntPoint, int32>&	UsedEntrances,
		int32							Limit,
		TArray<FCourtyardTunnelPort>&	Ports);

    // 探索用の集合と部屋別の入口配列を変換せずに使う。
    static void CollectNativeTunnelPorts(
        int32 RoomId, const TArray<FCourtyardNode>& Rooms,
        const TMap<FIntPoint, int32>& Owners, const TSet<FIntPoint>& RoadCells,
        const TArray<FIntPoint>& UsedEntrances, int32 Limit,
        TArray<FCourtyardTunnelPort>& Ports);
};
