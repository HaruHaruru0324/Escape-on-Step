#pragma once

#if WITH_EDITOR
#include "CoreMinimal.h"
class UBlueprint;

namespace CourtyardCompactGraph
{
    /** 実行線・値・関数定義を変えず、ノード座標とコメント枠だけを整理して保存する。 */
    bool CompactBlueprint(UBlueprint* Blueprint, const FString& ReportPath, bool ArrangeExecutionFlow = false);
}
#endif
