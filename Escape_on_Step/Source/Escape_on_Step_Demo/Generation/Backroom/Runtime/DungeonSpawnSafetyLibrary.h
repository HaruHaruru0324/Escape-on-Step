#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DungeonSpawnSafetyLibrary.generated.h"

class ACharacter;
class UPrimitiveComponent;

/** BackRoomで生成した物理小物だけを対象に、開始位置の安全を確保する。 */
UCLASS()
class ESCAPE_ON_STEP_DEMO_API UDungeonSpawnSafetyLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /** メッシュ・位置を設定した後に呼ぶ。プレイヤーに重なる小物は物理を開始せず除去する。 */
    UFUNCTION(BlueprintCallable, Category="Dungeon|Spawn Safety", meta=(DefaultToSelf="Generator"))
    static bool EnableSafePropPhysics(AActor* Generator, UPrimitiveComponent* Prop,
        float PlayerClearance = 60.f);

    /** テレポート前に呼ぶ。配置順が前後しても、移動先の生成小物を残さない。 */
    UFUNCTION(BlueprintCallable, Category="Dungeon|Spawn Safety", meta=(DefaultToSelf="Generator"))
    static int32 ClearGeneratedPropsAtSpawn(AActor* Generator, ACharacter* Player,
        FVector SpawnLocation, float PlayerClearance = 60.f);

    // 回転した家具もAABBで安全側に判定し、椅子の原点が遠くても見落とさない。
    static bool BoundsOverlapCapsule(const FBox& Bounds, const FVector& CapsuleCenter,
        float Radius, float HalfHeight, float Clearance);
};
