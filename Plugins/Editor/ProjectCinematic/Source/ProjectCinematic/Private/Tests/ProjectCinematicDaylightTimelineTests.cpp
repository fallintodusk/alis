// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#if WITH_DEV_AUTOMATION_TESTS

#include "ProjectCinematicDaylightSetting.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectCinematicDaylightTimelineTest,
	"Project.Cinematic.Daylight.Timeline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectCinematicDaylightTimelineTest::RunTest(const FString&)
{
	const auto Advance = &UProjectCinematicDaylightSetting::GetDaylightAdvance;
	TestEqual(TEXT("Warm-up holds the starting instant"), Advance(-1, 30.0, 90.0, 2.0, 20.0), 0.0);
	TestEqual(TEXT("Lead-in holds the starting instant"), Advance(59, 30.0, 90.0, 2.0, 20.0), 0.0);
	TestEqual(TEXT("Ten playback seconds advance fifteen civil minutes"), Advance(360, 30.0, 90.0, 2.0, 20.0), 900.0);
	TestEqual(TEXT("Tail holds at the scene's final instant"), Advance(700, 30.0, 90.0, 2.0, 20.0), 1800.0);
	TestEqual(TEXT("Fixed clock holds through the entire take"), Advance(700, 30.0, 0.0, 0.0, 0.0), 0.0);
	return true;
}

REGISTER_SIMPLE_AUTOMATION_TEST_TAGS(FProjectCinematicDaylightTimelineTest,
	"Project.Cinematic.Daylight.Timeline", "[Fast][Unit][Cinematic]")

#endif
