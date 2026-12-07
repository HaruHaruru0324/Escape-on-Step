#include "Generation/Courtyard/ISM/CourtyardISMGenerator.h"
#include "Generation/Courtyard/Layout/CourtyardRecoveryLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

bool ACourtyardISMGenerator::ScheduleGenerationRecovery(const FString& Reason)
{
    if (!bRecoverGenerationFailures || bUsingFallbackLayout || !GetWorld() ||
        !GetWorld()->IsGameWorld() || GetWorld()->bIsTearingDown) return false;
    if (bRecoveryPending) return true;

    LastRecoveryReason = Reason;
    if (!bSeedOverriddenForRecovery)
    {
        ConfiguredSeedBeforeRecovery = Seed;
        bSeedOverriddenForRecovery = true;
        GenerationRetriesUsed = 0;
    }
    bRecoveryPending = true;
    FreezePrototypePlayer(true);

    // BPの実行スタック内で作り直すと、後続ノードが古い結果を上書きする。
    // 次フレームへ送ることで再帰呼出しとBPのInfinite Loopを避ける。
    RecoveryTimer = GetWorldTimerManager().SetTimerForNextTick(
        this, &ACourtyardISMGenerator::RecoverCourtyardGeneration);
    UE_LOG(LogTemp, Warning, TEXT("COURTYARD_RECOVERY scheduled retries=%d/%d reason=%s"),
        GenerationRetriesUsed, FMath::Clamp(MaxGenerationRetries, 0, 5), *Reason);
    return true;
}

void ACourtyardISMGenerator::RestoreRecoverySeed()
{
    if (bSeedOverriddenForRecovery)
    {
        Seed = ConfiguredSeedBeforeRecovery;
        bSeedOverriddenForRecovery = false;
    }
}

bool ACourtyardISMGenerator::RegenerateCourtyardForRecovery_Implementation()
{
    // 元のBP生成を優先するため、普段の部屋の形やBPでの判断を置き換えない。
    for (const FName Name : {FName(TEXT("GenerateOrganicCourtyardBP")), FName(TEXT("GenerateCourtyardBP"))})
    {
        UFunction* Function = FindFunction(Name);
        if (!Function) continue;
        bool bHasInputs = false;
        for (TFieldIterator<FProperty> It(Function); It; ++It)
        {
            if (It->HasAnyPropertyFlags(CPF_Parm) && !It->HasAnyPropertyFlags(CPF_ReturnParm))
                bHasInputs = true;
        }
        if (bHasInputs) continue;
        FStructOnScope Arguments(Function);
        ProcessEvent(Function, Arguments.GetStructMemory());
        return !bGenerationFailed;
    }
    return GenerateOrganicCourtyard();
}

void ACourtyardISMGenerator::RecoverCourtyardGeneration()
{
    bRecoveryPending = false;
    if (!GetWorld() || GetWorld()->bIsTearingDown) return;

    TGuardValue<bool> AttemptGuard(bRecoveryAttemptInProgress, true);
    if (GenerationRetriesUsed < FMath::Clamp(MaxGenerationRetries, 0, 5))
    {
        ++GenerationRetriesUsed;
        const uint32 Base = ConfiguredSeedBeforeRecovery >= 0
            ? uint32(ConfiguredSeedBeforeRecovery) : uint32(ActualSeed);
        Seed = int32((Base + uint32(GenerationRetriesUsed) * 7919u) & uint32(MAX_int32));
        UE_LOG(LogTemp, Display, TEXT("COURTYARD_RECOVERY retry=%d seed=%d"), GenerationRetriesUsed, Seed);
        const bool bStarted = RegenerateCourtyardForRecovery();
        if ((!bStarted || (!bPrototypeRendering && !bGenerationComplete)) && !bRecoveryPending)
            ScheduleGenerationRecovery(TEXT("Recovery Blueprint did not start rendering"));
        return;
    }

    if (!BuildRecoveryFallback())
    {
        RestoreRecoverySeed();
        FreezePrototypePlayer(false);
        UE_LOG(LogTemp, Error, TEXT("COURTYARD_RECOVERY fallback failed: %s"), *GenerationError);
    }
}

