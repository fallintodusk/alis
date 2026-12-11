// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionValidator.h"
#include "DefinitionJsonParser.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/DataAsset.h"
#include "Data/ObjectCapabilityPropertyResolver.h"

#include "CapabilityRegistry.h"
#include "CapabilityValidationRegistry.h"
#include "Data/ObjectDefinition.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/DataValidation.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Styling/CoreStyle.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionValidator, Log, All);

bool FDefinitionValidator::ValidateNativeData(const UObject& Asset, FString& OutError)
{
	FDataValidationContext Context;
	if (Asset.IsDataValid(Context) != EDataValidationResult::Invalid && Context.GetNumErrors() == 0)
	{
		return true;
	}
	TArray<FText> Warnings, Errors;
	Context.SplitIssues(Warnings, Errors);
	OutError = Errors.IsEmpty() ? TEXT("Definition failed native asset validation.") : Errors[0].ToString();
	return false;
}

bool FDefinitionValidator::ValidateIdentity(const UObject& Asset, FName ExpectedId, FString& OutError)
{
	const FPrimaryAssetId Primary = Asset.GetPrimaryAssetId();
	if (Asset.GetFName() != ExpectedId || ((Primary.IsValid() || Asset.IsA<UPrimaryDataAsset>())
		&& (!Primary.IsValid() || Primary.PrimaryAssetName != ExpectedId)))
	{
		OutError = FString::Printf(TEXT("Imported identity %s (%s) disagrees with discovered ID %s"),
			*Asset.GetName(), *Primary.ToString(), *ExpectedId.ToString());
		return false;
	}
	return true;
}

UObject* FDefinitionValidator::ImportCandidate(
	const FDefinitionTypeInfo& TypeInfo, const TSharedPtr<FJsonObject>& JsonObject,
	UObject* ExistingAsset, FName ExpectedId, FString& OutError)
{
	const FName ScratchName = MakeUniqueObjectName(nullptr, UPackage::StaticClass(), TEXT("/Temp/DefinitionImport"));
	UPackage* Outer = NewObject<UPackage>(nullptr, ScratchName, RF_Transient);
	UObject* Candidate = NewObject<UObject>(Outer, TypeInfo.DefinitionClass, ExpectedId, RF_Transient);
	// The importer reuses localization keys for unchanged item text. Authored values start at class defaults.
	if (const auto* Previous = Cast<UObjectDefinition>(ExistingAsset))
	{
		if (const auto* Item = Previous->Sections.Find(ObjectSectionIds::Item))
			CastChecked<UObjectDefinition>(Candidate)->Sections.Add(ObjectSectionIds::Item, *Item);
	}
	if (!FDefinitionJsonParser::ParseJsonToAsset(TypeInfo, JsonObject, Candidate, OutError)
		|| !ValidateIdentity(*Candidate, ExpectedId, OutError)) return nullptr;
	return Candidate;
}

TArray<FDefinitionValidationError> FDefinitionValidator::ValidateAsset(
	const FDefinitionTypeInfo& TypeInfo,
	UObject* Asset,
	const FString& AssetId)
{
	TArray<FDefinitionValidationError> Errors;

	if (!Asset)
	{
		FDefinitionValidationError Error;
		Error.AssetId = AssetId;
		Error.Message = TEXT("Asset is null");
		Errors.Add(Error);
		return Errors;
	}

	// Use Unreal's serializer so nested structs and containers contribute their soft references.
	TSet<FSoftObjectPath> References;
	FSoftObjectPathFixupArchive Collect([&References](FSoftObjectPath& Path)
	{
		if (!Path.IsNull()) References.Add(Path);
	});
	Collect.Fixup(Asset);
	if (const auto* Object = Cast<UObjectDefinition>(Asset))
	{
		TArray<FTopLevelAssetPath> CapabilityPaths;
		for (const auto& Entry : Object->Capabilities)
		{
			FString Reason;
			if (!ProjectObjectCapabilityProperties::CollectSoftReferences(Entry, CapabilityPaths, Reason))
				Errors.Add({AssetId, TEXT("Capabilities"), Reason, false});
		}
		for (const auto& Path : CapabilityPaths) References.Add(FSoftObjectPath(Path));
	}
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	for (const FSoftObjectPath& Path : References)
	{
		if (Path.ResolveObject() || (Path.GetSubPathString().IsEmpty() && Registry.GetAssetByObjectPath(Path).IsValid())) continue;
		if (!Path.TryLoad()) Errors.Add({AssetId, TEXT("References"), TEXT("Unresolved asset: ") + Path.ToString(), false});
	}

	// Object-specific validation: capabilities (scope references, mode exclusivity)
	if (const UObjectDefinition* ObjectDef = Cast<UObjectDefinition>(Asset))
	{
		ValidateObjectCapabilities(ObjectDef, AssetId, Errors);
	}

	return Errors;
}

