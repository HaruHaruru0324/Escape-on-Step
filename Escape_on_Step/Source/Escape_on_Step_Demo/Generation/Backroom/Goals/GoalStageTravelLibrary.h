#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GoalStageTravelLibrary.generated.h"

UCLASS()
class ESCAPE_ON_STEP_DEMO_API UGoalStageTravelLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    // ゴールBPのNextStageLevelを取得する。未指定ならNoneを返す。
    UFUNCTION(BlueprintPure, Category="Goal|Travel")
    static FName GetGoalStage(AActor* Goal);

    // テレビへ吸い込まれる演出の終了後に呼ぶ。明示指定を優先し、未指定のみ従来の進行を使う。
    UFUNCTION(BlueprintCallable, Category="Goal|Travel", meta=(WorldContext="WorldContextObject"))
    static void TravelToGoalStage(UObject* WorldContextObject, AActor* Goal);
};
