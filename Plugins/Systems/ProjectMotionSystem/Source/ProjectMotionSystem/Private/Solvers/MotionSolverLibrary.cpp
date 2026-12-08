#include "Solvers/MotionSolverLibrary.h"

float UMotionSolverLibrary::SpringDamperFloat(float Current, float Target, float& Velocity, float DeltaTime, float Stiffness, float Damping)
{
	if (DeltaTime <= 0.0f)
	{
		return Current;
	}
	if (Stiffness <= 0.0f)
	{
		if (Damping <= UE_SMALL_NUMBER)
		{
			return Current + Velocity * DeltaTime;
		}
		const float InitialVelocity = Velocity;
		Velocity *= FMath::Exp(-Damping * DeltaTime);
		return Current + (InitialVelocity - Velocity) / Damping;
	}

	// Authored values are unit-mass force coefficients. UE takes cycles per second and damping ratio.
	const float AngularFrequency = FMath::Sqrt(Stiffness);
	FMath::SpringDamper(Current, Velocity, Target, 0.0f, DeltaTime,
		AngularFrequency / UE_TWO_PI, FMath::Max(Damping, 0.0f) / (2.0f * AngularFrequency));
	return Current;
}

FVector UMotionSolverLibrary::SpringDamperVector(const FVector& Current, const FVector& Target, FVector& Velocity, float DeltaTime, float Stiffness, float Damping)
{
	// TODO: Implement spring-damper for vectors
	const FVector Delta = Current - Target;
	const FVector Acceleration = -Stiffness * Delta - Damping * Velocity;
	Velocity += Acceleration * DeltaTime;
	return Current + Velocity * DeltaTime;
}

bool UMotionSolverLibrary::SolveTwoBoneIK(const FVector& RootPos, const FVector& TargetPos, float UpperLength, float LowerLength, FVector& OutMidPos)
{
	// TODO: Implement two-bone IK solver
	// Basic law of cosines approach
	OutMidPos = FMath::Lerp(RootPos, TargetPos, 0.5f);
	return true;
}