void FDefinitionValidator::ShowValidationNotification(
	const TArray<FDefinitionValidationError>& Errors,
	const FString& TypeName)
{
	if (Errors.Num() == 0)
	{
		return;
	}

	// Count errors vs warnings
	int32 ErrorCount = 0;
	int32 WarningCount = 0;
	for (const FDefinitionValidationError& Error : Errors)
	{
		if (Error.bIsWarning)
		{
			WarningCount++;
		}
		else
		{
			ErrorCount++;
		}
	}

	// Log all errors to output log
	for (const FDefinitionValidationError& Error : Errors)
	{
		if (Error.bIsWarning)
		{
			UE_LOG(LogDefinitionValidator, Warning, TEXT("[%s] %s.%s: %s"),
				*TypeName, *Error.AssetId, *Error.PropertyPath, *Error.Message);
		}
		else
		{
			UE_LOG(LogDefinitionValidator, Error, TEXT("[%s] %s.%s: %s"),
				*TypeName, *Error.AssetId, *Error.PropertyPath, *Error.Message);
		}
	}

	if (IsRunningCommandlet()) return;

	// Build details string for notification (first few errors with messages)
	FString Details;
	const int32 MaxDetailsToShow = 5;
	int32 ShownCount = 0;
	for (const FDefinitionValidationError& Error : Errors)
	{
		if (ShownCount >= MaxDetailsToShow)
		{
			break;
		}
		if (!Details.IsEmpty())
		{
			Details += TEXT("\n");
		}
		Details += FString::Printf(TEXT("%s.%s: %s"),
			*Error.AssetId, *Error.PropertyPath, *Error.Message);
		ShownCount++;
	}
	if (Errors.Num() > MaxDetailsToShow)
	{
		Details += FString::Printf(TEXT("\n(+%d more - see Output Log)"), Errors.Num() - MaxDetailsToShow);
	}

	// Show ERROR notification (red popup with Dismiss button)
	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("DefinitionValidator", "ValidationNotification", "ERROR: [{0}] {1} errors, {2} warnings\n{3}"),
		FText::FromString(TypeName),
		FText::AsNumber(ErrorCount),
		FText::AsNumber(WarningCount),
		FText::FromString(Details)
	));
	Info.bFireAndForget = false;
	Info.bUseSuccessFailIcons = true;
	Info.ExpireDuration = 60.0f;
	Info.FadeOutDuration = 0.5f;
	Info.Image = FCoreStyle::Get().GetBrush(TEXT("Icons.Error"));

	// Dismiss button - 4th param sets completion state which triggers dismiss
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		NSLOCTEXT("DefinitionValidator", "DismissButton", "Dismiss"),
		NSLOCTEXT("DefinitionValidator", "DismissTooltip", "Dismiss this notification"),
		FSimpleDelegate(),
		SNotificationItem::CS_None
	));

	TSharedPtr<SNotificationItem> Notification = FSlateNotificationManager::Get().AddNotification(Info);
	if (Notification.IsValid())
	{
		Notification->SetCompletionState(SNotificationItem::CS_Fail);
	}
}

bool FDefinitionValidator::ValidateAndNotify(
	const FDefinitionTypeInfo& TypeInfo,
	UObject* Asset,
	const FString& AssetId,
	const FString& TypeName, FString& OutError)
{
	if (!Asset || !ValidateIdentity(*Asset, FName(*AssetId), OutError) || !ValidateNativeData(*Asset, OutError))
	{
		if (!Asset) OutError = TEXT("Unreadable definition: ") + AssetId;
		return false;
	}
	TArray<FDefinitionValidationError> Errors = ValidateAsset(TypeInfo, Asset, AssetId);

	if (Errors.Num() > 0)
	{
		ShowValidationNotification(Errors, TypeName);
	}

	// Return true if no errors (warnings are OK)
	for (const FDefinitionValidationError& Error : Errors)
	{
		if (!Error.bIsWarning)
		{
			OutError = AssetId + TEXT(".") + Error.PropertyPath + TEXT(": ") + Error.Message;
			return false;
		}
	}
	return true;
}

