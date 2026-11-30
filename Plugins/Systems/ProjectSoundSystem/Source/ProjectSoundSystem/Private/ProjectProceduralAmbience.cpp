#include "ProjectProceduralAmbience.h"

#include "Components/AudioComponent.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundSource.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogProjectProceduralAmbience, Log, All);

namespace
{
	constexpr EMetaSoundBuilderResult Success = EMetaSoundBuilderResult::Succeeded;

	bool InRange(float Value, float Minimum, float Maximum)
	{
		return FMath::IsFinite(Value) && Value >= Minimum && Value <= Maximum;
	}

	class FProjectAmbienceGraph
	{
	public:
		explicit FProjectAmbienceGraph(UMetaSoundSourceBuilder& InBuilder) : Builder(InBuilder) {}

		FMetaSoundNodeHandle Add(FName Name, FName Variant = NAME_None, FName Namespace = TEXT("UE"))
		{
			EMetaSoundBuilderResult Result;
			FMetaSoundNodeHandle Node = Builder.AddNodeByClassName({Namespace, Name, Variant}, Result);
			Check(Result, Name);
			return Node;
		}

		void Set(const FMetaSoundNodeHandle& Node, FName Pin, float Value)
		{
			FMetasoundFrontendLiteral Literal;
			Literal.Set(Value);
			Set(Node, Pin, Literal);
		}

		void Set(const FMetaSoundNodeHandle& Node, FName Pin, const FMetasoundFrontendLiteral& Literal)
		{
			EMetaSoundBuilderResult Result;
			const auto Input = Builder.FindNodeInputByName(Node, Pin, Result);
			if (Result == Success)
			{
				Builder.SetNodeInputDefault(Input, Literal, Result);
			}
			Check(Result, Pin);
		}

		void Connect(const FMetaSoundNodeHandle& Source, FName Output, const FMetaSoundNodeHandle& Target, FName Input)
		{
			EMetaSoundBuilderResult Result;
			Builder.ConnectNodes(Source, Output, Target, Input, Result);
			Check(Result, Input);
		}

		void Connect(const FMetaSoundBuilderNodeOutputHandle& Output, const FMetaSoundNodeHandle& Target, FName Pin)
		{
			EMetaSoundBuilderResult Result;
			const auto Input = Builder.FindNodeInputByName(Target, Pin, Result);
			if (Result == Success)
			{
				Builder.ConnectNodes(Output, Input, Result);
			}
			Check(Result, Pin);
		}

		void ConnectOutput(const FMetaSoundNodeHandle& Node, FName Pin, const FMetaSoundBuilderNodeInputHandle& Output)
		{
			EMetaSoundBuilderResult Result;
			const auto Input = Builder.FindNodeOutputByName(Node, Pin, Result);
			if (Result == Success)
			{
				Builder.ConnectNodes(Input, Output, Result);
			}
			Check(Result, Pin);
		}

		bool IsValid() const { return bValid; }

	private:
		void Check(EMetaSoundBuilderResult Result, FName PinOrNode)
		{
			if (Result != Success && bValid)
			{
				UE_LOG(LogProjectProceduralAmbience, Error, TEXT("Could not assemble native ambience at %s"), *PinOrNode.ToString());
				bValid = false;
			}
		}

		UMetaSoundSourceBuilder& Builder;
		bool bValid = true;
	};

	void AddWind(FProjectAmbienceGraph& Graph, const UProjectProceduralAmbienceRecipe& Recipe, const FMetaSoundNodeHandle& Mixer)
	{
		const auto Noise = Graph.Add(TEXT("Noise"), TEXT("Audio"));
		const auto HighPass = Graph.Add(TEXT("One-Pole High Pass Filter"), TEXT("Audio"));
		const auto LowPass = Graph.Add(TEXT("One-Pole Low Pass Filter"), TEXT("Audio"));
		const auto LeafTone = Graph.Add(TEXT("One-Pole Low Pass Filter"), TEXT("Audio"));
		const auto Gust = Graph.Add(TEXT("Lfo Frequency Noise"), TEXT("Audio"));
		const auto Color = Graph.Add(TEXT("MapRange"), TEXT("Float"), TEXT("MapRange"));
		const float QuietGain = Recipe.WindGain * 0.21f;
		Graph.Set(HighPass, TEXT("Cutoff Frequency"), Recipe.WindHighPassHz);
		Graph.Set(LeafTone, TEXT("Cutoff Frequency"), Recipe.WindLowPassHz * 0.48f);
		Graph.Set(Gust, TEXT("Rate"), Recipe.WindVariationHz);
		Graph.Set(Gust, TEXT("Rate Jitter"), 0.47f);
		Graph.Set(Gust, TEXT("Min Value"), QuietGain);
		Graph.Set(Gust, TEXT("Max Value"), Recipe.WindGain);
		Graph.Set(Color, TEXT("In Range A"), QuietGain);
		Graph.Set(Color, TEXT("In Range B"), Recipe.WindGain);
		Graph.Set(Color, TEXT("Out Range A"), FMath::Max(Recipe.WindHighPassHz + 20.0f, Recipe.WindLowPassHz * 0.35f));
		Graph.Set(Color, TEXT("Out Range B"), Recipe.WindLowPassHz);
		Graph.Connect(Gust, TEXT("Out"), Color, TEXT("In"));
		Graph.Connect(Color, TEXT("Out Value"), LowPass, TEXT("Cutoff Frequency"));
		Graph.Connect(Noise, TEXT("Audio"), HighPass, TEXT("In"));
		Graph.Connect(HighPass, TEXT("Out"), LowPass, TEXT("In"));
		Graph.Connect(LowPass, TEXT("Out"), LeafTone, TEXT("In"));
		Graph.Connect(LeafTone, TEXT("Out"), Mixer, TEXT("In 0"));
		Graph.Connect(Gust, TEXT("Out"), Mixer, TEXT("Gain 0"));
	}

