#if WITH_EDITOR
#include "Engine/Blueprint.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace CourtyardGoalUEditor
{
    void Install()
    {
        auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/AutoCreateMap/Courtyard/ISMPrototype/Blueprints/BP_Courtyard_Generator_OrganicBP.BP_Courtyard_Generator_OrganicBP"));
        check(BP);
        UEdGraph* Graph=nullptr;
        for (UEdGraph* G : BP->FunctionGraphs) if (G->GetName()==TEXT("OBMakeGoalRouteCandidate")) Graph=G;
        check(Graph);
        UK2Node_FunctionEntry* Entry=nullptr;
        for (UEdGraphNode* N : Graph->Nodes) if (auto* E=Cast<UK2Node_FunctionEntry>(N)) Entry=E;
        check(Entry);
        const auto* Schema=GetDefault<UEdGraphSchema_K2>();
        const auto Link=[&](UEdGraphPin* A,UEdGraphPin* B){check(Schema->TryCreateConnection(A,B));};
        const auto Replace=[&](UEdGraphPin* A,UEdGraphPin* B){B->BreakAllPinLinks();Link(A,B);};
        const auto Node=[&](const TCHAR* Name)->UEdGraphNode*
        {
            for (UEdGraphNode* N : Graph->Nodes) if (N->GetName()==Name) return N;
            check(false);return nullptr;
        };
        const auto SetLength=[&](const TCHAR* Name)->UK2Node_VariableSet*
        {
            for (UEdGraphNode* N : Graph->Nodes)
                if (auto* V=Cast<UK2Node_VariableSet>(N);V && V->VariableReference.GetMemberName()==Name) return V;
            check(false);return nullptr;
        };
        if (!Entry->NodeComment.Contains(TEXT("U字ゴール：")))
        {
            FEdGraphPinType IntType;IntType.PinCategory=UEdGraphSchema_K2::PC_Int;
            for (const FName Name : {FName(TEXT("GoalURunLength")),FName(TEXT("GoalUBridgeLength"))})
            {
                if (FBlueprintEditorUtils::FindNewVariableIndex(BP,Name)==INDEX_NONE)
                    check(FBlueprintEditorUtils::AddMemberVariable(BP,Name,IntType,TEXT("2")));
                FBlueprintEditorUtils::SetBlueprintVariableCategory(BP,Name,nullptr,FText::FromString(TEXT("Goal Corridor|U Shape")));
            }
            const auto Call=[&](const TCHAR* Name,int32 X,int32 Y)
            {
                auto* N=NewObject<UK2Node_CallFunction>(Graph);Graph->AddNode(N,false,false);N->CreateNewGuid();
                auto* F=UKismetMathLibrary::StaticClass()->FindFunctionByName(Name);check(F);
                N->SetFromFunction(F);N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=Y;return N;
            };
            const auto Get=[&](const TCHAR* Name,int32 X,int32 Y)
            {
                auto* N=NewObject<UK2Node_VariableGet>(Graph);Graph->AddNode(N,false,false);N->CreateNewGuid();
                N->VariableReference.SetSelfMember(Name);N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=Y;return N;
            };
            auto* First=SetLength(TEXT("Length1"));auto* Bridge=SetLength(TEXT("Length2"));auto* Last=SetLength(TEXT("Length3"));
            auto* RunValue=Get(TEXT("GoalURunLength"),First->NodePosX-720,First->NodePosY+240);
            auto* Run=Call(TEXT("Clamp"),First->NodePosX-480,First->NodePosY+240);
            Link(RunValue->FindPinChecked(TEXT("GoalURunLength")),Run->FindPinChecked(TEXT("Value")));
            Schema->TrySetDefaultValue(*Run->FindPinChecked(TEXT("Min")),TEXT("1"));
            Schema->TrySetDefaultValue(*Run->FindPinChecked(TEXT("Max")),TEXT("3"));
            auto* AddFirst=Call(TEXT("Add_IntInt"),First->NodePosX-240,First->NodePosY+240);
            Link(Run->FindPinChecked(TEXT("ReturnValue")),AddFirst->FindPinChecked(TEXT("A")));
            Schema->TrySetDefaultValue(*AddFirst->FindPinChecked(TEXT("B")),TEXT("3"));
            Replace(AddFirst->FindPinChecked(TEXT("ReturnValue")),First->FindPinChecked(TEXT("Length1")));
            auto* AddLast=Call(TEXT("Add_IntInt"),Last->NodePosX-240,Last->NodePosY+440);
            Link(Run->FindPinChecked(TEXT("ReturnValue")),AddLast->FindPinChecked(TEXT("A")));
            Schema->TrySetDefaultValue(*AddLast->FindPinChecked(TEXT("B")),TEXT("1"));
            Replace(AddLast->FindPinChecked(TEXT("ReturnValue")),Last->FindPinChecked(TEXT("Length3")));
            auto* GapValue=Get(TEXT("GoalUBridgeLength"),Bridge->NodePosX-480,Bridge->NodePosY+640);
            auto* Gap=Call(TEXT("Clamp"),Bridge->NodePosX-240,Bridge->NodePosY+640);
            Link(GapValue->FindPinChecked(TEXT("GoalUBridgeLength")),Gap->FindPinChecked(TEXT("Value")));
            Schema->TrySetDefaultValue(*Gap->FindPinChecked(TEXT("Min")),TEXT("2"));
            Schema->TrySetDefaultValue(*Gap->FindPinChecked(TEXT("Max")),TEXT("3"));
            Replace(Gap->FindPinChecked(TEXT("ReturnValue")),Bridge->FindPinChecked(TEXT("Length2")));
            // 2回曲がり、3区間目を最初の進行方向の逆向きに固定する。左右は抽選を残す。
            Replace(Node(TEXT("K2Node_CallFunction_0"))->FindPinChecked(TEXT("ReturnValue")),Node(TEXT("K2Node_IfThenElse_0"))->FindPinChecked(TEXT("Condition")));
            auto* TwoTurns=Node(TEXT("K2Node_IfThenElse_1"))->FindPinChecked(TEXT("Condition"));TwoTurns->BreakAllPinLinks();Schema->TrySetDefaultValue(*TwoTurns,TEXT("true"));
            auto* ReturnLeg=Node(TEXT("K2Node_IfThenElse_2"))->FindPinChecked(TEXT("Condition"));ReturnLeg->BreakAllPinLinks();Schema->TrySetDefaultValue(*ReturnLeg,TEXT("false"));
            Entry->NodeComment=TEXT("U字ゴール：両脚を平行にし、短い横通路でつなぐ。GoalURunLengthは1～3、GoalUBridgeLengthは2～3。TurnCount引数は既存呼出しとの互換用。");
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        }
        // 配置済みActorのDetailsからも長さ・間隔を変更できるようにする。
        FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP,TEXT("GoalURunLength"),false);
        FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP,TEXT("GoalUBridgeLength"),false);
        FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave,&Log);
        bool Saved=false;
        if (!Log.NumErrors)
        {
            FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
            Saved=UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),Args);
        }
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("errors=%d warnings=%d saved=%d\n"),Log.NumErrors,Log.NumWarnings,Saved),*(FPaths::ProjectSavedDir()/TEXT("GoalUInstall.txt")));
    }
}
static FAutoConsoleCommand InstallGoalU(TEXT("GoalU.Install"),TEXT("Install U-shaped goal route nodes in the AutoCreateMap Organic BP only."),FConsoleCommandDelegate::CreateStatic(&CourtyardGoalUEditor::Install));
#endif

