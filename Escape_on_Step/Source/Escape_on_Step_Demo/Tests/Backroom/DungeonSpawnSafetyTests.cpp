#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Backroom/Runtime/DungeonSpawnSafetyLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDungeonSpawnSafetyTest, "EscapeOnStep.Dungeon.SpawnSafety",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDungeonSpawnSafetyTest::RunTest(const FString&)
{
    const FVector Start(0,0,88);
    TestTrue(TEXT("Chair edge intersects even when its origin lies outside the player"),
        UDungeonSpawnSafetyLibrary::BoundsOverlapCapsule(FBox(FVector(30,-40,0),FVector(130,40,100)),Start,42,88,60));
    TestFalse(TEXT("Nearby wall beyond the requested clearance is untouched"),
        UDungeonSpawnSafetyLibrary::BoundsOverlapCapsule(FBox(FVector(180,-40,0),FVector(220,40,200)),Start,42,88,60));
    TestFalse(TEXT("Furniture on a different floor is not removed"),
        UDungeonSpawnSafetyLibrary::BoundsOverlapCapsule(FBox(FVector(-30,-30,400),FVector(30,30,450)),Start,42,88,60));

    UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
    GameInstance->InitializeStandalone();
    UWorld* World = GameInstance->GetWorld();
    ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
    GameInstance->AddLocalPlayer(LocalPlayer, FPlatformUserId::CreateFromInternalId(0));
    auto* Player = World->SpawnActor<ACharacter>(Start, FRotator::ZeroRotator);
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->SetPlayer(LocalPlayer);
    Controller->Possess(Player);
    TestEqual(TEXT("Test world exposes its local player"), UGameplayStatics::GetPlayerCharacter(World,0), Player);
    auto* Generator = World->SpawnActor<AActor>();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    const auto PropAt = [&](FVector At)
    {
        auto* Actor = World->SpawnActor<AStaticMeshActor>(At, FRotator::ZeroRotator);
        Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
        return Actor;
    };
    auto* Overlapping = PropAt(FVector(0,0,50));
    TestFalse(TEXT("Overlapping prop never starts simulation"),
        UDungeonSpawnSafetyLibrary::EnableSafePropPhysics(Generator,Overlapping->GetStaticMeshComponent()));
    TestTrue(TEXT("Overlapping prop is removed"), Overlapping->IsActorBeingDestroyed());
    auto* FutureStart = PropAt(FVector(600,0,50));
    TestTrue(TEXT("Distant prop keeps its physics"),
        UDungeonSpawnSafetyLibrary::EnableSafePropPhysics(Generator,FutureStart->GetStaticMeshComponent()));
    auto* Authored = PropAt(FVector(600,0,50));
    TestEqual(TEXT("Moving the player later removes only owned generated furniture"),
        UDungeonSpawnSafetyLibrary::ClearGeneratedPropsAtSpawn(Generator,Player,FVector(600,0,88)),1);
    TestFalse(TEXT("Unmarked artist object is not removed"), Authored->IsActorBeingDestroyed());
    GameInstance->Shutdown();
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
