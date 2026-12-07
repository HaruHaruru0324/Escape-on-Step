#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Generation/Courtyard/Rendering/CourtyardGenerator.h"
#include "CourtyardGoalPortals.generated.h"

UCLASS()
class ESCAPE_ON_STEP_DEMO_API UCourtyardGoalPortals : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** U字専用通路の平行な2本だけを、既存のトンネル描画へ渡す。地形は変更しない。 */
    UFUNCTION(BlueprintPure, Category="Courtyard|Goal")
    static TArray<FCourtyardLink> FindGoalUTunnelRuns(
        const TArray<FIntPoint>& OrderedRoute, const FCourtyardPlan& Plan);
};