	FMetaSoundNodeHandle AddCallClock(FProjectAmbienceGraph& Graph, const UProjectProceduralAmbienceRecipe& Recipe,
		const FMetaSoundBuilderNodeOutputHandle& OnPlay)
	{
		const auto Interval = Graph.Add(TEXT("Lfo Frequency Noise"), TEXT("Audio"));
		const auto Seconds = Graph.Add(TEXT("ConversionFloatToTime"));
		const auto Delay = Graph.Add(TEXT("Trigger Delay"));
		const auto Repeat = Graph.Add(TEXT("TriggerRepeat"));
		Graph.Set(Interval, TEXT("Rate"), 0.023f);
		Graph.Set(Interval, TEXT("Rate Jitter"), 0.2f);
		Graph.Set(Interval, TEXT("Min Value"), Recipe.BirdMinIntervalSeconds);
		Graph.Set(Interval, TEXT("Max Value"), Recipe.BirdMaxIntervalSeconds);
		Graph.Set(Delay, TEXT("Delay Time"), Recipe.BirdMinIntervalSeconds * 0.6f);
		Graph.Connect(OnPlay, Delay, TEXT("In"));
		Graph.Connect(Delay, TEXT("Out"), Repeat, TEXT("Start"));
		Graph.Connect(Interval, TEXT("Out"), Seconds, TEXT("In"));
		Graph.Connect(Seconds, TEXT("Out"), Repeat, TEXT("Period"));
		return Repeat;
	}

	void AddCall(FProjectAmbienceGraph& Graph, const FMetaSoundNodeHandle& Trigger, FName TriggerPin,
		const FMetaSoundNodeHandle& Mixer, const UProjectProceduralAmbienceRecipe& Recipe, bool bRaven)
	{
		const auto Voice = Graph.Add(TEXT("Ambience Bird"), TEXT("Audio"), TEXT("ProjectSoundSystem"));
		FMetasoundFrontendLiteral Raven;
		Raven.Set(bRaven);
		Graph.Set(Voice, TEXT("Raven"), Raven);
		Graph.Set(Mixer, bRaven ? TEXT("Gain 2") : TEXT("Gain 1"), bRaven ? Recipe.RavenGain : Recipe.BirdGain);
		Graph.Connect(Trigger, TriggerPin, Voice, TEXT("Call"));
		Graph.Connect(Voice, TEXT("Out"), Mixer, bRaven ? TEXT("In 2") : TEXT("In 1"));
	}

	void AddBirds(FProjectAmbienceGraph& Graph, const UProjectProceduralAmbienceRecipe& Recipe,
		const FMetaSoundBuilderNodeOutputHandle& OnPlay, const FMetaSoundNodeHandle& Mixer)
	{
		const auto Clock = AddCallClock(Graph, Recipe, OnPlay);
		if (Recipe.BirdGain > 0.0f && Recipe.RavenGain > 0.0f)
		{
			const auto Phrases = Graph.Add(TEXT("Trigger Sequence (3)"));
			const auto SmallBird = Graph.Add(TEXT("Trigger Any (2)"), NAME_None, TEXT("TriggerAny"));
			Graph.Connect(Clock, TEXT("RepeatOut"), Phrases, TEXT("In"));
			Graph.Connect(Phrases, TEXT("Out 0"), SmallBird, TEXT("In 0"));
			Graph.Connect(Phrases, TEXT("Out 2"), SmallBird, TEXT("In 1"));
			AddCall(Graph, SmallBird, TEXT("Out"), Mixer, Recipe, false);
			AddCall(Graph, Phrases, TEXT("Out 1"), Mixer, Recipe, true);
			return;
		}
		AddCall(Graph, Clock, TEXT("RepeatOut"), Mixer, Recipe, Recipe.RavenGain > 0.0f);
	}

