#if WITH_EDITOR
#include "CoreMinimal.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace BackroomLightPlacementEditor
{
// このコマンドは手動適用時だけ動く。ゲームでの切り替え処理はBPへ保存する。
void Apply()
{
    UBlueprint* BP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/AutoCreateMap/Room/AutoMapData/Blueprints/BP_Backroom_Renderer"));
    if (!BP) return;
    const FName Flag(TEXT("CheckLightPlacementCollision"));
    const TCHAR* ReportPath = TEXT("C:/_Team/Escape-on-Step-Demo/Escape_on_Step_Demo/Saved/BackroomLightCollisionFlag/apply_result.txt");
    if (BP->NewVariables.ContainsByPredicate([&](const FBPVariableDescription& V) { return V.VarName == Flag; }))
    {
        FFileHelper::SaveStringToFile(TEXT("Flag already exists; nothing changed"), ReportPath);
        return;
    }
    struct FTarget { UEdGraph* Graph; UK2Node_CallFunction* Trace; UEdGraphPin* Previous; UEdGraphPin* Clear; };
    TArray<FTarget> Targets;
    // 両方の天井ライト生成関数を確認してから編集する。敵・ゴールのTraceは対象外。
    for (UEdGraph* Graph : BP->FunctionGraphs)
    {
        if (Graph->GetFName() != TEXT("Generate_ceiling_light") && Graph->GetFName() != TEXT("Generate_Ceiling_Lights")) continue;
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Trace = Cast<UK2Node_CallFunction>(Node);
            if (!Trace || Trace->FunctionReference.GetMemberName() != TEXT("BoxTraceSingleForObjects")) continue;
            auto* Input = Trace->FindPinChecked(TEXT("execute"));
            auto* Then = Trace->FindPinChecked(TEXT("then"));
            if (Input->LinkedTo.Num() != 1 || Then->LinkedTo.Num() != 1) return;
            auto* HitBranch = Cast<UK2Node_IfThenElse>(Then->LinkedTo[0]->GetOwningNode());
            if (!HitBranch || !HitBranch->FindPinChecked(TEXT("Condition"))->LinkedTo.Contains(Trace->FindPinChecked(TEXT("ReturnValue")))) return;
            auto* Clear = HitBranch->FindPinChecked(TEXT("else"));
            if (Clear->LinkedTo.Num() != 1) return;
            Targets.Add({Graph, Trace, Input->LinkedTo[0], Clear->LinkedTo[0]});
        }
    }
    if (Targets.Num() != 2) return;
    FEdGraphPinType BoolType;
    BoolType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
    FBlueprintEditorUtils::AddMemberVariable(BP, Flag, BoolType, TEXT("false"));
    FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP, Flag, false);
    FBlueprintEditorUtils::SetBlueprintVariableCategory(BP, Flag, nullptr, FText::FromString(TEXT("Lighting|Placement")));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(BP, Flag, nullptr, TEXT("ToolTip"),
        TEXT("ON: 配置前に障害物をBox Traceで確認。OFF: この配置チェックだけを省略し、Wireに重なってもライトを生成する。床・壁・Wireの物理衝突設定は変えない。"));
    const auto* Schema = GetDefault<UEdGraphSchema_K2>();
    for (const FTarget& Target : Targets)
    {
        auto* Branch = NewObject<UK2Node_IfThenElse>(Target.Graph);
        Target.Graph->AddNode(Branch, false, false); Branch->CreateNewGuid(); Branch->AllocateDefaultPins();
        Branch->NodePosX = Target.Trace->NodePosX; Branch->NodePosY = Target.Trace->NodePosY;
        Branch->NodeComment = TEXT("OFFなら配置チェックを通さずライト生成へ。ONなら従来のBox Traceを使う。");
        Branch->bCommentBubbleVisible = true;
        auto* Get = NewObject<UK2Node_VariableGet>(Target.Graph);
        Target.Graph->AddNode(Get, false, false); Get->CreateNewGuid(); Get->VariableReference.SetSelfMember(Flag); Get->AllocateDefaultPins();
        Get->NodePosX = Branch->NodePosX - 256; Get->NodePosY = Branch->NodePosY + 160;
        Target.Trace->NodePosX += 320;
        Target.Previous->BreakLinkTo(Target.Trace->FindPinChecked(TEXT("execute")));
        if (!Schema->TryCreateConnection(Target.Previous, Branch->FindPinChecked(TEXT("execute"))) ||
            !Schema->TryCreateConnection(Get->FindPinChecked(Flag), Branch->FindPinChecked(TEXT("Condition"))) ||
            !Schema->TryCreateConnection(Branch->FindPinChecked(TEXT("then")), Target.Trace->FindPinChecked(TEXT("execute"))) ||
            !Schema->TryCreateConnection(Branch->FindPinChecked(TEXT("else")), Target.Clear)) return;
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipSave, &Log);
    FString Report = FString::Printf(TEXT("graphs=%d errors=%d warnings=%d\n"), Targets.Num(), Log.NumErrors, Log.NumWarnings);
    for (const auto& Message : Log.Messages) Report += Message->ToText().ToString() + TEXT("\n");
    if (Log.NumErrors == 0)
    {
        FBoolProperty* Property = FindFProperty<FBoolProperty>(BP->GeneratedClass, Flag);
        check(Property); Property->SetPropertyValue_InContainer(BP->GeneratedClass->GetDefaultObject(), false);
        FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
        const bool Saved = UPackage::SavePackage(BP->GetOutermost(), BP,
            *FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args);
        Report += FString::Printf(TEXT("saved=%d default=false\n"), Saved);
    }
    FFileHelper::SaveStringToFile(Report, ReportPath);
    UE_LOG(LogTemp, Display, TEXT("BACKROOM_LIGHT_PLACEMENT %s"), *Report);
}