bool ACourtyardISMGenerator::BuildRecoveryFallback()
{
    FCourtyardPlan SafePlan;
    FString Error;
    if (!RecoveryCubeMesh || !UCourtyardRecoveryLibrary::BuildFallbackPlan(SafePlan, Error))
    {
        GenerationError = Error.IsEmpty() ? TEXT("Fallback cube mesh is unavailable") : Error;
        return false;
    }
    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!Player) { GenerationError = TEXT("Fallback player is unavailable"); return false; }

    ClearCourtyardISM();
    bUsingFallbackLayout = true;
    FreezePrototypePlayer(true);
    BuildStarted = FPlatformTime::Seconds();
    // 壊れたCellSize設定や薄い・複雑な部品の衝突形状に依存させない。
    if (!FMath::IsFinite(CellSize) || CellSize < 200 || CellSize > 800) CellSize = 320;

    FIntPoint Minimum(MAX_int32, MAX_int32), Maximum(MIN_int32, MIN_int32);
    for (const auto& Cell : SafePlan.Cells)
    {
        Minimum.X = FMath::Min(Minimum.X, Cell.Position.X);
        Minimum.Y = FMath::Min(Minimum.Y, Cell.Position.Y);
        Maximum.X = FMath::Max(Maximum.X, Cell.Position.X);
        Maximum.Y = FMath::Max(Maximum.Y, Cell.Position.Y);
    }
    const FIntPoint Span = Maximum - Minimum + FIntPoint(5, 5);
    const auto* CapsuleComponent = Player->GetCapsuleComponent();
    const float Half = CapsuleComponent->GetScaledCapsuleHalfHeight();
    const FCollisionShape Capsule = FCollisionShape::MakeCapsule(
        CapsuleComponent->GetScaledCapsuleRadius() + 3, Half);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(CourtyardFallbackClearance), false);
    for (TActorIterator<APawn> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);

    // 生成失敗の原因だったIntroや既存Actorに重ならない場所を選ぶ。
    // Actor自体は動かさずセル座標をずらすので、BP側のセル→座標変換もそのまま使える。
    bool bFound = false;
    double OutsideX = 0;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (*It == this || Cast<APawn>(*It)) continue;
        const FBox Bounds = It->GetComponentsBoundingBox(false);
        if (!Bounds.IsValid) continue;
        for (double X : {Bounds.Min.X, Bounds.Max.X})
            for (double Y : {Bounds.Min.Y, Bounds.Max.Y})
                OutsideX = FMath::Max(OutsideX, GetActorTransform().InverseTransformPosition(FVector(X,Y,Bounds.Max.Z)).X);
    }
    const FIntPoint OutsideOffset(FMath::CeilToInt(OutsideX / CellSize) - Minimum.X + 4, 0);
    TSet<FIntPoint> SafeFloors;
    for (const auto& Cell : SafePlan.Cells) SafeFloors.Add(Cell.Position);
    const FIntPoint SafeSteps[] = {{1,0},{0,1},{-1,0},{0,-1}};
    for (int32 Attempt = 0; Attempt < 26 && !bFound; ++Attempt)
    {
        const FIntPoint Offset = Attempt == 25 ? OutsideOffset
            : FIntPoint((Attempt % 5) * Span.X, (Attempt / 5) * Span.Y);
        bFound = true;
        for (const auto& Cell : SafePlan.Cells)
        {
            const FVector At = GetCellWorldPosition(Cell.Position + Offset, Half + 5);
            if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, Capsule, Query))
            { bFound = false; break; }
            for (const auto Step : SafeSteps)
            {
                if (SafeFloors.Contains(Cell.Position + Step) &&
                    GetWorld()->SweepTestByChannel(At, GetCellWorldPosition(Cell.Position + Step + Offset, Half + 5),
                        FQuat::Identity, ECC_Pawn, Capsule, Query))
                { bFound = false; break; }
            }
            if (!bFound) break;
        }
        if (bFound) UCourtyardRecoveryLibrary::OffsetPlan(SafePlan, Offset);
    }
    if (!bFound)
    {
        GenerationError = TEXT("No clear fallback area found");
        return false;
    }
    Plan = MoveTemp(SafePlan);
    ActualSeed = Plan.Seed;
    if (auto* Property = FindFProperty<FStructProperty>(GetClass(), TEXT("ResultPlan"));
        Property && Property->Struct == FCourtyardPlan::StaticStruct())
        Property->CopyCompleteValue(Property->ContainerPtrToValuePtr<void>(this), &Plan);

    const auto Box = [&](const FVector& Center, const FVector& Size, UMaterialInterface* Material)
    {
        FCourtyardISMMesh Entry;
        Entry.Mesh = RecoveryCubeMesh;
        if (Material) Entry.Materials.Add(Material);
        Entry.LocalTransform = FTransform(FRotator::ZeroRotator, Center, Size / 100.f) * GetActorTransform();
        Entry.CollisionProfile = TEXT("BlockAll");
        Entry.CollisionEnabled = ECollisionEnabled::QueryAndPhysics;
        Entry.bNavigation = true;
        QueueMesh(Entry);
    };
    TSet<FIntPoint> Floors;
    for (const auto& Cell : Plan.Cells) Floors.Add(Cell.Position);
    const FIntPoint Steps[] = {{1,0}, {0,1}, {-1,0}, {0,-1}};
    for (const auto& Cell : Plan.Cells)
    {
        const FVector Center(Cell.Position.X * CellSize, Cell.Position.Y * CellSize, 0);
        Box(Center - FVector(0,0,6), FVector(CellSize,CellSize,12), Theme ? Theme->StreetMaterial.Get() : nullptr);
        for (int32 Direction = 0; Direction < 4; ++Direction)
        {
            if (Floors.Contains(Cell.Position + Steps[Direction])) continue;
            const FVector At = Center + FVector(Steps[Direction].X, Steps[Direction].Y, 0) * CellSize * .5f;
            Box(At + FVector(0,0,175), Direction % 2 == 0
                ? FVector(12,CellSize,350) : FVector(CellSize,12,350), nullptr);
        }
    }

    // カタログ内の照明Actorも使わず、代替マップが真っ暗になることを防ぐ。
    for (const auto& Node : Plan.Nodes)
    {
        if (Node.FloorCells.IsEmpty()) continue;
        FActorSpawnParameters Params;
        Params.Owner = this;
        auto* Light = GetWorld()->SpawnActor<APointLight>(
            GetCellWorldPosition(Node.FloorCells[Node.FloorCells.Num()/2], 240), FRotator::ZeroRotator, Params);
        if (!Light) continue;
        CastChecked<UPointLightComponent>(Light->GetLightComponent())->SetMobility(EComponentMobility::Movable);
        CastChecked<UPointLightComponent>(Light->GetLightComponent())->SetIntensity(600);
        CastChecked<UPointLightComponent>(Light->GetLightComponent())->SetAttenuationRadius(CellSize * 3);
        PrototypeActors.Add(Light);
    }
    bBlueprintEntranceReady = false;
    bPrototypeRendering = true;
    PrototypePreparationMilliseconds = (FPlatformTime::Seconds() - BuildStarted) * 1000;
    UE_LOG(LogTemp, Warning, TEXT("COURTYARD_RECOVERY fallback cells=%d reason=%s"), Plan.Cells.Num(), *LastRecoveryReason);
    BuildTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ACourtyardISMGenerator::BuildNextBatch);
    return true;
}
