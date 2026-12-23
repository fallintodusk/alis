// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "FirstPersonProjection.h"
#include "Camera/CameraTypes.h"
#include "SceneView.h"

namespace ProjectFirstPerson
{
inline FProjectFirstPersonProjection Measure(FMinimalViewInfo& Lens, FIntPoint Size, EAspectRatioAxisConstraint Constraint)
{
	// Before possession the camera's own lens describes the initial view.
	FSceneViewProjectionData View;
	if (Size.X > 0 && Size.Y > 0 && !Lens.bConstrainAspectRatio)
	{
		const FIntRect Rect(FIntPoint::ZeroValue, Size);
		View.SetViewRectangle(Rect);
		FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(Lens, Constraint, Rect, View);
	}
	else View.ProjectionMatrix = Lens.CalculateProjectionMatrix();

	const double HalfWidth = 1. / View.ProjectionMatrix.M[0][0];
	const double HalfHeight = 1. / View.ProjectionMatrix.M[1][1];
	// Reserve at least the square lens footprint to avoid moving the eye on ordinary resizes.
	const double Square = 2. * FMath::Square(FMath::Tan(FMath::DegreesToRadians(double(Lens.FOV) * .5)));
	const double Diagonal = FMath::Max(Square, HalfWidth * HalfWidth + HalfHeight * HalfHeight);
	const double Radius = Lens.GetFinalPerspectiveNearClipPlane() * FMath::Sqrt(1. + Diagonal);
	return { float(FMath::Atan(HalfHeight)), float(FMath::CeilToDouble(Radius)) };
}
}
