#include "Generation/Courtyard/Gameplay/CourtyardGoalChairLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

bool UCourtyardGoalChairLibrary::ReuseBuiltInGoalChair(AActor* GoalActor, double ChairYawOffset)
{
    if (!IsValid(GoalActor)) return false;
    TInlineComponentArray<UStaticMeshComponent*> Components(GoalActor);
    for (auto* Component : Components)
    {
        const UStaticMesh* Mesh = Component->GetStaticMesh();
        if (!Mesh || !Component->IsVisible() || Component->bHiddenInGame) continue;
        // 現在の共有BPは「Chear」という名前。通常のChairメッシュ名・明示タグにも対応する。
        const bool IsChair = Component->GetFName()==TEXT("Chear") ||
            Component->ComponentHasTag(TEXT("GoalChair")) ||
            Mesh->GetName().StartsWith(TEXT("SM_Chair"),ESearchCase::IgnoreCase);
        if (!IsChair) continue;

        FRotator Rotation = Component->GetComponentRotation();
        const double TargetYaw = GoalActor->GetActorRotation().Yaw + ChairYawOffset;
        // 元から180度で配置されている椅子を、さらに180度回して戻してしまわない。
        if (!FMath::IsNearlyZero(FMath::UnwindDegrees(Rotation.Yaw-TargetYaw)))
        {
            Component->SetMobility(EComponentMobility::Movable);
            Rotation.Yaw = TargetYaw;
            Component->SetWorldRotation(Rotation,false,nullptr,ETeleportType::TeleportPhysics);
        }
        return true;
    }
    return false;
}
