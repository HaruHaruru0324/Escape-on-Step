#include "Generation/Backroom/Runtime/DungeonSpawnSafetyLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"

namespace DungeonSpawnSafety
{
    const FName GeneratedPropTag(TEXT("BackroomGeneratedPhysicsProp"));

    void RemoveProp(AActor* Actor)
    {
        // Destroyがフレーム末まで遅れても、物理の押し出しを発生させない。
        Actor->SetActorEnableCollision(false);
        Actor->Destroy();
    }
}

bool UDungeonSpawnSafetyLibrary::BoundsOverlapCapsule(const FBox& Bounds,
    const FVector& CapsuleCenter, float Radius, float HalfHeight, float Clearance)
{
    if (!Bounds.IsValid || CapsuleCenter.ContainsNaN()) return false;

    const float SegmentHalf = FMath::Max(HalfHeight - Radius, 0.f);
    const FVector ClosestOnAxis(CapsuleCenter.X, CapsuleCenter.Y,
        FMath::Clamp(Bounds.GetCenter().Z, CapsuleCenter.Z - SegmentHalf, CapsuleCenter.Z + SegmentHalf));
    return Bounds.ComputeSquaredDistanceToPoint(ClosestOnAxis) <=
        FMath::Square(FMath::Max(0.f, Radius) + FMath::Max(0.f, Clearance));
}

bool UDungeonSpawnSafetyLibrary::EnableSafePropPhysics(AActor* Generator,
    UPrimitiveComponent* Prop, float PlayerClearance)
{
    if (!IsValid(Generator) || !IsValid(Prop) || !IsValid(Prop->GetOwner())) return false;

    AActor* Actor = Prop->GetOwner();
    // 後の開始地点クリア処理で、他人の配置物や床・壁を対象にしないための所有情報。
    Actor->SetOwner(Generator);
    Actor->Tags.AddUnique(DungeonSpawnSafety::GeneratedPropTag);
    Prop->UpdateBounds();

    if (ACharacter* Player = UGameplayStatics::GetPlayerCharacter(Generator, 0))
    {
        const auto* Capsule = Player->GetCapsuleComponent();
        if (BoundsOverlapCapsule(Prop->Bounds.GetBox(), Capsule->GetComponentLocation(),
            Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), PlayerClearance))
        {
            DungeonSpawnSafety::RemoveProp(Actor);
            return false;
        }
    }

    Prop->SetMobility(EComponentMobility::Movable);
    Prop->SetSimulatePhysics(true);
    return Prop->IsSimulatingPhysics();
}

int32 UDungeonSpawnSafetyLibrary::ClearGeneratedPropsAtSpawn(AActor* Generator,
    ACharacter* Player, FVector SpawnLocation, float PlayerClearance)
{
    if (!IsValid(Generator) || !IsValid(Player) || !Generator->GetWorld()) return 0;

    const auto* Capsule = Player->GetCapsuleComponent();
    int32 Removed = 0;
    for (TActorIterator<AActor> It(Generator->GetWorld()); It; ++It)
    {
        AActor* Actor = *It;
        if (!IsValid(Actor) || Actor->GetOwner() != Generator ||
            !Actor->ActorHasTag(DungeonSpawnSafety::GeneratedPropTag)) continue;

        TInlineComponentArray<UPrimitiveComponent*> Components(Actor);
        for (const auto* Component : Components)
        {
            if (BoundsOverlapCapsule(Component->Bounds.GetBox(), SpawnLocation,
                Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), PlayerClearance))
            {
                DungeonSpawnSafety::RemoveProp(Actor);
                ++Removed;
                break;
            }
        }
    }
    return Removed;
}
