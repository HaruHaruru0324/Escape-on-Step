#if WITH_DEV_AUTOMATION_TESTS
#include "Generation/Courtyard/Layout/CourtyardRecoveryLibrary.h"
#include "Generation/Courtyard/ISM/CourtyardISMGenerator.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCourtyardRecoveryTest, "EscapeOnStep.Dungeon.CourtyardRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCourtyardRecoveryTest::RunTest(const FString&)
{
    FCourtyardPlan Plan;
    FString Error;
    if (!TestTrue(TEXT("Fixed fallback plan passes the full layout validator"),
        UCourtyardRecoveryLibrary::BuildFallbackPlan(Plan,Error)))
    { AddError(Error); return false; }
    TestTrue(TEXT("Fallback has floors and return routes"), Plan.Cells.Num()>30 && Plan.LoopCount>=3);
    const int32 Count = Plan.Cells.Num();
    const FIntPoint Start = Plan.StartCell;
    for (const FIntPoint Offset : {FIntPoint(100,-80),FIntPoint(-30,400)})
    {
        auto Moved = Plan;
        UCourtyardRecoveryLibrary::OffsetPlan(Moved,Offset);
        TestTrue(TEXT("Offset preserves logical connectivity and all ownership data"),
            UCourtyardLayoutLibrary::ValidateCourtyardPlan(Moved,Error));
        TestEqual(TEXT("Offset preserves the floor count"),Moved.Cells.Num(),Count);
        TestEqual(TEXT("Spawn cell moves together with floors"),Moved.StartCell,Start+Offset);
    }

    UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
    GameInstance->InitializeStandalone();
    UWorld* World = GameInstance->GetWorld();
    ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
    GameInstance->AddLocalPlayer(LocalPlayer, FPlatformUserId::CreateFromInternalId(0));
    auto* Player = World->SpawnActor<ACharacter>(FVector(0,0,100),FRotator::ZeroRotator);
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->SetPlayer(LocalPlayer);
    Controller->Possess(Player);
    TestEqual(TEXT("Test world exposes its local player"), UGameplayStatics::GetPlayerCharacter(World,0), Player);
    auto* Generator = World->SpawnActor<ACourtyardISMGenerator>();
    Generator->MaxGenerationRetries = 1;
    Generator->Seed = 17;
    Generator->GoalClass = AActor::StaticClass();
    // Themeとカタログを欠損させ、ランダムSeedの変更では直らない失敗を強制する。
    Generator->FailBlueprintLayout(TEXT("Forced missing catalog test"));
    TestTrue(TEXT("Failure schedules recovery instead of releasing player over an empty map"),Generator->bRecoveryPending);
    for (int32 Tick=0;Tick<2000 && !Generator->bGenerationComplete;++Tick)
    {
        ++GFrameCounter; // 単体テスト内でもTimerManagerの「次フレーム」を進める。
        World->GetTimerManager().Tick(.016f);
    }
    TestTrue(TEXT("Exhausted retries produce a playable primitive fallback"),Generator->bGenerationComplete);
    TestTrue(TEXT("Fallback is reported to Blueprint"),Generator->bUsingFallbackLayout);
    TestFalse(TEXT("Recovered map is not left in failure state"),Generator->bGenerationFailed);
    TestEqual(TEXT("Every fallback floor cell passes physical reachability"),
        Generator->PhysicallyReachableCells,Generator->Plan.Cells.Num());
    TestEqual(TEXT("User fixed Seed is restored"),Generator->Seed,17);
    TestFalse(TEXT("Fallback does not teleport back to invalid introduction"),Generator->ShouldUseCourtyardIntroduction());
    Generator->ClearCourtyardISM();
    TestFalse(TEXT("Explicit clear cancels pending recovery"),Generator->bRecoveryPending);
    GameInstance->Shutdown();
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
