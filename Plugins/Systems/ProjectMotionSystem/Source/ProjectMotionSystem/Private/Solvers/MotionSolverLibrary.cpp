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
