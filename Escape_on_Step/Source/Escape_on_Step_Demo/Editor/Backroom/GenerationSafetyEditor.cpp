#if WITH_EDITOR
#include "Generation/Backroom/Runtime/DungeonSpawnSafetyLibrary.h"
#include "Generation/Courtyard/ISM/CourtyardISMGenerator.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Blueprint.h"
#include "EdGraphSchema_K2.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Self.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace GenerationSafetyEditor
{
    UK2Node_CallFunction* Call(UEdGraph* Graph, UFunction* Function, int32 X, int32 Y)
    {
        auto* Node = NewObject<UK2Node_CallFunction>(Graph);
        Graph->AddNode(Node, false, false);
        Node->CreateNewGuid();
        Node->SetFromFunction(Function);
        Node->AllocateDefaultPins();
        Node->NodePosX = X;
        Node->NodePosY = Y;
        return Node;
    }

    UEdGraphPin* Self(UEdGraph* Graph, int32 X, int32 Y)
    {
        auto* Node = NewObject<UK2Node_Self>(Graph);
        Graph->AddNode(Node, false, false);
        Node->CreateNewGuid();
        Node->AllocateDefaultPins();
        Node->NodePosX = X;
        Node->NodePosY = Y;
        return Node->FindPinChecked(TEXT("self"));
    }

    void Connect(UEdGraphPin* From, UEdGraphPin* To)
    {
        check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To));
    }

    bool CompileAndSave(UBlueprint* BP, FString& Report)
    {
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        FCompilerResultsLog Log;
        FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipSave, &Log);
        Report += FString::Printf(TEXT("%s errors=%d warnings=%d\n"), *BP->GetName(), Log.NumErrors, Log.NumWarnings);
        if (Log.NumErrors) return false;
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        return UPackage::SavePackage(BP->GetOutermost(), BP,
            *FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args);
    }

    void Install()
    {
        FString Report;
        auto* BP = LoadObject<UBlueprint>(nullptr,
            TEXT("/Game/AutoCreateMap/Room/AutoMapData/Blueprints/BP_Backroom_Renderer.BP_Backroom_Renderer"));
        check(BP);
        UEdGraph* Props = nullptr;
        UEdGraph* Spawn = nullptr;
        for (UEdGraph* Graph : BP->FunctionGraphs)
        {
            if (Graph->GetName() == TEXT("Spawn_room_enemies")) Props = Graph;
            if (Graph->GetName() == TEXT("Put_player_on_reserved_route")) Spawn = Graph;
        }
        check(Props && Spawn);
        bool bInstalled = false;
        for (UEdGraphNode* Node : Props->Nodes)
            if (auto* Function = Cast<UK2Node_CallFunction>(Node))
                bInstalled |= Function->FunctionReference.GetMemberName() == TEXT("EnableSafePropPhysics");
        if (!bInstalled)
        {
            TArray<UK2Node_CallFunction*> PhysicsNodes;
            for (UEdGraphNode* Node : Props->Nodes)
                if (auto* Function = Cast<UK2Node_CallFunction>(Node);
                    Function && Function->FunctionReference.GetMemberName() == TEXT("SetSimulatePhysics"))
                    PhysicsNodes.Add(Function);
            check(PhysicsNodes.Num() == 3);
            for (auto* Physics : PhysicsNodes)
            {
                auto* Target = Physics->FindPinChecked(TEXT("self"));
                check(Target->LinkedTo.Num() == 1);
                auto* Component = Target->LinkedTo[0];
                auto* Input = Physics->FindPinChecked(TEXT("execute"));
                auto* Then = Physics->FindPinChecked(TEXT("then"));
                check(Input->LinkedTo.Num() == 1 && Then->LinkedTo.Num() == 1);
                auto* Previous = Input->LinkedTo[0];
                auto* Next = Then->LinkedTo[0];
                // 現行の接続は Spawn → Physics → Mobility → Mesh。Mesh設定後へ移す。
                auto* Mobility = CastChecked<UK2Node_CallFunction>(Next->GetOwningNode());
                auto* Mesh = CastChecked<UK2Node_CallFunction>(Mobility->FindPinChecked(TEXT("then"))->LinkedTo[0]->GetOwningNode());
                check(Mesh->FunctionReference.GetMemberName() == TEXT("SetStaticMesh"));
                const auto Followers = Mesh->FindPinChecked(TEXT("then"))->LinkedTo;
                Physics->BreakAllNodeLinks();
                Props->RemoveNode(Physics);
                Connect(Previous, Next);
                auto* Safe = Call(Props, UDungeonSpawnSafetyLibrary::StaticClass()->FindFunctionByName(TEXT("EnableSafePropPhysics")),
                    Mesh->NodePosX + 256, Mesh->NodePosY);
                Mesh->FindPinChecked(TEXT("then"))->BreakAllPinLinks();
                Connect(Mesh->FindPinChecked(TEXT("then")), Safe->FindPinChecked(TEXT("execute")));
                Connect(Component, Safe->FindPinChecked(TEXT("Prop")));
                Connect(Self(Props, Safe->NodePosX - 128, Safe->NodePosY + 144), Safe->FindPinChecked(TEXT("Generator")));
                for (auto* Follower : Followers) Connect(Safe->FindPinChecked(TEXT("then")), Follower);
                Safe->NodeComment = TEXT("プレイヤーと重なる小物は物理を始めず除去する。");
            }
            for (UEdGraphNode* Node : Spawn->Nodes)
            {
                auto* Move = Cast<UK2Node_CallFunction>(Node);
                if (!Move || Move->FunctionReference.GetMemberName() != TEXT("K2_SetActorLocation")) continue;
                auto* Input = Move->FindPinChecked(TEXT("execute"));
                check(Input->LinkedTo.Num() == 1);
                auto* Before = Input->LinkedTo[0];
                auto* Clear = Call(Spawn, UDungeonSpawnSafetyLibrary::StaticClass()->FindFunctionByName(TEXT("ClearGeneratedPropsAtSpawn")),
                    Move->NodePosX - 300, Move->NodePosY);
                Input->BreakAllPinLinks();
                Connect(Before, Clear->FindPinChecked(TEXT("execute")));
                Connect(Clear->FindPinChecked(TEXT("then")), Input);
                Connect(Move->FindPinChecked(TEXT("self"))->LinkedTo[0], Clear->FindPinChecked(TEXT("Player")));
                Connect(Move->FindPinChecked(TEXT("NewLocation"))->LinkedTo[0], Clear->FindPinChecked(TEXT("SpawnLocation")));
                Connect(Self(Spawn, Clear->NodePosX - 128, Clear->NodePosY + 144), Clear->FindPinChecked(TEXT("Generator")));
                Clear->NodeComment = TEXT("最後の開始位置にも、生成小物が残っていないことを確認する。");
                break;
            }
            check(CompileAndSave(BP, Report));
        }
        else Report += TEXT("BackRoom safety already installed\n");

        // 代替マップ完成後に、親BPが古いIntroへプレイヤーを戻すことを防ぐ。
        auto* Courtyard = LoadObject<UBlueprint>(nullptr,
            TEXT("/Game/AutoCreateMap/Courtyard/ISMPrototype/Blueprints/BP_Courtyard_Generator_ISM.BP_Courtyard_Generator_ISM"));
        check(Courtyard);
        TArray<UEdGraph*> Graphs;
        Courtyard->GetAllGraphs(Graphs);
        int32 Guarded = 0;
        for (auto* Graph : Graphs)
        {
            const auto Nodes = Graph->Nodes;
            for (UEdGraphNode* Node : Nodes)
            {
                auto* Move = Cast<UK2Node_CallFunction>(Node);
                if (!Move || Move->FunctionReference.GetMemberName() != TEXT("MovePlayerHere")) continue;
                auto* Input = Move->FindPinChecked(TEXT("execute"));
                if (Input->LinkedTo.Num() != 1) continue;
                auto* Previous = Input->LinkedTo[0];
                if (Previous->GetOwningNode()->NodeComment.Contains(TEXT("Recovery intro guard"))) continue;
                const auto Followers = Move->FindPinChecked(TEXT("then"))->LinkedTo;
                auto* Branch = NewObject<UK2Node_IfThenElse>(Graph);
                Graph->AddNode(Branch, false, false); Branch->CreateNewGuid(); Branch->AllocateDefaultPins();
                Branch->NodePosX = Move->NodePosX - 256; Branch->NodePosY = Move->NodePosY;
                Branch->NodeComment = TEXT("Recovery intro guard: 代替マップでは古いIntroへ戻さない。");
                auto* Should = Call(Graph, ACourtyardISMGenerator::StaticClass()->FindFunctionByName(TEXT("ShouldUseCourtyardIntroduction")),
                    Branch->NodePosX - 64, Branch->NodePosY + 144);
                Input->BreakAllPinLinks();
                Connect(Previous, Branch->FindPinChecked(TEXT("execute")));
                Connect(Should->FindPinChecked(TEXT("ReturnValue")), Branch->FindPinChecked(TEXT("Condition")));
                Connect(Branch->FindPinChecked(TEXT("then")), Input);
                for (auto* Follower : Followers) Connect(Branch->FindPinChecked(TEXT("else")), Follower);
                ++Guarded;
            }
        }
        if (Guarded) check(CompileAndSave(Courtyard, Report));
        Report += FString::Printf(TEXT("intro_guards=%d\n"), Guarded);
        FFileHelper::SaveStringToFile(Report, *(FPaths::ProjectSavedDir() / TEXT("GenerationSafetyInstall.txt")));
        UE_LOG(LogTemp, Display, TEXT("GENERATION_SAFETY_INSTALL %s"), *Report);
    }
}

static FAutoConsoleCommand InstallGenerationSafety(TEXT("GenerationSafety.Install"),
    TEXT("Install spawn safety in the two AutoCreateMap Blueprints."),
    FConsoleCommandDelegate::CreateStatic(&GenerationSafetyEditor::Install));
#endif
