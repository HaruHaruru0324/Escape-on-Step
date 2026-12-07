#pragma once

#include "CoreMinimal.h"
#include "Generation/Courtyard/Layout/CourtyardLayout.h"
#include "CourtyardRecoveryLibrary.generated.h"

/** 乱数探索や部品カタログが使えない場合にも、検査済みの周回路を用意する。 */
UCLASS()
class ESCAPE_ON_STEP_DEMO_API UCourtyardRecoveryLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Courtyard ISM|Recovery")
    static bool BuildFallbackPlan(FCourtyardPlan& Plan, FString& Error);

    /** 床だけでなく部屋・接続・開始地点・ゴールの座標を一緒にずらす。 */
    UFUNCTION(BlueprintCallable, Category="Courtyard ISM|Recovery")
    static void OffsetPlan(UPARAM(ref) FCourtyardPlan& Plan, FIntPoint Offset);
};
