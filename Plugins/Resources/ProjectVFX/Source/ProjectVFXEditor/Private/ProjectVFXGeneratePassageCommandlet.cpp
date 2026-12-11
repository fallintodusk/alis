#include "ProjectVFXGeneratePassageCommandlet.h"

#include "ProjectAmbientPassageAsset.h"
#include "ProjectAmbientPassageRecipe.h"
#include "Dom/JsonObject.h"
#include "Internationalization/Regex.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "NiagaraSystem.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	bool ReadNumber(const FJsonValue& Value, double Min, double Max, float& Out)
	{
		double Number;
		if (Value.Type != EJson::Number || !Value.TryGetNumber(Number)
			|| !FMath::IsFinite(Number) || Number < Min || Number > Max)
			return false;
		Out = static_cast<float>(Number);
		return true;
	}

	bool ReadNumber(const FJsonObject& Json, const TCHAR* Key, double Min, double Max, float& Out)
	{
		const auto Value = Json.TryGetField(Key);
		return Value && ReadNumber(*Value, Min, Max, Out);
	}

	bool ReadBand(const FJsonObject& Json, FProjectAmbientPassageBand& Band)
	{
		double Count;
		const auto CountValue = Json.TryGetField(TEXT("count"));
		float Distance, Speed, MinInterval, MaxInterval, MaxPlayerSpeed, MaxLead;
		const TArray<TSharedPtr<FJsonValue>>* Spread = nullptr;
		if (Json.Values.Num() != 9
			|| !CountValue || CountValue->Type != EJson::Number || !CountValue->TryGetNumber(Count)
			|| !FMath::IsWithinInclusive(Count, 1.0, 8.0) || Count != FMath::TruncToDouble(Count)
			|| !ReadNumber(Json, TEXT("distance_m"), 35, 165, Distance)
			|| !ReadNumber(Json, TEXT("speed_mps"), 6, 24, Speed)
			|| !ReadNumber(Json, TEXT("min_interval_seconds"), 8, 36, MinInterval)
			|| !ReadNumber(Json, TEXT("max_interval_seconds"), MinInterval, 45, MaxInterval)
			|| !ReadNumber(Json, TEXT("first_delay_seconds"), 0.1, 15, Band.FirstDelay)
			|| !ReadNumber(Json, TEXT("max_player_speed_mps"), 1, 150, MaxPlayerSpeed)
			|| !ReadNumber(Json, TEXT("max_lead_m"), 0, 120, MaxLead)
			|| !Json.TryGetArrayField(TEXT("spread_m"), Spread) || Spread->Num() != 3)
			return false;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			float Meters;
			if (!ReadNumber(*(*Spread)[Axis], 0, 40, Meters))
				return false;
			Band.Spread[Axis] = Meters * 100;
		}
		Band.Count = static_cast<int32>(Count);
		Band.Distance = Distance * 100;
		Band.Speed = Speed * 100;
		Band.Interval = FVector2D(MinInterval, MaxInterval);
		Band.MaxPlayerSpeed = MaxPlayerSpeed * 100;
		Band.MaxLead = MaxLead * 100;
		return true;
	}

	bool ReadRecipe(const FString& Filename, FString& Id, float& Lifetime, float& CullDistance, TArray<FProjectAmbientPassageBand>& Bands)
	{
		FString Text, Schema;
		const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("ProjectVFX"));
		TSharedPtr<FJsonObject> Json;
		float Version;
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!FFileHelper::LoadFileToString(Text, *Filename)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json
			|| Json->Values.Num() != 6
			|| !Json->TryGetStringField(TEXT("$schema"), Schema)
			|| !Plugin || !FPaths::IsRelative(Schema)
			|| !FPaths::IsSamePath(FPaths::GetPath(Filename) / Schema, Plugin->GetBaseDir() / TEXT("Data/Schemas/ambient-passage.schema.json"))
			|| !IFileManager::Get().FileExists(*(FPaths::GetPath(Filename) / Schema))
			|| !Json->TryGetStringField(TEXT("id"), Id)
			|| !ReadNumber(*Json, TEXT("schema_version"), 1, 1, Version)
			|| !ReadNumber(*Json, TEXT("lifetime_seconds"), 10, 16, Lifetime)
			|| !ReadNumber(*Json, TEXT("cull_distance_m"), 340, 450, CullDistance)
			|| !Json->TryGetArrayField(TEXT("bands"), Rows) || Rows->IsEmpty()
			|| Rows->Num() > UProjectAmbientPassageAsset::MaxBands)
			return false;
		for (const auto& Row : *Rows)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Row->TryGetObject(Object) || !Object->IsValid() || !ReadBand(**Object, Bands.AddDefaulted_GetRef()))
				return false;
		}
		return true;
	}
}

UProjectVFXGeneratePassageCommandlet::UProjectVFXGeneratePassageCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UProjectVFXGeneratePassageCommandlet::Main(const FString& Params)
{
	FString RecipePath, Filename;
	if (!FParse::Value(*Params, TEXT("Recipe="), RecipePath) || !FParse::Value(*Params, TEXT("Output="), Filename))
		return 1;
	FString Id;
	float Lifetime, CullDistance;
	TArray<FProjectAmbientPassageBand> Bands;
	if (!ReadRecipe(RecipePath, Id, Lifetime, CullDistance, Bands))
	{
		UE_LOG(LogTemp, Error, TEXT("Invalid ambient passage recipe: %s"), *RecipePath);
		return 1;
	}
	FRegexMatcher Identifier(FRegexPattern(TEXT("^[A-Za-z][A-Za-z0-9_]{0,47}$")), Id);
	if (!Identifier.FindNext() || Identifier.GetMatchEnding() != Id.Len())
		return 1;
	const FString AssetName = TEXT("DA_") + Id;
	const FString PackageName = TEXT("/ProjectVFX/Generated/Ambient/") + AssetName;
	Filename = FPaths::ConvertRelativePathToFull(Filename);
	FPaths::NormalizeFilename(Filename);
	if (!FPaths::CollapseRelativeDirectories(Filename)
		|| !Filename.StartsWith(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("tmp/vfx/")))
		|| !Filename.EndsWith(TEXT("/") + AssetName + TEXT(".uasset")))
	{
		UE_LOG(LogTemp, Error, TEXT("Ambient passage output must be a recipe-named package in VFX scratch"));
		return 1;
	}

	if (FindPackage(nullptr, *PackageName))
	{
		UE_LOG(LogTemp, Error, TEXT("Ambient passage generation requires a fresh package"));
		return 1;
	}
	UPackage* Package = CreatePackage(*PackageName);
	Package->MarkAsFullyLoaded();
	auto* Asset = NewObject<UProjectAmbientPassageAsset>(Package, *AssetName, RF_Public | RF_Standalone);
	Asset->Lifetime = Lifetime;
	Asset->Bands = MoveTemp(Bands);
	Asset->Effect = NewObject<UNiagaraSystem>(Asset, TEXT("Effect"), RF_Public);
	if (!ProjectVFXPassage::BuildSystem(*Asset->Effect, *Asset, CullDistance * 100))
	{
		UE_LOG(LogTemp, Error, TEXT("Ambient passage Niagara system failed to compile"));
		return 1;
	}
	FSavePackageArgs Save;
	Save.TopLevelFlags = RF_Public | RF_Standalone;
	if (!UPackage::SavePackage(Package, Asset, *Filename, Save))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not save ambient passage candidate: %s"), *Filename);
		return 1;
	}
	return 0;
}
