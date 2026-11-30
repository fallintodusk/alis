// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Presentation/ProjectWorldPerformanceConsumerRegistration.h"
#include "Presentation/ProjectWorldPerformanceEnvelope.h"
#include "Presentation/ProjectWorldPlayableTourDriver.h"
#include "Presentation/ProjectWorldPlayableTourResidency.h"

class ACharacter;
class ACameraActor;
class APlayerController;
class FProjectWorldPerformanceCollector;
class UWorld;

struct FProjectWorldPerformanceRoute
{
	FString Name;
	TArray<FVector> Points;
	double DurationSeconds = 0.0;
	double ReadyWaitSeconds = 0.0;
	double LoadedCellSeconds = 0.0;
	double ActivatedCellSeconds = 0.0;
	int32 PeakLoadedCells = 0;
	int32 PeakActivatedCells = 0;
	int32 ActivationTransitions = 0;
	int32 StreamingFailures = 0;
};

class FProjectWorldProductPerformanceGate
{
public:
	~FProjectWorldProductPerformanceGate();

	void StartIfRequested();

private:
	friend class FProjectWorldPlayableTourPolicyTest;
	static constexpr double FrameP95BudgetMilliseconds = 16.67;

	enum class EPhase : uint8
	{
		WaitingForCorrectness,
		Warmup,
		Traversing,
		Settling,
		WaitingForScreenshot,
		WaitingForCsv,
		Finished
	};

	bool ParseConfig(FString& OutError);
	bool Tick(float DeltaSeconds);
	bool TryReadCorrectnessResult(FString& OutError);
	bool TryAcquireProductWorld(FString& OutError);
	bool ConfigureCapture(FString& OutError);
	bool BuildRoutes(FString& OutError);
	bool TickWarmup();
	void BeginRoute();
	void TickRoute(float DeltaSeconds);
	void TickSettlement();
	void TickScreenshot();
	void RestoreTourView();
	void SampleResidency(float DeltaSeconds);
	FVector RoutePosition(const FProjectWorldPerformanceRoute& Route, double Alpha) const;
	bool IsStreamingCompleted() const;
	bool RequestPlayableTourScreenshot(FString& OutError);
	void FinishFromMetrics();
	void EndCapture();
	void Finish(const FString& Status, const FString& ErrorCode, const FString& ErrorMessage);
	void WriteResult(const FString& Status, const FString& ErrorCode, const FString& ErrorMessage);
	void SetPhase(EPhase NewPhase);

	FString ResultPath;
	FString CorrectnessResultPath;
	FString RequestedCsvPath;
	FString RawSamplePath;
	FString ScreenshotPath;
	FString CorrectnessScreenshotPath;
	FString WrittenCsvPath;
	FString OperationId;
	FString RuntimeProfileId;
	FString RuntimeProfileHash;
	FString MachineProfileId;
	FString MapPackage;
	FString CorrectnessStatus;
	FString CorrectnessExecutable;
	FString CorrectnessEngineVersion;
	FString CorrectnessGpuAdapter;
	FString CorrectnessGpuDriver;
	FString CorrectnessRhi;
	FString CorrectnessContract;
	FString AcceptanceReason;
	FString PendingStatus;
	FString PendingErrorCode;
	FString PendingErrorMessage;
	FString TourCaptureIdentity;
	TWeakObjectPtr<UWorld> ProductWorld;
	TWeakObjectPtr<APlayerController> PlayerController;
	TWeakObjectPtr<ACharacter> PlayerCharacter;
	TWeakObjectPtr<ACameraActor> TourView;
	TWeakObjectPtr<AActor> PriorViewTarget;
	TSharedPtr<FProjectWorldPerformanceCollector> Collector;
	FProjectWorldPerformanceConsumerRegistration CollectorRegistration;
	TUniquePtr<FProjectWorldPlayableTourDriver> PlayableTourDriver;
	FProjectWorldPlayableTourResidency PlayableTourResidency;
	FProjectWorldPerformanceEnvelope PerformanceEnvelope;
	TArray<FProjectWorldPerformanceRoute> Routes;
	TMap<FGuid, uint8> PriorCellStates;
	FTSTicker::FDelegateHandle TickerHandle;
	TSharedFuture<FString> CsvWriteFuture;
	FVector CenterLocation = FVector::ZeroVector;
	FIntPoint CapturedResolution = FIntPoint::ZeroValue;
	EPhase Phase = EPhase::Finished;
	double GateStartedSeconds = 0.0;
	double PhaseStartedSeconds = 0.0;
	double CaptureReadySeconds = 0.0;
	double RouteStartedSeconds = 0.0;
	double SettlementStartedSeconds = 0.0;
	double LastMemorySampleSeconds = 0.0;
	double LastResidencySampleSeconds = 0.0;
	uint64 PeakProcessPhysicalBytes = 0;
	uint64 PeakGpuLocalBytes = 0;
	int32 CurrentRouteIndex = INDEX_NONE;
	int32 TotalStreamingFailures = 0;
	int32 TotalActivationTransitions = 0;
	int32 HighQualityLevel = INDEX_NONE;
	int32 StableReadyFrames = 0;
	bool bCsvCaptureStarted = false;
	bool bNativeSteadyRequested = false;
	bool bPlayableTourRequested = false;
	bool bPreciseCenterReturnRequested = false;

	/**
	 * Whether the measured operation requires gameplay interaction evidence.
	 *
	 * Mirrors the product-route gate's policy: required by default, omitted only when the
	 * operation explicitly declares itself non-interactive. A showcase territory with no
	 * gameplay-placement layer is otherwise unmeasurable by its own performance owner. The
	 * policy comes from the operation, never from the map or city.
	 */
	bool bRequireGameplayInteraction = true;
	bool bCorrectnessGameplayInteraction = false;
	bool bCorrectnessTerrainCollision = false;
	bool bCorrectnessRoadCollision = false;
	bool bCorrectnessBuildingCollision = false;
};
