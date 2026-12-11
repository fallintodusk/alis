// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "CoreMinimal.h"

struct FVitalsActivity
{
	float MET_Idle = 1.3f;
	float MET_Walk = 2.5f;
	float MET_Jog = 6.0f;
	float MET_Sprint = 10.0f;
	float SpeedThreshold_Idle = 10.0f;
	float SpeedThreshold_Walk = 150.0f;
	float SpeedThreshold_Jog = 350.0f;
};

struct FVitalsMetabolism
{
	float CharacterWeightKg = 75.0f;
	float HydrationPerKcal = 0.001f;
	FVitalsActivity Activity;
};

struct FVitalsStaminaMovement
{
	float SprintDrainPerSec = 10.0f;
	float JogDrainPerSec = 5.0f;
	float BaseRegenPerSec = 6.67f;
};

struct FVitalsStaminaInteractions
{
	float Light = 2.0f;
	float Medium = 5.0f;
	float Heavy = 15.0f;
	float MinRequired = 5.0f;
};

struct FVitalsStaminaCombat
{
	float LightAttack = 10.0f;
	float HeavyAttack = 25.0f;
	float Dodge = 15.0f;
	float BlockPerSec = 5.0f;
};

struct FProjectVitalsDrainRates
{
	float DehydrationDrainPerSec;
	float StarvationDrainPerSec;
	float ExhaustionDrainPerSec;

	/** An engaged zero still suppresses regeneration when a critical need has zero configured drain. */
	PROJECTVITALS_API TOptional<float> GetDrain(float HydrationFraction, float CaloriesFraction, float FatigueFraction, float Seconds) const;
};

/** Published numeric tuning for vitals readouts. Spawn state and JSON loading are private to gameplay. */
struct FProjectVitalsTuning
{
	FVitalsMetabolism Metabolism;
	FVitalsStaminaMovement Movement;
	FVitalsStaminaInteractions Interactions;
	FVitalsStaminaCombat Combat;
	float ConditionRegenMultiplier;
	float BaseRegenDays;
	float BaseRegenPerSec;
	FProjectVitalsDrainRates DrainRates;
	float StarvationDays;
	float DehydrationDays;
	float ExhaustionDays;
	float HoursToExhaustion;
	float IdleCaloriesPerHour;
	float IdleHydrationPerHour;
	float FatigueGainPerHour;

	static PROJECTVITALS_API const FProjectVitalsTuning& Get();
};
