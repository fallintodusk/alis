#include "Modules/ModuleManager.h"
#include "Engine/World.h"
#include "ProjectServiceLocator.h"
#include "ProjectWorldCellSubsystem.h"
#include "Presentation/ProjectWorldPresentationGate.h"
#include "Presentation/ProjectWorldFixedViewGate.h"
#include "Presentation/ProjectWorldProductPerformanceGate.h"
#include "Presentation/ProjectWorldProductRouteGate.h"
#include "Presentation/ProjectWorldShippingWaterProofGate.h"
#include "Presentation/ProjectWorldGroundedNightProof.h"

namespace
{
    class FProjectWorldCellFeed final : public IProjectWorldCellFeed
    {
        bool ReadIfChanged(const UWorld& World, int64 PreviousRevision,
            FProjectWorldCellSnapshot& OutSnapshot) const override
        {
            const UProjectWorldCellSubsystem* Cells = World.GetSubsystem<UProjectWorldCellSubsystem>();
            return Cells && Cells->ReadIfChanged(PreviousRevision, OutSnapshot);
        }
    };
}

class FProjectWorldModule : public IModuleInterface
{
	virtual void StartupModule() override
	{
		CellFeed = MakeShared<FProjectWorldCellFeed>();
		FProjectServiceLocator::Register<IProjectWorldCellFeed>(CellFeed);
		PresentationGate = MakeUnique<FProjectWorldPresentationGate>();
		PresentationGate->StartIfRequested();
		FixedViewGate = MakeUnique<FProjectWorldFixedViewGate>();
		FixedViewGate->StartIfRequested();
		ProductPerformanceGate = MakeUnique<FProjectWorldProductPerformanceGate>();
		ProductPerformanceGate->StartIfRequested();
		ProductRouteGate = MakeUnique<FProjectWorldProductRouteGate>();
		ProductRouteGate->StartIfRequested();
		ShippingWaterProofGate = MakeUnique<FProjectWorldShippingWaterProofGate>();
		ShippingWaterProofGate->StartIfRequested();
#if UE_BUILD_DEVELOPMENT
		GroundedNightProof = StartProjectWorldGroundedNightProof();
#endif
	}

	virtual void ShutdownModule() override
	{
		if (FProjectServiceLocator::Resolve<IProjectWorldCellFeed>() == CellFeed)
		{
			FProjectServiceLocator::Unregister<IProjectWorldCellFeed>();
		}
		CellFeed.Reset();
#if UE_BUILD_DEVELOPMENT
		FTSTicker::GetCoreTicker().RemoveTicker(GroundedNightProof);
#endif
		PresentationGate.Reset();
		FixedViewGate.Reset();
		ProductPerformanceGate.Reset();
		ProductRouteGate.Reset();
		ShippingWaterProofGate.Reset();
	}

private:
	TSharedPtr<IProjectWorldCellFeed> CellFeed;
#if UE_BUILD_DEVELOPMENT
	FTSTicker::FDelegateHandle GroundedNightProof;
#endif
	TUniquePtr<FProjectWorldPresentationGate> PresentationGate;
	TUniquePtr<FProjectWorldFixedViewGate> FixedViewGate;
	TUniquePtr<FProjectWorldProductPerformanceGate> ProductPerformanceGate;
	TUniquePtr<FProjectWorldProductRouteGate> ProductRouteGate;
	TUniquePtr<FProjectWorldShippingWaterProofGate> ShippingWaterProofGate;
};

IMPLEMENT_MODULE(FProjectWorldModule, ProjectWorld)