// Object Capability Validation
// -------------------------------------------------------------------------

void FDefinitionValidator::ValidateObjectCapabilities(
	const UObjectDefinition* ObjectDef,
	const FString& AssetId,
	TArray<FDefinitionValidationError>& OutErrors)
{
	if (!ObjectDef)
	{
		return;
	}

	// Collect valid mesh IDs from definition
	TSet<FName> ValidMeshIds;
	for (const FObjectMeshEntry& Mesh : ObjectDef->Meshes)
	{
		ValidMeshIds.Add(Mesh.Id);
	}
	// "actor" is always valid (per-actor scope)
	ValidMeshIds.Add(NAME_CapabilityScope_Actor);

	// Validate each capability entry
	for (int32 CapIndex = 0; CapIndex < ObjectDef->Capabilities.Num(); ++CapIndex)
	{
		const FObjectCapabilityEntry& Cap = ObjectDef->Capabilities[CapIndex];

		FString CapabilityError;
		if (!ProjectObjectCapabilityProperties::ValidateEntry(Cap, CapabilityError))
		{
			AddCapabilityError(
				OutErrors,
				AssetId,
				CapIndex,
				Cap.Type.ToString(),
				TEXT("Properties"),
				CapabilityError,
				/*bIsWarning=*/false);
		}

		// Validate scope is not empty
		if (Cap.Scope.Num() == 0)
		{
			AddCapabilityError(OutErrors, AssetId, CapIndex, Cap.Type.ToString(),
				TEXT("Scope"), TEXT("Capability scope cannot be empty"), /*bIsWarning=*/false);
			continue;
		}

		// Validate scope mesh IDs exist
		TSet<FName> SeenScopes;
		for (const FName& ScopeId : Cap.Scope)
		{
			if (!ValidMeshIds.Contains(ScopeId))
			{
				AddCapabilityError(OutErrors, AssetId, CapIndex, Cap.Type.ToString(),
					TEXT("Scope"),
					FString::Printf(TEXT("Scope '%s' not found in meshes array"), *ScopeId.ToString()),
					/*bIsWarning=*/false);
			}

			if (SeenScopes.Contains(ScopeId))
			{
				AddCapabilityError(OutErrors, AssetId, CapIndex, Cap.Type.ToString(),
					TEXT("Scope"),
					FString::Printf(TEXT("Duplicate scope entry '%s' - component will be created twice"), *ScopeId.ToString()),
					/*bIsWarning=*/true);
			}
			SeenScopes.Add(ScopeId);
		}

		// Capability-specific validation via registry. See: CapabilityValidationRegistry.h
		if (const FCapabilityValidateFunc* ValidateFunc = FCapabilityValidationRegistry::GetValidationFunc(Cap.Type))
		{
			TArray<FCapabilityValidationResult> Results = (*ValidateFunc)(Cap.Properties);
			for (const FCapabilityValidationResult& R : Results)
			{
				AddCapabilityError(OutErrors, AssetId, CapIndex, Cap.Type.ToString(),
					R.PropertyPath, R.Message, R.bIsWarning);
			}
		}
	}
}

void FDefinitionValidator::AddCapabilityError(
	TArray<FDefinitionValidationError>& OutErrors,
	const FString& AssetId,
	int32 CapIndex,
	const FString& CapabilityType,
	const FString& PropertyPath,
	const FString& Message,
	bool bIsWarning)
{
	FDefinitionValidationError Error;
	Error.AssetId = AssetId;
	Error.PropertyPath = PropertyPath.IsEmpty()
		? FString::Printf(TEXT("Capabilities[%d](%s)"), CapIndex, *CapabilityType)
		: FString::Printf(TEXT("Capabilities[%d](%s).%s"), CapIndex, *CapabilityType, *PropertyPath);
	Error.Message = Message;
	Error.bIsWarning = bIsWarning;
	OutErrors.Add(Error);
}
