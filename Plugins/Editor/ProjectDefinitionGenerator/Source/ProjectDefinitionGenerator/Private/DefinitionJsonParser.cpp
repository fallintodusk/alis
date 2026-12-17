// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "DefinitionJsonParser.h"
#include "Data/ObjectBuildingSection.h"
#include "DefinitionFieldMappings.h"
#include "Data/ObjectDefinition.h"
#include "Data/LootProfileDefinition.h"
#include "Audio/AudioPresetDefinition.h"

#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "GameplayTagContainer.h"
#include "JsonObjectConverter.h"
#include "Misc/Paths.h"
#include "StructUtils/InstancedStruct.h"
#include "GameFramework/Actor.h"
#include "UObject/PrimaryAssetId.h"

DEFINE_LOG_CATEGORY_STATIC(LogDefinitionJsonParser, Log, All);

// Custom import callback for FJsonObjectConverter
// Handles: FVector/FRotator string parsing, TSoftObjectPtr/TSoftClassPtr path normalization
namespace
{
	void AssignItemTextKey(const FJsonObject& Item, const TCHAR* JsonField, FName ObjectId, const TCHAR* TextField, FText& Imported)
	{
		FString Value;
		if (Item.TryGetStringField(JsonField, Value) && !Value.IsEmpty() && !FTextStringHelper::IsComplexText(*Value))
		{
			Imported = FText::ChangeKey(TEXT("ProjectObject.Item"), ObjectId.ToString() + TEXT(".") + TextField, Imported);
		}
	}

