#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Courtyard/Gameplay/CourtyardGoalChairLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardGoalChairTest,"EscapeOnStep.Dungeon.CourtyardGoalChair",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardGoalChairTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    AActor* Goal=World->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Goal);
    Goal->SetRootComponent(Root);Root->RegisterComponent();
    auto* Chair=NewObject<UStaticMeshComponent>(Goal,TEXT("Chear"));
    Goal->AddInstanceComponent(Chair);Chair->SetupAttachment(Root);
    Chair->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Chair->SetMobility(EComponentMobility::Movable);Chair->RegisterComponent();
    Goal->SetActorRotation(FRotator(0,30,0));
    TestTrue(TEXT("Reuse a visible authored chair instead of spawning another"),UCourtyardGoalChairLibrary::ReuseBuiltInGoalChair(Goal,180));
    TestTrue(TEXT("Chair faces 180 degrees from goal"),FMath::IsNearlyZero(FMath::UnwindDegrees(Chair->GetComponentRotation().Yaw-210.)));
    TestTrue(TEXT("Goal facing is untouched"),FMath::IsNearlyEqual(Goal->GetActorRotation().Yaw,30.));
    UCourtyardGoalChairLibrary::ReuseBuiltInGoalChair(Goal,180);
    TestTrue(TEXT("Repeated preparation does not add another 180 degrees"),FMath::IsNearlyZero(FMath::UnwindDegrees(Chair->GetComponentRotation().Yaw-210.)));
    Chair->SetVisibility(false);
    TestFalse(TEXT("Hidden chair allows the separate-chair fallback"),UCourtyardGoalChairLibrary::ReuseBuiltInGoalChair(Goal,180));
    TestFalse(TEXT("Missing goal is safe"),UCourtyardGoalChairLibrary::ReuseBuiltInGoalChair(nullptr,180));
    World->DestroyWorld(false);
    return true;
}
#endif
