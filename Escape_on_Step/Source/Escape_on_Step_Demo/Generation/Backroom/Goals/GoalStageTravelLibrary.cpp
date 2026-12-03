#include "Generation/Backroom/Goals/GoalStageTravelLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Actor.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"

FName UGoalStageTravelLibrary::GetGoalStage(AActor* Goal)
{
    if (!IsValid(Goal)) return NAME_None;
    const FNameProperty* Property = FindFProperty<FNameProperty>(Goal->GetClass(), TEXT("NextStageLevel"));
    return Property ? Property->GetPropertyValue_InContainer(Goal) : NAME_None;
}

void UGoalStageTravelLibrary::TravelToGoalStage(UObject* WorldContextObject, AActor* Goal)
{
    UGameInstance* Instance = UGameplayStatics::GetGameInstance(WorldContextObject);
    if (!Instance) return;
    const FName Destination = GetGoalStage(Goal);
    auto Call = [&](const TCHAR* Name)
    {
        if (UFunction* Function = Instance->FindFunction(Name)) Instance->ProcessEvent(Function, nullptr);
    };
    if (Destination.IsNone())
    {
        Call(TEXT("NextStage"));
        return;
    }
    // 誤った指定をタイトルやチュートリアルへ置き換えず、現在のステージに留めて理由を記録する。
    if (!FPackageName::DoesPackageExist(Destination.ToString()))
    {
        UE_LOG(LogTemp, Error, TEXT("GOAL_TRAVEL invalid NextStageLevel: %s"), *Destination.ToString());
        return;
    }
    Call(TEXT("GameEnd"));
    Call(TEXT("SavePointReset"));
    Call(TEXT("InitProcess"));
    UE_LOG(LogTemp, Display, TEXT("GOAL_TRAVEL explicit destination=%s"), *Destination.ToString());
    UGameplayStatics::OpenLevel(WorldContextObject, Destination, true);
}