	bool ParseGameplayTagContainerField(
		const TSharedPtr<FJsonObject>& JsonObject,
		const TCHAR* FieldName,
		FGameplayTagContainer& OutTags,
		const FString& AssetName)
	{
		OutTags.Reset();

		FString TagsString;
		const TArray<TSharedPtr<FJsonValue>>* TagsArray = nullptr;
		const FString FieldNameString(FieldName);

		if (JsonObject->TryGetStringField(FieldName, TagsString) && !TagsString.IsEmpty())
		{
			TArray<FString> TagStrings;
			TagsString.ParseIntoArray(TagStrings, TEXT(","));
			for (const FString& TagStr : TagStrings)
			{
				const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*TagStr.TrimStartAndEnd()), false);
				if (Tag.IsValid())
				{
					OutTags.AddTag(Tag);
				}
				else
				{
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("[%s] Invalid tag in %s: %s"),
						*AssetName, *FieldNameString, *TagStr);
				}
			}
			return true;
		}

		if (JsonObject->TryGetArrayField(FieldName, TagsArray) && TagsArray)
		{
			for (const TSharedPtr<FJsonValue>& TagValue : *TagsArray)
			{
				const FString TagString = TagValue.IsValid() ? TagValue->AsString() : FString();
				const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*TagString), false);
				if (Tag.IsValid())
				{
					OutTags.AddTag(Tag);
				}
				else
				{
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("[%s] Invalid tag in %s: %s"),
						*AssetName, *FieldNameString, *TagString);
				}
			}
			return true;
		}

		return false;
	}

	void ParseStorageSeedEntries(
		const TSharedPtr<FJsonObject>& StorageObj,
		TArray<FStorageSeedEntry>& OutEntries,
		const FString& AssetName)
	{
		OutEntries.Reset();

		const TArray<TSharedPtr<FJsonValue>>* EntriesArray = nullptr;
		if (!StorageObj->TryGetArrayField(TEXT("seedEntries"), EntriesArray) || !EntriesArray)
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& EntryValue : *EntriesArray)
		{
			const TSharedPtr<FJsonObject>* EntryObj = nullptr;
			if (!EntryValue->TryGetObject(EntryObj) || !EntryObj || !EntryObj->IsValid())
			{
				continue;
			}

			FStorageSeedEntry Entry;
			FString ObjectIdString;
			if ((*EntryObj)->TryGetStringField(TEXT("objectId"), ObjectIdString))
			{
				Entry.ObjectId = FPrimaryAssetId::FromString(ObjectIdString);
			}

			if ((*EntryObj)->HasField(TEXT("quantity")))
			{
				Entry.Quantity = (*EntryObj)->GetIntegerField(TEXT("quantity"));
			}

			if (Entry.Quantity < 1)
			{
				Entry.Quantity = 1;
			}

			if (Entry.IsValid())
			{
				OutEntries.Add(Entry);
			}
			else
			{
				UE_LOG(LogDefinitionJsonParser, Warning,
					TEXT("[%s] Invalid storage seed entry: objectId='%s'"),
					*AssetName, *ObjectIdString);
			}
		}
	}

	bool TryNormalizeSpawnClassPath(const FString& RawPath, FString& OutNormalizedPath, FString& OutReason)
	{
		OutNormalizedPath.Reset();
		OutReason.Reset();

		if (RawPath.IsEmpty())
		{
			OutReason = TEXT("Path is empty");
			return false;
		}

		// Native class path contract: /Script/Module.ClassName
		if (RawPath.StartsWith(TEXT("/Script/")))
		{
			const int32 DotIndex = RawPath.Find(TEXT("."));
			if (DotIndex == INDEX_NONE || DotIndex <= 8 || DotIndex >= RawPath.Len() - 1)
			{
				OutReason = TEXT("Native class path must match /Script/Module.ClassName");
				return false;
			}

			OutNormalizedPath = RawPath;
			return true;
		}

		// Blueprint asset path contract: /Mount/Path/BP_Name
		// Also accept explicit BP class object path: /Mount/Path/BP_Name.BP_Name_C.
		if (!RawPath.StartsWith(TEXT("/")))
		{
			OutReason = TEXT("Path must start with '/'");
			return false;
		}

		int32 LastSlash = INDEX_NONE;
		int32 LastDot = INDEX_NONE;
		RawPath.FindLastChar(TEXT('/'), LastSlash);
		RawPath.FindLastChar(TEXT('.'), LastDot);

		if (LastSlash == INDEX_NONE || LastSlash >= RawPath.Len() - 1)
		{
			OutReason = TEXT("Invalid path format");
			return false;
		}

		// No object suffix -> treat as blueprint asset path and normalize to _C class object.
		if (LastDot == INDEX_NONE || LastDot < LastSlash)
		{
			OutNormalizedPath = FDefinitionJsonParser::NormalizeClassPath(RawPath);
			return true;
		}

		// Explicit object path must already be a class object (_C).
		const FString ObjectName = RawPath.Mid(LastDot + 1);
		if (!ObjectName.EndsWith(TEXT("_C")))
		{
			OutReason = TEXT("Blueprint object path must end with _C, or use asset path form");
			return false;
		}

		OutNormalizedPath = RawPath;
		return true;
	}

	bool CustomJsonImportCallback(const TSharedPtr<FJsonValue>& JsonValue, FProperty* Property, void* OutValue)
	{
		if (!JsonValue.IsValid() || !Property)
		{
			return false;
		}

		// -------------------------------------------------------------------------
		// FPrimaryAssetId from JSON string
		// -------------------------------------------------------------------------
		if (FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->Struct == TBaseStructure<FPrimaryAssetId>::Get() && JsonValue->Type == EJson::String)
			{
				*reinterpret_cast<FPrimaryAssetId*>(OutValue) = FPrimaryAssetId::FromString(JsonValue->AsString());
				return true;
			}
		}

		// -------------------------------------------------------------------------
		// Universal: TMap<FGameplayTag, float/double> from JSON object
		// "magnitudes": { "SetByCaller.Hydration": -30.0, ... }
		// -------------------------------------------------------------------------
		if (FMapProperty* MapProp = CastField<FMapProperty>(Property))
		{
			const FStructProperty* KeyStructProp = CastField<FStructProperty>(MapProp->KeyProp);
			const FFloatProperty* ValFloatProp = CastField<FFloatProperty>(MapProp->ValueProp);
			const FDoubleProperty* ValDoubleProp = CastField<FDoubleProperty>(MapProp->ValueProp);

			const bool bKeyIsGameplayTag = KeyStructProp && (KeyStructProp->Struct == FGameplayTag::StaticStruct());
			const bool bValIsNumber = (ValFloatProp != nullptr) || (ValDoubleProp != nullptr);

			if (bKeyIsGameplayTag && bValIsNumber && JsonValue->Type == EJson::Object)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (!JsonValue->TryGetObject(Obj) || !Obj || !Obj->IsValid())
				{
					return false;
				}

				FScriptMapHelper MapHelper(MapProp, OutValue);
				MapHelper.EmptyValues();

				for (const auto& Pair : (*Obj)->Values)
				{
					const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Pair.Key), false);
					if (!Tag.IsValid())
					{
						UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Invalid GameplayTag map key: %s"), *Pair.Key);
						continue;
					}

					double Num = 0.0;
					if (Pair.Value.IsValid())
					{
						if (Pair.Value->Type == EJson::Number)
						{
							Num = Pair.Value->AsNumber();
						}
						else if (Pair.Value->Type == EJson::String)
						{
							Num = FCString::Atod(*Pair.Value->AsString());
						}
						else
						{
							UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Non-numeric value for tag '%s'"), *Pair.Key);
							continue;
						}
					}

					const int32 NewIndex = MapHelper.AddDefaultValue_Invalid_NeedsRehash();
					*reinterpret_cast<FGameplayTag*>(MapHelper.GetKeyPtr(NewIndex)) = Tag;

					if (ValFloatProp)
					{
						*reinterpret_cast<float*>(MapHelper.GetValuePtr(NewIndex)) = static_cast<float>(Num);
					}
					else
					{
						*reinterpret_cast<double*>(MapHelper.GetValuePtr(NewIndex)) = Num;
					}
				}

				MapHelper.Rehash();
				return true;
			}
		}

		// Handle FGameplayTag from string "Tag.Name"
		if (FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			if (StructProp->Struct == FGameplayTag::StaticStruct() && JsonValue->Type == EJson::String)
			{
				const FString TagStr = JsonValue->AsString();
				if (!TagStr.IsEmpty())
				{
					const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*TagStr), false);
					if (Tag.IsValid())
					{
						*static_cast<FGameplayTag*>(OutValue) = Tag;
						return true;
					}
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Invalid GameplayTag: %s"), *TagStr);
				}
				return false;
			}

			// Handle FVector from string "(X=val Y=val Z=val)"
			if (StructProp->Struct == TBaseStructure<FVector>::Get() && JsonValue->Type == EJson::String)
			{
				FString StrValue = JsonValue->AsString();
				if (!StrValue.IsEmpty())
				{
					FVector* VecPtr = static_cast<FVector*>(OutValue);
					if (VecPtr->InitFromString(StrValue))
					{
						return true;
					}
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Failed to parse FVector from: %s"), *StrValue);
				}
				return false;
			}

			// Handle FRotator from string "(P=val Y=val R=val)"
			if (StructProp->Struct == TBaseStructure<FRotator>::Get() && JsonValue->Type == EJson::String)
			{
				FString StrValue = JsonValue->AsString();
				if (!StrValue.IsEmpty())
				{
					FRotator* RotPtr = static_cast<FRotator*>(OutValue);
					if (RotPtr->InitFromString(StrValue))
					{
						return true;
					}
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Failed to parse FRotator from: %s"), *StrValue);
				}
				return false;
			}

			// Handle FIntPoint from string "X,Y" (e.g., "1,2" for grid size)
			if (StructProp->Struct == TBaseStructure<FIntPoint>::Get() && JsonValue->Type == EJson::String)
			{
				FString StrValue = JsonValue->AsString();
				if (!StrValue.IsEmpty())
				{
					TArray<FString> Parts;
					StrValue.ParseIntoArray(Parts, TEXT(","));
					if (Parts.Num() == 2)
					{
						FIntPoint* PointPtr = static_cast<FIntPoint*>(OutValue);
						PointPtr->X = FCString::Atoi(*Parts[0].TrimStartAndEnd());
						PointPtr->Y = FCString::Atoi(*Parts[1].TrimStartAndEnd());
						return true;
					}
					UE_LOG(LogDefinitionJsonParser, Warning, TEXT("Failed to parse FIntPoint from: %s (expected X,Y format)"), *StrValue);
				}
				return false;
			}
		}

		// Handle TSoftObjectPtr - normalize asset path (add .AssetName suffix)
		if (FSoftObjectProperty* SoftObjProp = CastField<FSoftObjectProperty>(Property))
		{
			FString Path = JsonValue->AsString();
			if (!Path.IsEmpty())
			{
				Path = FDefinitionJsonParser::NormalizeAssetPath(Path);
				FSoftObjectPtr SoftPtr{FSoftObjectPath{Path}};
				SoftObjProp->SetPropertyValue(OutValue, SoftPtr);
				return true;
			}
			return false;
		}

		// Handle TSoftClassPtr - normalize class path (add .AssetName_C suffix)
		if (FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
		{
			FString Path = JsonValue->AsString();
			if (!Path.IsEmpty())
			{
				Path = FDefinitionJsonParser::NormalizeClassPath(Path);
				FSoftObjectPtr SoftPtr{FSoftObjectPath{Path}};
				SoftClassProp->SetPropertyValue(OutValue, SoftPtr);
				return true;
			}
			return false;
		}

		return false; // Fall back to default converter
	}
}

