// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.
#pragma once

#include "Dom/JsonObject.h"
#include "ImageUtils.h"
#include "ImageCore.h"

namespace ClipMatrixHelpers
{
// On ClipMatrix_CleanMap the shirt and shaded jeans are darker than the floor shadow.
// Hands can cross the center. Check opening exposure separately with the projection.
inline bool InspectOwnerImage(const FString& Path, FJsonObject& Row)
{
	FImage Pixels;
	if (!FImageUtils::LoadImage(*Path, Pixels)) return false;
	int32 Width, Height;
	if ((FParse::Value(FCommandLine::Get(), TEXT("ResX="), Width) && Width != Pixels.SizeX)
		|| (FParse::Value(FCommandLine::Get(), TEXT("ResY="), Height) && Height != Pixels.SizeY)) return false;
	int32 Skin = 0, Shirt = 0, Count = 0, Lower = 0, Garment = 0;
	for (int32 Y = Pixels.SizeY / 5; Y < Pixels.SizeY; Y += 4)
	{
		for (int32 X = Pixels.SizeX * 4 / 10; X < Pixels.SizeX * 6 / 10; X += 4)
		{
			const auto C = Pixels.GetOnePixelLinear(X, Y);
			++Count;
			if (C.R > .18f && C.R > 1.22f * C.G && C.G > 1.17f * C.B) ++Skin;
			if (Y > Pixels.SizeY * .75f && FMath::Max3(C.R, C.G, C.B) < .027f) ++Shirt;
		}
	}
	// A moving crouch can put the entire shirt below the image and a single leg off center.
	for (int32 Y = Pixels.SizeY * 3 / 4; Y < Pixels.SizeY; Y += 4)
	{
		for (int32 X = Pixels.SizeX / 4; X < Pixels.SizeX * 3 / 4; X += 4)
		{
			const auto C = Pixels.GetOnePixelLinear(X, Y);
			++Lower;
			if (FMath::Max3(C.R, C.G, C.B) < .027f) ++Garment;
		}
	}
	Row.SetNumberField(TEXT("lowerPixels"), Lower);
	Row.SetNumberField(TEXT("lowerGarment"), Garment);
	Row.SetNumberField(TEXT("width"), Pixels.SizeX);
	Row.SetNumberField(TEXT("height"), Pixels.SizeY);
	Row.SetNumberField(TEXT("pixels"), Count);
	Row.SetNumberField(TEXT("centralSkin"), Skin);
	Row.SetNumberField(TEXT("lowerShirt"), Shirt);
	return Count && Lower && (Shirt >= Count * .015f || Garment >= Lower * .05f);
}
}