void ConnectRegions()
{
    UBlueprint* BP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/AutoCreateMap/Room/AutoMapData/Blueprints/BP_Backroom_Renderer"));
    if (!BP) return;
    const FName Flag(TEXT("CheckLightPlacementCollision"));
    int32 Changed = 0;
    for (UEdGraph* Graph : BP->FunctionGraphs)
    {
        if (Graph->GetFName() != TEXT("Generate_Corridor_Lights")) continue;
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Call = Cast<UK2Node_CallFunction>(Node);
            if (!Call || Call->FunctionReference.GetMemberName() != TEXT("PlanRegionLightPositions")) continue;
            Call->ReconstructNode();
            auto* Input = Call->FindPinChecked(TEXT("bCheckPlacementCollision"));
            check(Input->LinkedTo.IsEmpty());
            auto* Get = NewObject<UK2Node_VariableGet>(Graph);
            Graph->AddNode(Get, false, false); Get->CreateNewGuid(); Get->VariableReference.SetSelfMember(Flag); Get->AllocateDefaultPins();
            Get->NodePosX = Call->NodePosX - 300; Get->NodePosY = Call->NodePosY + 360;
            check(GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(Get->FindPinChecked(Flag), Input));
            ++Changed;
        }
    }
    check(Changed == 1);
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FCompilerResultsLog Log;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipSave, &Log);
    FString Report = FString::Printf(TEXT("region_calls=%d errors=%d warnings=%d\n"), Changed, Log.NumErrors, Log.NumWarnings);
    for (const auto& Message : Log.Messages) Report += Message->ToText().ToString() + TEXT("\n");
    if (Log.NumErrors == 0)
    {
        FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
        const bool Saved = UPackage::SavePackage(BP->GetOutermost(), BP,
            *FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args);
        Report += FString::Printf(TEXT("saved=%d\n"), Saved);
    }
    FFileHelper::SaveStringToFile(Report, TEXT("C:/_Team/Escape-on-Step-Demo/Escape_on_Step_Demo/Saved/BackroomLightCollisionFlag/regions_result.txt"));
}
}
static FAutoConsoleCommand BackroomPlacementFlag(TEXT("BackroomLightPlacement.Install"), TEXT("Add the owned renderer's optional light-placement trace."), FConsoleCommandDelegate::CreateStatic(&BackroomLightPlacementEditor::Apply));
static FAutoConsoleCommand BackroomRegionFlag(TEXT("BackroomLightPlacement.ConnectRegions"), TEXT("Connect the same placement flag to the region planner."), FConsoleCommandDelegate::CreateStatic(&BackroomLightPlacementEditor::ConnectRegions));
#endif
