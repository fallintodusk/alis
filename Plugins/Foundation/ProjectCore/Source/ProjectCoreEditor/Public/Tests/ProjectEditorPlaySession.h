// License terms: see repository root LICENSE.
#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
class IAutomationLatentCommand;
struct FRequestPlaySessionParams;

namespace ProjectEditorAutomation
{
	/** Start the requested PIE session and wait for match readiness. */
	PROJECTCOREEDITOR_API TSharedRef<IAutomationLatentCommand> StartPIE(
		const FRequestPlaySessionParams& Request, TFunction<void()> OnStartupTick = {});
}
#endif