	UMetaSoundSource* BuildAmbience(const UProjectProceduralAmbienceRecipe& Recipe)
	{
		UMetaSoundBuilderSubsystem* Subsystem = UMetaSoundBuilderSubsystem::Get();
		if (!Subsystem)
		{
			return nullptr;
		}
		FMetaSoundBuilderNodeOutputHandle OnPlay;
		FMetaSoundBuilderNodeInputHandle OnFinished;
		TArray<FMetaSoundBuilderNodeInputHandle> Outputs;
		EMetaSoundBuilderResult Result;
		UMetaSoundSourceBuilder* Builder = Subsystem->CreateSourceBuilder(
			NAME_None, OnPlay, OnFinished, Outputs, Result, EMetaSoundOutputAudioFormat::Mono, false);
		if (!Builder || Result != Success || Outputs.Num() != 1)
		{
			return nullptr;
		}
		FProjectAmbienceGraph Graph(*Builder);
		const auto Mixer = Graph.Add(TEXT("Audio Mixer (Mono, 3)"), NAME_None, TEXT("AudioMixer"));
		if (Recipe.WindGain > 0.0f)
		{
			AddWind(Graph, Recipe, Mixer);
		}
		if (Recipe.BirdGain > 0.0f || Recipe.RavenGain > 0.0f)
		{
			AddBirds(Graph, Recipe, OnPlay, Mixer);
		}
		if (Recipe.OutputGainDb == 0.0f)
		{
			Graph.ConnectOutput(Mixer, TEXT("Out"), Outputs[0]);
		}
		else
		{
			const auto Gain = Graph.Add(TEXT("Multiply"), TEXT("Audio by Float"));
			Graph.Set(Gain, TEXT("AdditionalOperands"), FMath::Pow(10.0f, Recipe.OutputGainDb / 20.0f));
			Graph.Connect(Mixer, TEXT("Out"), Gain, TEXT("PrimaryOperand"));
			Graph.ConnectOutput(Gain, TEXT("Out"), Outputs[0]);
		}
		return Graph.IsValid() ? Cast<UMetaSoundSource>(Builder->BuildNewMetaSound(Recipe.Id).GetObject()) : nullptr;
	}
}

bool UProjectProceduralAmbienceRecipe::HasValidParameters() const
{
	return !Id.IsNone() &&
		InRange(OutputGainDb, -24.0f, 18.0f) &&
		InRange(WindGain, 0.0f, 0.1f) &&
		InRange(WindHighPassHz, 20.0f, 2000.0f) &&
		InRange(WindLowPassHz, WindHighPassHz + 20.0f, 8000.0f) &&
		InRange(WindVariationHz, 0.01f, 1.0f) &&
		InRange(BirdGain, 0.0f, 0.1f) &&
		InRange(RavenGain, 0.0f, 0.1f) &&
		InRange(BirdMinIntervalSeconds, 2.0f, 120.0f) &&
		InRange(BirdMaxIntervalSeconds, BirdMinIntervalSeconds, 120.0f);
}

#if WITH_EDITOR
EDataValidationResult UProjectProceduralAmbienceRecipe::IsDataValid(FDataValidationContext& Context) const
{
	if (!HasValidParameters())
	{
		Context.AddError(NSLOCTEXT("ProjectSoundSystem", "InvalidAmbienceRecipe",
			"Ambience recipe requires a valid ID and parameter ranges. Low-pass must exceed high-pass by at least 20 Hz, and the maximum call interval must be at least the minimum."));
		return EDataValidationResult::Invalid;
	}
	return CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
}
#endif

AProjectProceduralAmbience::AProjectProceduralAmbience()
{
	UAudioComponent* Audio = GetAudioComponent();
	Audio->bAutoActivate = false;
	Audio->bAllowSpatialization = false;
}

void AProjectProceduralAmbience::BeginPlay()
{
	Super::BeginPlay();
	if (!GetWorld()->AllowAudioPlayback() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!Recipe || !Recipe->bGenerated || !Recipe->HasValidParameters())
	{
		UE_LOG(LogProjectProceduralAmbience, Error, TEXT("Invalid or missing ambience recipe on %s"), *GetPathName());
		return;
	}
	if (Recipe->WindGain == 0.0f && Recipe->BirdGain == 0.0f && Recipe->RavenGain == 0.0f)
	{
		return;
	}
	UAudioComponent* Audio = GetAudioComponent();
	if (UMetaSoundSource* Sound = BuildAmbience(*Recipe))
	{
		Audio->SetSound(Sound);
		Audio->FadeIn(0.4f);
		return;
	}
	UE_LOG(LogProjectProceduralAmbience, Error, TEXT("Could not build ambience recipe %s"), *Recipe->GetPathName());
}

void AProjectProceduralAmbience::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetAudioComponent()->Stop();
	GetAudioComponent()->SetSound(nullptr);
	Super::EndPlay(EndPlayReason);
}
