#include "HAL/PlatformTime.h"
#include "Internationalization/Text.h"
#include "Math/RandomStream.h"
#include "MetasoundAudioBuffer.h"
#include "MetasoundExecutableOperator.h"
#include "MetasoundFacade.h"
#include "MetasoundNodeRegistrationMacro.h"
#include "MetasoundPrimitives.h"
#include "MetasoundTrigger.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

#define LOCTEXT_NAMESPACE "ProjectAmbienceBirdNode"

namespace Metasound
{
	namespace
	{
		const FName TriggerPin(TEXT("Call"));
		const FName RavenPin(TEXT("Raven"));
		const FName OutputPin(TEXT("Out"));

		float Ease(float T)
		{
			T = FMath::Clamp(T, 0.0f, 1.0f);
			return T * T * (3.0f - 2.0f * T);
		}

		float Envelope(float T, float Attack, float Release)
		{
			return Ease(T / Attack) * Ease((1.0f - T) / (1.0f - Release));
		}

		class FProjectAmbienceBirdOperator : public TExecutableOperator<FProjectAmbienceBirdOperator>
		{
		public:
			static const FVertexInterface& GetVertexInterface()
			{
				static const FVertexInterface Interface(
					FInputVertexInterface(TInputDataVertex<FTrigger>(TriggerPin, {}),
						TInputDataVertex<bool>(RavenPin, {}, false)),
					FOutputVertexInterface(TOutputDataVertex<FAudioBuffer>(OutputPin, {})));
				return Interface;
			}

			static const FNodeClassMetadata& GetNodeInfo()
			{
				static const FNodeClassMetadata Metadata{
					{TEXT("ProjectSoundSystem"), TEXT("Ambience Bird"), TEXT("Audio")}, 1, 0,
					LOCTEXT("Name", "Ambience Bird"),
					LOCTEXT("Description", "Synthesizes a varied small-bird chirp or raven croak on trigger."),
					TEXT("ProjectSoundSystem"), {}, GetVertexInterface(), {}, {}, FNodeDisplayStyle()};
				return Metadata;
			}

			static TUniquePtr<IOperator> CreateOperator(const FBuildOperatorParams& Params, FBuildResults&)
			{
				return MakeUnique<FProjectAmbienceBirdOperator>(
					Params.OperatorSettings,
					Params.InputData.GetOrCreateDefaultDataReadReference<FTrigger>(TriggerPin, Params.OperatorSettings),
					Params.InputData.GetOrCreateDefaultDataReadReference<bool>(RavenPin, Params.OperatorSettings),
					static_cast<int32>(FPlatformTime::Cycles()));
			}

			FProjectAmbienceBirdOperator(const FOperatorSettings& Settings, const FTriggerReadRef& InTrigger,
				const FBoolReadRef& InRaven, int32 Seed)
				: Trigger(InTrigger), Raven(InRaven), Output(FAudioBufferWriteRef::CreateNew(Settings))
				, Random(Seed), SampleRate(Settings.GetSampleRate())
			{
			}

			void BindInputs(FInputVertexInterfaceData& Data) override
			{
				Data.BindReadVertex(TriggerPin, Trigger);
				Data.BindReadVertex(RavenPin, Raven);
			}

			void BindOutputs(FOutputVertexInterfaceData& Data) override
			{
				Data.BindReadVertex(OutputPin, Output);
			}

			void Reset(const IOperator::FResetParams&)
			{
				CallFrame = EndFrame;
				Output->Zero();
			}

			void Execute()
			{
				Output->Zero();
				Trigger->ExecuteBlock(
					[this](int32 First, int32 Last) { Render(First, Last); },
					[this](int32 First, int32 Last) { StartCall(); Render(First, Last); });
			}

		private:
			void StartCall()
			{
				bRaven = *Raven;
				const int32 Syllables = Random.RandRange(2, 3);
				SyllablePeriod = Random.FRandRange(0.275f, 0.335f);
				const float Duration = bRaven ? Random.FRandRange(0.46f, 0.59f) : SyllablePeriod * Syllables;
				PitchScale = Random.FRandRange(0.94f, 1.065f);
				Loudness = Random.FRandRange(0.86f, 1.12f);
				RaspRate = Random.FRandRange(64.0f, 95.0f);
				CallFrame = 0;
				EndFrame = FMath::CeilToInt(Duration * SampleRate);
				Phase = 0.0f;
				NoiseLow = 0.0f;
				NoiseHigh = 0.0f;
			}

			float AdvancePhase(float Frequency)
			{
				const float Limit = (bRaven ? 0.15f : 0.4f) * SampleRate;
				Phase += UE_TWO_PI * FMath::Min(Frequency, Limit) / SampleRate;
				if (Phase >= UE_TWO_PI)
				{
					Phase -= UE_TWO_PI;
				}
				return Phase;
			}

			float Breath(float LowHz, float HighHz)
			{
				const float Noise = Random.FRand() * 2.0f - 1.0f;
				NoiseHigh += FMath::Min(1.0f, UE_TWO_PI * HighHz / SampleRate) * (Noise - NoiseHigh);
				NoiseLow += FMath::Min(1.0f, UE_TWO_PI * LowHz / SampleRate) * (NoiseHigh - NoiseLow);
				return NoiseHigh - NoiseLow;
			}

