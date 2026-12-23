// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/ObjectDefinition.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Interfaces/IAssemblyCapability.h"
#include "Misc/ScopeExit.h"
#include "Spawning/ObjectSpawnInternal.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectClientPresentationTest,
	"Project.Resources.Object.Spawn.ClientPresentation",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FProjectClientPresentationTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	}
	if (!TestNotNull(TEXT("Standalone test world"), World)) return false;
	const auto* Source = ProjectObjectSpawn::LoadDefinition(FPrimaryAssetId::FromString(TEXT("ObjectDefinition:Hero")), nullptr);
	if (!TestNotNull(TEXT("Generated view definition"), Source)) return false;
	auto* Class = Source->SpawnClass.LoadSynchronous();
	if (!TestTrue(TEXT("Character spawn class"), Class && Class->IsChildOf(ACharacter::StaticClass()))) return false;
	const TStrongObjectPtr<UObjectDefinition> Def(DuplicateObject<UObjectDefinition>(Source, GetTransientPackage()));
	auto* Head = Def->Meshes.FindByPredicate([](const auto& Mesh){ return Mesh.Role == TEXT("Head"); });
	auto* WorldBody = Def->Meshes.FindByPredicate([](const auto& Mesh){ return Mesh.Role == TEXT("WorldBody"); });
	auto* Assembly = Def->Capabilities.FindByPredicate([](const auto& Cap){ return Cap.Type == TEXT("SkeletalAssembly"); });
	if (!TestTrue(TEXT("Explicit dependencies"), Head && WorldBody && Assembly &&
		!Head->Asset.IsNull() && !WorldBody->AnimClass.IsNull())) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pawn = World->SpawnActor<ACharacter>(Class, FVector(1000, 0, 200), FRotator::ZeroRotator, Params);
	if (!TestNotNull(TEXT("Unassembled pawn"), Pawn)) return false;
	ON_SCOPE_EXIT { Pawn->Destroy(); };
	auto* Driver = Pawn->GetMesh();
	if (!TestTrue(TEXT("Unpopulated driver"), Driver && !Driver->GetSkeletalMeshAsset() && !Driver->GetAnimInstance())) return false;
	const auto Tags = Driver->ComponentTags;
	const auto Transform = Driver->GetRelativeTransform();
	const auto Collision = Driver->GetCollisionProfileName();
	const auto Tick = Driver->VisibilityBasedAnimTickOption;
	const bool bHidden = Driver->bHiddenInGame, bShadow = Driver->CastShadow;
	TInlineComponentArray<UActorComponent*> Before(Pawn);
	auto Apply = [&](FText& Error)
	{
		return ProjectObjectSpawn::ApplyComponents(Pawn, Def.Get(), ProjectObjectSpawn::EComponents::CharacterPresentation, &Error);
	};
	auto Reject = [&](const TCHAR* Case, const TCHAR* Reason)
	{
		FText Error;
		const bool bBuilt = Apply(Error);
		TestFalse(Case, bBuilt);
		TestTrue(FString::Printf(TEXT("%s diagnostic: %s"), Case, *Error.ToString()), Error.ToString().Contains(Reason));
		TInlineComponentArray<UActorComponent*> After(Pawn);
		TestEqual(TEXT("Component count"), After.Num(), Before.Num());
		TestFalse(TEXT("Existing components removed"), Before.ContainsByPredicate([&](auto* Comp){ return !After.Contains(Comp); }));
		TestTrue(TEXT("Driver identity"), Pawn->GetMesh() == Driver);
		TestNull(TEXT("Driver asset"), Driver->GetSkeletalMeshAsset());
		TestNull(TEXT("Driver instance"), Driver->GetAnimInstance());
		TestFalse(TEXT("Driver class"), !!Driver->GetAnimClass());
		TestNull(TEXT("Driver postprocess"), Driver->GetPostProcessInstance());
		TestFalse(TEXT("Driver override"), !!Driver->GetPostProcessAnimBPClassToBeUsed());
		TestTrue(TEXT("Driver tags"), Driver->ComponentTags == Tags);
		TestTrue(TEXT("Driver transform"), Driver->GetRelativeTransform().Equals(Transform));
		TestEqual(TEXT("Driver collision"), Driver->GetCollisionProfileName(), Collision);
		TestTrue(TEXT("Driver tick"), Driver->VisibilityBasedAnimTickOption == Tick);
		TestTrue(TEXT("Driver visibility"), Driver->bHiddenInGame == bHidden && Driver->CastShadow == bShadow);
		return !HasAnyErrors();
	};

	// Resolve a missing export inside a real package so the failure is an absent asset.
	const auto GoodHead = Head->Asset;
	Head->Asset = FSoftObjectPath(GoodHead.ToSoftObjectPath().GetLongPackageName() + TEXT(".MissingHead"));
	if (!Reject(TEXT("Missing head"), TEXT("Head"))) return false;
	Head->Asset = GoodHead;
	const auto GoodAnim = WorldBody->AnimClass;
	WorldBody->AnimClass = FSoftObjectPath(GoodAnim.ToSoftObjectPath().GetLongPackageName() + TEXT(".MissingAnim_C"));
	if (!Reject(TEXT("Missing world animation"), TEXT("WorldBody"))) return false;
	WorldBody->AnimClass = GoodAnim;
	// Starting the actual coordinator in Ready makes its first transition invalid.
	Assembly->Properties.Add(TEXT("AssemblyState"), TEXT("Ready"));
	if (!Reject(TEXT("Failed lifecycle"), TEXT("RequestAssembly"))) return false;
	Assembly->Properties.Remove(TEXT("AssemblyState"));

	FObjectMeshEntry& Empty = Def->Meshes.AddDefaulted_GetRef();
	Empty.Id = Empty.Role = TEXT("RuntimeSlot");
	Empty.Kind = TEXT("SkeletalMesh");
	Empty.Visibility = TEXT("Hidden");
	Empty.Parent = TEXT("WorldBody");
	FText Error;
	if (!TestTrue(TEXT("Clean recovery"), Apply(Error))) return false;
	auto* Coordinator = Pawn->FindComponentByInterface<IAssemblyCapability>();
	TestTrue(TEXT("Ready"), Coordinator && Coordinator->GetCurrentAssemblyState() == EAssemblyState::Ready);
	for (const auto& Entry : Def->Meshes)
	{
		const FName Tag(*FString::Printf(TEXT("AssemblyRole=%s"), *Entry.Role.ToString()));
		TArray<UActorComponent*> Matches = Pawn->GetComponentsByTag(USkeletalMeshComponent::StaticClass(), Tag);
		if (!TestEqual(Entry.Role.ToString(), Matches.Num(), 1)) return false;
		auto* Mesh = CastChecked<USkeletalMeshComponent>(Matches[0]);
		TestTrue(TEXT("Resolved layer or empty runtime slot"), Mesh->GetSkeletalMeshAsset() == Entry.Asset.Get());
		if (!Entry.AnimClass.IsNull()) TestTrue(TEXT("Resolved animation"), Mesh->GetAnimClass() == Entry.AnimClass.Get());
	}
	TestTrue(TEXT("Driver reuse"), Driver->ComponentHasTag(TEXT("AssemblyRole=DriverBody")));
	const int32 RecoveredCount = Pawn->GetComponents().Num();
	TestFalse(TEXT("Reject a second installation"), Apply(Error));
	TestEqual(TEXT("No duplicate components"), Pawn->GetComponents().Num(), RecoveredCount);
	return true;
}
#endif
