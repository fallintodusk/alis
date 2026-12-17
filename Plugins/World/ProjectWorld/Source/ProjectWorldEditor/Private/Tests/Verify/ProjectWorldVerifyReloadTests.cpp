// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectWorldVerify.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "WorldPartition/WorldPartition.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectWorldVerifyReloadTest,
	"Project.World.Realization.Verify.Reload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectWorldVerifyReloadTest::RunTest(const FString& Parameters)
{
	FProjectWorldVerifyWorld Fixture(TEXT("Reload"));
	FString Error;
	if (!Fixture.IsReady(Error))
	{
		AddError(Error);
		return false;
	}

	AStaticMeshActor* Actor = Fixture.GetWorld()->SpawnActor<AStaticMeshActor>();
	if (!TestNotNull(TEXT("Created actor"), Actor) ||
		!TestNotNull(TEXT("Actor has an external package"), Actor->GetExternalPackage()))
	{
		return false;
	}
	const FGuid Guid = Actor->GetActorGuid();
	const FString Package = Actor->GetExternalPackage()->GetName();
	const FString Filename = FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension());
	const TWeakObjectPtr<AActor> Original(Actor);
	if (!Fixture.SaveOwned(Error) || !Fixture.Reload(Error))
	{
		AddError(Error);
		return false;
	}
	TestFalse(TEXT("Reload released the original actor"), Original.IsValid());
	auto FoundActor = [&]()
	{
		for (TActorIterator<AStaticMeshActor> It(Fixture.GetWorld()); It; ++It)
		{
			if (It->GetActorGuid() == Guid)
			{
				return true;
			}
		}
		return false;
	};
	if (!TestTrue(TEXT("Reload found the saved actor"), FoundActor()))
	{
		return false;
	}

	const FString PinnedName = Fixture.GetRoot() + TEXT("Pinned");
	TStrongObjectPtr<UPackage> Pinned(CreatePackage(*PinnedName));
	if (!TestFalse(TEXT("Memory retention prevents claiming a disk reload"), Fixture.Reload(Error)))
	{
		return false;
	}
	TestTrue(TEXT("Refusal identifies the retained package"), Error.Contains(PinnedName));
	Pinned.Reset();
	if (!TestTrue(TEXT("The released actor file can be removed"),
		Package.StartsWith(TEXT("/ProjectWorldVerify/")) && IFileManager::Get().Delete(*Filename, true)))
	{
		return false;
	}
	if (!Fixture.Reload(Error))
	{
		AddError(Error);
		return false;
	}
	TestFalse(TEXT("A removed actor stays absent"), FoundActor());
	TestNull(TEXT("The deleted actor has no remaining descriptor"),
		Fixture.GetWorld()->GetWorldPartition()->GetActorDescInstance(Guid));
	return true;
}

REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(FProjectWorldVerifyReloadTest,
	"Project.World.Realization.Verify.Reload", "[Fast][Integration][World]")

#endif