bool FDefinitionJsonParser::ParseJsonToAsset(
	const FDefinitionTypeInfo& TypeInfo,
	const TSharedPtr<FJsonObject>& JsonObject,
	UObject* Asset,
	FString& OutError)
{
	if (!Asset)
	{
		OutError = TEXT("Null asset");
		return false;
	}

	// -------------------------------------------------------------------------
	// AUTO-PARSE MODE (for non-ObjectDefinition types)
	// -------------------------------------------------------------------------
	// ObjectDefinition: handled entirely in post-parse block below
	// Other types: auto-parse using FJsonObjectConverter
	// -------------------------------------------------------------------------

	const auto Callback = FJsonObjectConverter::CustomImportCallback::CreateStatic(&CustomJsonImportCallback);
	const bool bIsObjectDefinition = TypeInfo.DefinitionClass->IsChildOf(UObjectDefinition::StaticClass());

	if (!bIsObjectDefinition)
	{
		if (!FJsonObjectConverter::JsonObjectToUStruct(
			JsonObject.ToSharedRef(),
			TypeInfo.DefinitionClass,
			Asset,
			0, 0, false, nullptr, &Callback))
		{
			OutError = TEXT("Auto-parse failed: JsonObjectToUStruct returned false");
			return false;
		}

		UE_LOG(LogDefinitionJsonParser, Verbose, TEXT("Auto-parsed %s using JsonObjectToUStruct"), *Asset->GetName());

		// Post-parse: set bIsSet flag on nested structs when their JSON block was present
		if (UAudioPresetDefinition* AudioDef = Cast<UAudioPresetDefinition>(Asset))
		{
			if (JsonObject->HasField(TEXT("Attenuation")) || JsonObject->HasField(TEXT("attenuation")))
			{
				AudioDef->Attenuation.bIsSet = true;
			}
		}
	}

	// -------------------------------------------------------------------------
	// OBJECTDEFINITION POST-PARSE
	// -------------------------------------------------------------------------
	// ObjectDefinition requires explicit parsing for:
	// - ObjectId: JSON "id" -> ObjectId property (name mismatch)
	// - Meshes: complex array with transform strings, materials
	// - Capabilities: TArray<FName>, TMap<FName,FString>, derived bUsePhysicsMode
	// - Sections: TMap<FName, FInstancedStruct> requires explicit struct init
	// -------------------------------------------------------------------------
	if (UObjectDefinition* ObjDef = Cast<UObjectDefinition>(Asset))
	{
		// Reset optional spawn settings to avoid stale values after regeneration.
		ObjDef->SpawnClass.Reset();
		ObjDef->AttachToComponentTag = NAME_None;
		ObjDef->ActorTags.Reset();

		// ---------------------------------------------------------------------
		// 1. OBJECTID (required)
		// ---------------------------------------------------------------------
		if (JsonObject->HasField(TEXT("id")))
		{
			ObjDef->ObjectId = FName(*JsonObject->GetStringField(TEXT("id")));
		}
		else
		{
			UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Missing required field 'id'"), *Asset->GetName());
			OutError = TEXT("Missing required field: id");
			return false;
		}

		// ---------------------------------------------------------------------
		// 1.1 OPTIONAL SPAWN SETTINGS
		// ---------------------------------------------------------------------
		// spawnClass: optional class path override for spawned actor type
		if (JsonObject->HasField(TEXT("spawnClass")))
		{
			const FString RawSpawnClass = JsonObject->GetStringField(TEXT("spawnClass"));
			if (!RawSpawnClass.IsEmpty())
			{
				FString NormalizedClassPath;
				FString NormalizeError;
				if (TryNormalizeSpawnClassPath(RawSpawnClass, NormalizedClassPath, NormalizeError))
				{
					ObjDef->SpawnClass = TSoftClassPtr<AActor>(FSoftObjectPath(NormalizedClassPath));
				}
				else
				{
					UE_LOG(LogDefinitionJsonParser, Error,
						TEXT("[%s] Invalid spawnClass '%s': %s. Field ignored, fallback spawn class will be used."),
						*Asset->GetName(),
						*RawSpawnClass,
						*NormalizeError);
				}
			}
		}

		// attachToComponentTag: optional mesh attachment override tag
		if (JsonObject->HasField(TEXT("attachToComponentTag")))
		{
			const FString AttachTag = JsonObject->GetStringField(TEXT("attachToComponentTag"));
			ObjDef->AttachToComponentTag = FName(*AttachTag);
		}

		// actorTags: optional actor tags applied to spawned actor
		const TArray<TSharedPtr<FJsonValue>>* ActorTagsArray = nullptr;
		if (JsonObject->TryGetArrayField(TEXT("actorTags"), ActorTagsArray) && ActorTagsArray)
		{
			for (const TSharedPtr<FJsonValue>& TagValue : *ActorTagsArray)
			{
				if (!TagValue.IsValid() || TagValue->Type != EJson::String)
				{
					continue;
				}

				const FString TagStr = TagValue->AsString().TrimStartAndEnd();
				if (!TagStr.IsEmpty())
				{
					const FName TagName(*TagStr);
					if (!ObjDef->ActorTags.Contains(TagName))
					{
						ObjDef->ActorTags.Add(TagName);
					}
				}
			}
		}

		// ---------------------------------------------------------------------
		// 2. MESHES (optional -- trigger-only objects may have no meshes)
		// ---------------------------------------------------------------------
		const TArray<TSharedPtr<FJsonValue>>* MeshesArray = nullptr;
		if (JsonObject->TryGetArrayField(TEXT("meshes"), MeshesArray) && MeshesArray && MeshesArray->Num() > 0)
		{
			ObjDef->Meshes.Empty();
			int32 MeshIndex = 0;
			for (const TSharedPtr<FJsonValue>& Element : *MeshesArray)
			{
				const TSharedPtr<FJsonObject>* MeshObj;
				if (Element->TryGetObject(MeshObj))
				{
					if (!(*MeshObj)->HasField(TEXT("id")) || !(*MeshObj)->HasField(TEXT("asset")))
					{
						UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Mesh[%d]: missing required 'id' or 'asset'"),
							*Asset->GetName(), MeshIndex);
						MeshIndex++;
						continue;
					}

					FObjectMeshEntry Entry;
					FJsonObjectConverter::JsonObjectToUStruct(
						MeshObj->ToSharedRef(), FObjectMeshEntry::StaticStruct(), &Entry, 0, 0, false, nullptr, &Callback);

					// Internal flag: physics was specified in JSON
					if ((*MeshObj)->HasField(TEXT("physics")))
					{
						Entry.Physics.bIsSet = true;
					}

					// Normalize material paths
					for (TSoftObjectPtr<UMaterialInterface>& MatPtr : Entry.Materials)
					{
						if (!MatPtr.IsNull())
						{
							FString Path = MatPtr.ToString();
							MatPtr = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(NormalizeAssetPath(Path)));
						}
					}

					ObjDef->Meshes.Add(Entry);
				}
				MeshIndex++;
			}
		}
		else
		{
			// No meshes -- valid for trigger-only objects (hazard zones, etc.)
			UE_LOG(LogDefinitionJsonParser, Verbose, TEXT("[%s] No meshes defined (trigger-only object)"), *Asset->GetName());
		}

		// ---------------------------------------------------------------------
		// 2b. TRIGGERS (optional -- shape components for overlap detection)
		// ---------------------------------------------------------------------
		const TArray<TSharedPtr<FJsonValue>>* TriggersArray = nullptr;
		if (JsonObject->TryGetArrayField(TEXT("triggers"), TriggersArray) && TriggersArray && TriggersArray->Num() > 0)
		{
			ObjDef->Triggers.Empty();
			for (const TSharedPtr<FJsonValue>& Element : *TriggersArray)
			{
				const TSharedPtr<FJsonObject>* TriggerObj;
				if (Element->TryGetObject(TriggerObj))
				{
					FObjectTriggerEntry Entry;
					FJsonObjectConverter::JsonObjectToUStruct(
						TriggerObj->ToSharedRef(), FObjectTriggerEntry::StaticStruct(), &Entry, 0, 0, false, nullptr, &Callback);

					// Parse post-process block if present
					if ((*TriggerObj)->HasField(TEXT("postProcess")))
					{
						Entry.PostProcess.bIsSet = true;

						const TSharedPtr<FJsonObject>* PPObj = nullptr;
						if ((*TriggerObj)->TryGetObjectField(TEXT("postProcess"), PPObj) && PPObj)
						{
							// Capture raw 'settings' sub-object for FPostProcessSettings auto-parse at spawn
							const TSharedPtr<FJsonObject>* SettingsObj = nullptr;
							if ((*PPObj)->TryGetObjectField(TEXT("settings"), SettingsObj) && SettingsObj)
							{
								Entry.PostProcess.SettingsJson = *SettingsObj;
							}
						}
					}

					ObjDef->Triggers.Add(Entry);
				}
			}

			UE_LOG(LogDefinitionJsonParser, Verbose, TEXT("[%s] Parsed %d triggers"),
				*Asset->GetName(), ObjDef->Triggers.Num());
		}

		// ---------------------------------------------------------------------
		// 3. CAPABILITIES (optional)
		// ---------------------------------------------------------------------
		const TArray<TSharedPtr<FJsonValue>>* CapsArray = nullptr;
		if (JsonObject->TryGetArrayField(TEXT("capabilities"), CapsArray) && CapsArray)
		{
			ObjDef->Capabilities.Empty();
			int32 CapIndex = 0;
			for (const TSharedPtr<FJsonValue>& Element : *CapsArray)
			{
				const TSharedPtr<FJsonObject>* CapObj;
				if (Element->TryGetObject(CapObj))
				{
					if (!(*CapObj)->HasField(TEXT("type")) || !(*CapObj)->HasField(TEXT("scope")))
					{
						UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Capability[%d]: missing required 'type' or 'scope'"),
							*Asset->GetName(), CapIndex);
						CapIndex++;
						continue;
					}

					FObjectCapabilityEntry Entry;
					Entry.Type = FName(*(*CapObj)->GetStringField(TEXT("type")));

					// Scope: TArray<FName> from JSON array
					const TArray<TSharedPtr<FJsonValue>>* ScopeArray;
					if ((*CapObj)->TryGetArrayField(TEXT("scope"), ScopeArray))
					{
						for (const TSharedPtr<FJsonValue>& ScopeVal : *ScopeArray)
						{
							Entry.Scope.Add(FName(*ScopeVal->AsString()));
						}
					}

					// Properties: TMap<FName, FString> from JSON object
					const TSharedPtr<FJsonObject>* PropsObj;
					if ((*CapObj)->TryGetObjectField(TEXT("properties"), PropsObj))
					{
						for (const auto& Prop : (*PropsObj)->Values)
						{
							Entry.Properties.Add(FName(*Prop.Key), Prop.Value->AsString());

							// Derived: MotionMode = "Chaos" -> bUsePhysicsMode
							if (FString(Prop.Key).Equals(TEXT("MotionMode"), ESearchCase::IgnoreCase)
								&& Prop.Value->AsString().Equals(TEXT("Chaos"), ESearchCase::IgnoreCase))
							{
								Entry.bUsePhysicsMode = true;
							}
						}
					}

					ObjDef->Capabilities.Add(Entry);
				}
				CapIndex++;
			}
		}

		ObjDef->Sections.Reset();

		// ---------------------------------------------------------------------
		// 4. SECTIONS (optional) - item, storage
		// ---------------------------------------------------------------------
		const TSharedPtr<FJsonObject>* SectionsObj = nullptr;
		const TSharedPtr<FJsonObject>* ItemObj = nullptr;

		// Try canonical form: sections.item
		if (JsonObject->TryGetObjectField(TEXT("sections"), SectionsObj) && SectionsObj && SectionsObj->IsValid())
		{
			(*SectionsObj)->TryGetObjectField(TEXT("item"), ItemObj);
			if (const auto Value = (*SectionsObj)->TryGetField(TEXT("building")))
			{
				const TSharedPtr<FJsonObject>* Building = nullptr;
				FObjectBuildingSection Section;
				double Bay = 0;
				if (Value->Type != EJson::Object || !Value->TryGetObject(Building) || !Building || (*Building)->Values.Num() != 2 ||
					!(*Building)->HasTypedField<EJson::Number>(TEXT("floorHeightMeters")) ||
					!(*Building)->HasTypedField<EJson::Number>(TEXT("entranceBay")) ||
					!(*Building)->TryGetNumberField(TEXT("floorHeightMeters"), Section.FloorHeightMeters) ||
					!(*Building)->TryGetNumberField(TEXT("entranceBay"), Bay) || !FMath::IsFinite(Bay) ||
					Bay < 0 || Bay > MAX_int32 || Bay != FMath::FloorToDouble(Bay))
				{ OutError = TEXT("Invalid building floor or entrance definition"); return false; }
				Section.EntranceBay = static_cast<int32>(Bay);
				if (!Section.IsValid()) { OutError = TEXT("Invalid building floor or entrance definition"); return false; }
				ObjDef->Sections.Add(ObjectSectionIds::Building, FInstancedStruct::Make(Section));
			}
		}

		// Fallback: top-level "item" (sugar form)
		if (!ItemObj || !ItemObj->IsValid())
		{
			JsonObject->TryGetObjectField(TEXT("item"), ItemObj);
		}

		if (ItemObj && ItemObj->IsValid())
		{
			FItemSection ItemData;

			if (FJsonObjectConverter::JsonObjectToUStruct(
				ItemObj->ToSharedRef(), FItemSection::StaticStruct(), &ItemData, 0, 0, false, nullptr, &Callback))
			{
				ParseGameplayTagContainerField(*ItemObj, TEXT("tags"), ItemData.Tags, Asset->GetName());
				AssignItemTextKey(**ItemObj, TEXT("displayName"), ObjDef->ObjectId, TEXT("DisplayName"), ItemData.DisplayName);
				AssignItemTextKey(**ItemObj, TEXT("description"), ObjDef->ObjectId, TEXT("Description"), ItemData.Description);

				// Normalize GrantedAbilities (class paths - /Script/ passes through)
				for (FSoftClassPath& ClassPath : ItemData.GrantedAbilities)
				{
					if (ClassPath.IsValid())
					{
						ClassPath = FSoftClassPath(NormalizeAssetPath(ClassPath.ToString()));
					}
				}

				// Normalize GrantedEffects (asset paths)
				for (FSoftObjectPath& EffectPath : ItemData.GrantedEffects)
				{
					if (EffectPath.IsValid())
					{
						EffectPath = FSoftObjectPath(NormalizeAssetPath(EffectPath.ToString()));
					}
				}

				// Add to Sections map
				FInstancedStruct ItemSection;
				ItemSection.InitializeAs(FItemSection::StaticStruct());
				*ItemSection.GetMutablePtr<FItemSection>() = MoveTemp(ItemData);
				ObjDef->Sections.Add(ObjectSectionIds::Item, MoveTemp(ItemSection));

				UE_LOG(LogDefinitionJsonParser, Log, TEXT("[%s] Parsed item section: '%s'"),
					*Asset->GetName(), *ObjDef->GetItemSection()->DisplayName.ToString());
			}
			else
			{
				UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Failed to parse item section"), *Asset->GetName());
			}
		}

		// ---------------------------------------------------------------------
		// 5. STORAGE SECTION (optional) - canonical world storage data
		// ---------------------------------------------------------------------
		const TSharedPtr<FJsonObject>* StorageObj = nullptr;

		// Try canonical form: sections.storage
		if (SectionsObj && SectionsObj->IsValid())
		{
			(*SectionsObj)->TryGetObjectField(TEXT("storage"), StorageObj);
		}

		// Fallback: top-level "storage" (sugar form)
		if (!StorageObj || !StorageObj->IsValid())
		{
			JsonObject->TryGetObjectField(TEXT("storage"), StorageObj);
		}

		if (StorageObj && StorageObj->IsValid())
		{
			FStorageSection StorageData;

			if (FJsonObjectConverter::JsonObjectToUStruct(
				StorageObj->ToSharedRef(), FStorageSection::StaticStruct(), &StorageData, 0, 0, false, nullptr, &Callback))
			{
				ParseGameplayTagContainerField(*StorageObj, TEXT("allowedTags"), StorageData.AllowedTags, Asset->GetName());
				ParseStorageSeedEntries(*StorageObj, StorageData.SeedEntries, Asset->GetName());

				if ((*StorageObj)->HasField(TEXT("randomPool"))
					|| (*StorageObj)->HasField(TEXT("randomPickCountMin"))
					|| (*StorageObj)->HasField(TEXT("randomPickCountMax")))
				{
					OutError = TEXT("sections.storage.randomPool has been removed. Use sections.storage.lootProfileId.");
					UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] %s"), *Asset->GetName(), *OutError);
					return false;
				}

				FInstancedStruct StorageSection;
				StorageSection.InitializeAs(FStorageSection::StaticStruct());
				*StorageSection.GetMutablePtr<FStorageSection>() = MoveTemp(StorageData);
				ObjDef->Sections.Add(ObjectSectionIds::Storage, MoveTemp(StorageSection));

				UE_LOG(LogDefinitionJsonParser, Log, TEXT("[%s] Parsed storage section"),
					*Asset->GetName());
			}
			else
			{
				UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Failed to parse storage section"), *Asset->GetName());
			}
		}

		// ---------------------------------------------------------------------
		// 6. ANIMATION SECTION (optional) - skeletal assembly animation config
		// ---------------------------------------------------------------------
		const TSharedPtr<FJsonObject>* AnimationObj = nullptr;

		if (SectionsObj && SectionsObj->IsValid())
		{
			(*SectionsObj)->TryGetObjectField(TEXT("animation"), AnimationObj);
		}
		if (!AnimationObj || !AnimationObj->IsValid())
		{
			JsonObject->TryGetObjectField(TEXT("animation"), AnimationObj);
		}

		if (AnimationObj && AnimationObj->IsValid())
		{
			FAnimationSection AnimationData;
			if (FJsonObjectConverter::JsonObjectToUStruct(
				AnimationObj->ToSharedRef(), FAnimationSection::StaticStruct(), &AnimationData, 0, 0, false, nullptr, &Callback))
			{
				FInstancedStruct AnimationSection;
				AnimationSection.InitializeAs(FAnimationSection::StaticStruct());
				*AnimationSection.GetMutablePtr<FAnimationSection>() = MoveTemp(AnimationData);
				ObjDef->Sections.Add(ObjectSectionIds::Animation, MoveTemp(AnimationSection));

				UE_LOG(LogDefinitionJsonParser, Log, TEXT("[%s] Parsed animation section"), *Asset->GetName());
			}
			else
			{
				UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Failed to parse animation section"), *Asset->GetName());
			}
		}

		// ---------------------------------------------------------------------
		// 7. VIEW SECTION (optional) - camera and first-person policy
		// ---------------------------------------------------------------------
		const TSharedPtr<FJsonObject>* ViewObj = nullptr;

		if (SectionsObj && SectionsObj->IsValid())
		{
			(*SectionsObj)->TryGetObjectField(TEXT("view"), ViewObj);
		}
		if (!ViewObj || !ViewObj->IsValid())
		{
			JsonObject->TryGetObjectField(TEXT("view"), ViewObj);
		}

		if (ViewObj && ViewObj->IsValid())
		{
			FViewSection ViewData;
			if (FJsonObjectConverter::JsonObjectToUStruct(
				ViewObj->ToSharedRef(), FViewSection::StaticStruct(), &ViewData, 0, 0, false, nullptr, &Callback))
			{
				FInstancedStruct ViewSection;
				ViewSection.InitializeAs(FViewSection::StaticStruct());
				*ViewSection.GetMutablePtr<FViewSection>() = MoveTemp(ViewData);
				ObjDef->Sections.Add(ObjectSectionIds::View, MoveTemp(ViewSection));

				UE_LOG(LogDefinitionJsonParser, Log, TEXT("[%s] Parsed view section"), *Asset->GetName());
			}
			else
			{
				UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] Failed to parse view section"), *Asset->GetName());
			}
		}

		// ---------------------------------------------------------------------
		// 9. REMOVED LOOT SECTION
		// ---------------------------------------------------------------------
		const TSharedPtr<FJsonObject>* LootObj = nullptr;
		if (SectionsObj && SectionsObj->IsValid())
		{
			(*SectionsObj)->TryGetObjectField(TEXT("loot"), LootObj);
		}
		if (!LootObj || !LootObj->IsValid())
		{
			JsonObject->TryGetObjectField(TEXT("loot"), LootObj);
		}

		if (LootObj && LootObj->IsValid())
		{
			OutError = TEXT("sections.loot has been removed. Use sections.storage.seedEntries or sections.storage.lootProfileId.");
			UE_LOG(LogDefinitionJsonParser, Error, TEXT("[%s] %s"), *Asset->GetName(), *OutError);
			return false;
		}

		UE_LOG(LogDefinitionJsonParser, Log, TEXT("[%s] ObjectDefinition: %d meshes, %d capabilities, %d sections"),
			*Asset->GetName(), ObjDef->Meshes.Num(), ObjDef->Capabilities.Num(), ObjDef->Sections.Num());
	}

	if (!ApplyDefinitionFieldMappings(TypeInfo, JsonObject, Asset, Callback, OutError))
	{
		return false;
	}

	// Call custom parser if provided (works for both modes)
	if (TypeInfo.CustomParser)
	{
		if (!TypeInfo.CustomParser(JsonObject, Asset, OutError))
		{
			return false;
		}
	}

	return true;
}