			float Chirp(float Seconds)
			{
				const int32 Syllable = FMath::FloorToInt(Seconds / SyllablePeriod);
				const float Local = Seconds - Syllable * SyllablePeriod;
				const bool bAnswer = Local >= 0.12f;
				const float T = bAnswer ? (Local - 0.12f) / 0.08f : Local / 0.111f;
				if (T >= 1.0f)
				{
					return 0.0f;
				}
				const float Peak = bAnswer ? 5220.0f : 4470.0f;
				const float Rise = Ease(T / 0.22f);
				const float Fall = Ease((T - 0.21f) / 0.79f);
				const float Frequency = FMath::Lerp(bAnswer ? 4360.0f : 2900.0f, Peak, Rise)
					- Fall * (bAnswer ? 390.0f : 520.0f);
				const float TonePhase = AdvancePhase(Frequency * PitchScale * (1.0f - 0.011f * Syllable));
				const float Edge = FMath::Sin(UE_TWO_PI * 175.0f * Seconds);
				const float Tone = 0.26f * FMath::Sin(TonePhase + 0.32f * Edge)
					+ 0.075f * FMath::Sin(TonePhase - 0.55f * Edge)
					+ 0.09f * Breath(2400.0f, 6700.0f);
				return Tone * Envelope(T, 0.33f, 0.59f) * (bAnswer ? 0.65f : 1.0f);
			}

			float Croak(float Seconds)
			{
				const float T = static_cast<float>(CallFrame) / EndFrame;
				const float Flutter = FMath::Sin(UE_TWO_PI * RaspRate * Seconds);
				const float Pulses = FMath::Sin(UE_TWO_PI * (15.0f * Seconds + 4.0f * Seconds * Seconds));
				const float Pitch = (842.0f + 22.0f * Ease(T / 0.18f) - 144.0f * Ease((T - 0.57f) / 0.43f))
					* PitchScale + 18.0f * Flutter + 12.0f * Pulses;
				const float TonePhase = AdvancePhase(Pitch) + 0.46f * Flutter;
				const float Tone = 0.16f * FMath::Sin(TonePhase)
					+ 0.17f * FMath::Sin(2.0f * TonePhase + 0.9f)
					+ 0.095f * (1.0f - T) * FMath::Sin(3.0f * TonePhase)
					+ 0.21f * Breath(430.0f, 3400.0f);
				return Tone * (0.81f + 0.19f * Pulses) * Envelope(T, 0.21f, 0.52f);
			}

			void Render(int32 First, int32 Last)
			{
				float* Samples = Output->GetData();
				for (int32 Frame = First; Frame < Last && CallFrame < EndFrame; ++Frame, ++CallFrame)
				{
					const float Seconds = CallFrame / SampleRate;
					Samples[Frame] = Loudness * (bRaven ? Croak(Seconds) : Chirp(Seconds));
				}
			}

			FTriggerReadRef Trigger;
			FBoolReadRef Raven;
			FAudioBufferWriteRef Output;
			FRandomStream Random;
			float SampleRate;
			float Phase = 0.0f;
			float PitchScale = 1.0f;
			float Loudness = 1.0f;
			float RaspRate = 0.0f;
			float SyllablePeriod = 0.0f;
			float NoiseLow = 0.0f;
			float NoiseHigh = 0.0f;
			int32 CallFrame = 0;
			int32 EndFrame = 0;
			bool bRaven = false;
		};

		using FProjectAmbienceBirdNode = TNodeFacade<FProjectAmbienceBirdOperator>;
		METASOUND_REGISTER_NODE(FProjectAmbienceBirdNode)
	}

#if WITH_DEV_AUTOMATION_TESTS
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectAmbienceBirdVoiceTest,
		"Project.SoundSystem.Ambience.SampleFreeBirdVoices",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	bool FProjectAmbienceBirdVoiceTest::RunTest(const FString&)
	{
		const FOperatorSettings Settings(48000, 100.0f);
		auto RenderVoice = [this, &Settings](bool bRenderRaven)
		{
			const FTriggerWriteRef TestTrigger = FTriggerWriteRef::CreateNew(Settings);
			const FBoolWriteRef VoiceType = FBoolWriteRef::CreateNew(bRenderRaven);
			FProjectAmbienceBirdOperator Voice(Settings, TestTrigger, VoiceType, 19);
			FOutputVertexInterfaceData Outputs(FProjectAmbienceBirdOperator::GetVertexInterface().GetOutputInterface());
			Voice.BindOutputs(Outputs);
			const auto Buffer = Outputs.GetDataReadReference<FAudioBuffer>(OutputPin);
			constexpr int32 TriggerFrame = 63;
			TestTrigger->TriggerFrame(TriggerFrame);
			float Energy = 0.0f;
			float DifferenceEnergy = 0.0f;
			float Previous = 0.0f;
			for (int32 Block = 0; Block < 115; ++Block)
			{
				Voice.Execute();
				for (int32 Frame = 0; Frame < Buffer->Num(); ++Frame)
				{
					const float Sample = Buffer->GetData()[Frame];
					if ((Block == 0 && Frame < TriggerFrame) || Block == 114)
					{
						if (Sample != 0.0f)
						{
							AddError(TEXT("A bird voice emitted samples outside its call."));
							return 0.0f;
						}
					}
					Energy += FMath::Square(Sample);
					DifferenceEnergy += FMath::Square(Sample - Previous);
					Previous = Sample;
				}
				TestTrigger->AdvanceBlock();
			}
			TestTrue(TEXT("Triggered call contains audible energy"), Energy > 1.0f);
			return Energy > 0.0f ? DifferenceEnergy / Energy : 0.0f;
		};
		const float BirdBrightness = RenderVoice(false);
		const float RavenBrightness = RenderVoice(true);
		TestTrue(TEXT("Pitched small-bird chirps are spectrally brighter than raven croaks"),
			BirdBrightness > 2.0f * RavenBrightness && RavenBrightness > 0.0f);
		return true;
	}
#endif
}

#undef LOCTEXT_NAMESPACE
