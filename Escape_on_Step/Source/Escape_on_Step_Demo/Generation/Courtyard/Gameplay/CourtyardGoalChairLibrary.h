#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CourtyardGoalChairLibrary.generated.h"

UCLASS()
class ESCAPE_ON_STEP_DEMO_API UCourtyardGoalChairLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** ゴール自身が椅子を持つならそれを使う。共有BPやメッシュ資産は保存・変更しない。 */
    UFUNCTION(BlueprintCallable, Category="Courtyard|Goal")
    static bool ReuseBuiltInGoalChair(AActor* GoalActor, double ChairYawOffset=180.0);
};