FString FDefinitionJsonParser::NormalizeAssetPath(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return Path;
	}

	// Pass through C++ class paths unchanged (e.g., /Script/ProjectGAS.MyClass)
	if (Path.StartsWith(TEXT("/Script/")))
	{
		return Path;
	}

	int32 LastSlash = INDEX_NONE;
	int32 LastDot = INDEX_NONE;
	Path.FindLastChar(TEXT('/'), LastSlash);
	Path.FindLastChar(TEXT('.'), LastDot);

	if (LastDot > LastSlash)
	{
		return Path;
	}

	const FString AssetName = FPaths::GetBaseFilename(Path);
	return Path + TEXT(".") + AssetName;
}

FString FDefinitionJsonParser::NormalizeClassPath(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return Path;
	}

	// Pass through C++ class paths unchanged (e.g., /Script/ProjectGAS.MyClass)
	if (Path.StartsWith(TEXT("/Script/")))
	{
		return Path;
	}

	int32 LastSlash = INDEX_NONE;
	int32 LastDot = INDEX_NONE;
	Path.FindLastChar(TEXT('/'), LastSlash);
	Path.FindLastChar(TEXT('.'), LastDot);

	if (LastDot > LastSlash)
	{
		return Path;
	}

	const FString AssetName = FPaths::GetBaseFilename(Path);
	return Path + TEXT(".") + AssetName + TEXT("_C");
}

