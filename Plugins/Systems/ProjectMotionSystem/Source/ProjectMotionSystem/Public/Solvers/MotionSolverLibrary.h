#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MotionSolverLibrary.generated.h"

/**
 * Spring damping for kinematic motion.
 */
UCLASS()
class PROJECTMOTIONSYSTEM_API UMotionSolverLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Spring-damper smoothing for floats.
	 * @param Current Current value
	 * @param Target Target value
	 * @param Velocity Current velocity (modified)
	 * @param DeltaTime Frame delta time
	 * @param Stiffness Spring stiffness
	 * @param Damping Unit-mass damping coefficient. Critical damping is 2 * sqrt(Stiffness).
	 * @return Smoothed value
	 */
	UFUNCTION(BlueprintCallable, Category = "Motion|Solvers")
	static float SpringDamperFloat(float Current, float Target, UPARAM(ref) float& Velocity, float DeltaTime, float Stiffness = 100.0f, float Damping = 10.0f);
};
