#if WITH_EDITOR
#include "Generation/Courtyard/Gameplay/CourtyardGoalChairLibrary.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMeshActor.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_SpawnActorFromClass.h"
#include "K2Node_VariableGet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace CourtyardGoalChairEditor
{
    void Install()
    {
        auto* BP=LoadObject<UBlueprint>(nullptr,TEXT("/Game/AutoCreateMap/Courtyard/ISMPrototype/Blueprints/BP_Courtyard_Generator_ISM.BP_Courtyard_Generator_ISM"));
        check(BP);
        UEdGraph* Graph=nullptr;
        for (UEdGraph* G : BP->FunctionGraphs) if (G->GetName()==TEXT("SpawnGoalBP")) Graph=G;
        check(Graph);
        const auto* Schema=GetDefault<UEdGraphSchema_K2>();
        const auto Link=[&](UEdGraphPin* A,UEdGraphPin* B){check(Schema->TryCreateConnection(A,B));};
        const auto Find=[&](const TCHAR* Name)->UEdGraphNode*
        {
            for (UEdGraphNode* N : Graph->Nodes) if (N->GetName()==Name) return N;
            check(false);return nullptr;
        };
        const auto Call=[&](UClass* Owner,const TCHAR* Name,int32 X,int32 Y)
        {
            auto* F=Owner->FindFunctionByName(Name);check(F);
            auto* N=NewObject<UK2Node_CallFunction>(Graph);Graph->AddNode(N,false,false);N->CreateNewGuid();
            N->SetFromFunction(F);N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=Y;return N;
        };
        const auto Get=[&](const TCHAR* Name,int32 X,int32 Y)
        {
            auto* N=NewObject<UK2Node_VariableGet>(Graph);Graph->AddNode(N,false,false);N->CreateNewGuid();
            N->VariableReference.SetSelfMember(Name);N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=Y;return N;
        };
        bool Installed=false;
        for (UEdGraphNode* N : Graph->Nodes)
            if (auto* C=Cast<UK2Node_CallFunction>(N);C && C->FunctionReference.GetMemberName()==TEXT("ReuseBuiltInGoalChair")) Installed=true;
        if (!Installed)
        {
            FEdGraphPinType Real;Real.PinCategory=UEdGraphSchema_K2::PC_Real;Real.PinSubCategory=UEdGraphSchema_K2::PC_Double;
            if (FBlueprintEditorUtils::FindNewVariableIndex(BP,TEXT("GoalChairYawOffset"))==INDEX_NONE)
                check(FBlueprintEditorUtils::AddMemberVariable(BP,TEXT("GoalChairYawOffset"),Real,TEXT("180.0")));
            FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP,TEXT("GoalChairYawOffset"),false);
            FBlueprintEditorUtils::SetBlueprintVariableCategory(BP,TEXT("GoalChairYawOffset"),nullptr,FText::FromString(TEXT("Goal Corridor|Placement")));
            UK2Node_SpawnActorFromClass* Chair=nullptr;
            for (UEdGraphNode* N : Graph->Nodes)
                if (auto* S=Cast<UK2Node_SpawnActorFromClass>(N);S && S->FindPinChecked(TEXT("Class"))->DefaultObject==AStaticMeshActor::StaticClass()) Chair=S;
            check(Chair);
            auto* Input=Chair->FindPinChecked(TEXT("execute"));check(Input->LinkedTo.Num()==1);
            auto* Before=Input->LinkedTo[0];Before->BreakLinkTo(Input);
            auto* Success=CastChecked<UK2Node_FunctionResult>(Find(TEXT("K2Node_FunctionResult_1")));
            const int32 X=Chair->NodePosX,Y=Chair->NodePosY;
            // Trueは横へ終了、Falseは下段の既存の単独椅子生成へ流す。
            for (UEdGraphNode* N : Graph->Nodes) if (N!=Success && N->NodePosX>=X) N->NodePosY+=480;
            auto* Reuse=Call(UCourtyardGoalChairLibrary::StaticClass(),TEXT("ReuseBuiltInGoalChair"),X,Y);
            auto* Goal=Get(TEXT("GoalActorRef"),X-160,Y+160);
            auto* Offset=Get(TEXT("GoalChairYawOffset"),X-160,Y+280);
            Link(Goal->FindPinChecked(TEXT("GoalActorRef")),Reuse->FindPinChecked(TEXT("GoalActor")));
            Link(Offset->FindPinChecked(TEXT("GoalChairYawOffset")),Reuse->FindPinChecked(TEXT("ChairYawOffset")));
            Link(Before,Reuse->FindPinChecked(TEXT("execute")));
            auto* Branch=NewObject<UK2Node_IfThenElse>(Graph);Graph->AddNode(Branch,false,false);Branch->CreateNewGuid();Branch->AllocateDefaultPins();Branch->NodePosX=X+400;Branch->NodePosY=Y;
            Link(Reuse->FindPinChecked(TEXT("then")),Branch->FindPinChecked(TEXT("execute")));
            Link(Reuse->FindPinChecked(TEXT("ReturnValue")),Branch->FindPinChecked(TEXT("Condition")));
            Link(Branch->FindPinChecked(TEXT("else")),Input);
            auto* BuiltInSuccess=DuplicateObject<UK2Node_FunctionResult>(Success,Graph);Graph->AddNode(BuiltInSuccess,false,false);BuiltInSuccess->CreateNewGuid();BuiltInSuccess->BreakAllNodeLinks();BuiltInSuccess->NodePosX=X+720;BuiltInSuccess->NodePosY=Y;
            Schema->TrySetDefaultValue(*BuiltInSuccess->FindPinChecked(TEXT("Success")),TEXT("true"));
            Link(Branch->FindPinChecked(TEXT("then")),BuiltInSuccess->FindPinChecked(TEXT("execute")));
            Reuse->NodeComment=TEXT("共有BP_Goal内に椅子があれば、その椅子だけを使用。なければ下段で別Actorを1つ生成する。共有BP資産は変更しない。");Reuse->bCommentBubbleVisible=true;
            // 椅子のないゴールBPを使う場合も、単独椅子だけを180度回す。テレビの向きは触らない。
            auto* ChairTransform=Find(TEXT("K2Node_CallFunction_3"));auto* Rotation=ChairTransform->FindPinChecked(TEXT("Rotation"));check(Rotation->LinkedTo.Num()==1);
            auto* Original=Rotation->LinkedTo[0];Original->BreakLinkTo(Rotation);
            auto* Break=Call(UKismetMathLibrary::StaticClass(),TEXT("BreakRotator"),ChairTransform->NodePosX-640,ChairTransform->NodePosY+300);
            Link(Original,Break->FindPinChecked(TEXT("InRot")));
            auto* Add=Call(UKismetMathLibrary::StaticClass(),TEXT("Add_DoubleDouble"),ChairTransform->NodePosX-400,ChairTransform->NodePosY+300);
            Link(Break->FindPinChecked(TEXT("Yaw")),Add->FindPinChecked(TEXT("A")));
            Link(Offset->FindPinChecked(TEXT("GoalChairYawOffset")),Add->FindPinChecked(TEXT("B")));
            auto* Make=Call(UKismetMathLibrary::StaticClass(),TEXT("MakeRotator"),ChairTransform->NodePosX-160,ChairTransform->NodePosY+300);
            Link(Add->FindPinChecked(TEXT("ReturnValue")),Make->FindPinChecked(TEXT("Yaw")));
            Link(Make->FindPinChecked(TEXT("ReturnValue")),Rotation);
            FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        }
        FCompilerResultsLog Log;FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave,&Log);
        bool Saved=false;
        if (!Log.NumErrors)
        {
            FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
            Saved=UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),Args);
        }
        FFileHelper::SaveStringToFile(FString::Printf(TEXT("errors=%d warnings=%d saved=%d\n"),Log.NumErrors,Log.NumWarnings,Saved),*(FPaths::ProjectSavedDir()/TEXT("GoalChairReuseInstall.txt")));
    }
}
static FAutoConsoleCommand InstallGoalChair(TEXT("GoalChairReuse.Install"),TEXT("Use one goal chair and a separate editable chair yaw offset in the owned generator BP."),FConsoleCommandDelegate::CreateStatic(&CourtyardGoalChairEditor::Install));
#endif