EDefinitionFieldType FDefinitionJsonParser::StringToFieldType(const FString& TypeString)
{
	if (TypeString.Equals(TEXT("String"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::String;
	if (TypeString.Equals(TEXT("Name"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Name;
	if (TypeString.Equals(TEXT("Text"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Text;
	if (TypeString.Equals(TEXT("Int"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Int;
	if (TypeString.Equals(TEXT("Float"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Float;
	if (TypeString.Equals(TEXT("Bool"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Bool;
	if (TypeString.Equals(TEXT("Vector"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Vector;
	if (TypeString.Equals(TEXT("Rotator"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::Rotator;
	if (TypeString.Equals(TEXT("IntPoint"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::IntPoint;
	if (TypeString.Equals(TEXT("SoftObject"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::SoftObject;
	if (TypeString.Equals(TEXT("SoftClass"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::SoftClass;
	if (TypeString.Equals(TEXT("GameplayTag"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::GameplayTag;
	if (TypeString.Equals(TEXT("GameplayTagContainer"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::GameplayTagContainer;
	if (TypeString.Equals(TEXT("SoftObjectArray"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::SoftObjectArray;
	if (TypeString.Equals(TEXT("SoftClassArray"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::SoftClassArray;
	if (TypeString.Equals(TEXT("GameplayTagFloatMap"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::GameplayTagFloatMap;
	if (TypeString.Equals(TEXT("MeshEntryArray"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::MeshEntryArray;
	if (TypeString.Equals(TEXT("CapabilityEntryArray"), ESearchCase::IgnoreCase)) return EDefinitionFieldType::CapabilityEntryArray;

	return EDefinitionFieldType::Auto;
}
