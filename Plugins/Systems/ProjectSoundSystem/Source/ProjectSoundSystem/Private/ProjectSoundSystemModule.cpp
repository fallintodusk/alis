// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#include "ProjectSoundSystemModule.h"
#include "MetasoundFrontendModuleRegistrationMacros.h"

METASOUND_IMPLEMENT_MODULE_REGISTRATION_LIST

DEFINE_LOG_CATEGORY_STATIC(LogProjectSoundSystem, Log, All);

IMPLEMENT_MODULE(FProjectSoundSystemModule, ProjectSoundSystem)

void FProjectSoundSystemModule::StartupModule()
{
	METASOUND_REGISTER_ITEMS_IN_MODULE
	UE_LOG(LogProjectSoundSystem, Log, TEXT("ProjectSoundSystem module startup"));
}

void FProjectSoundSystemModule::ShutdownModule()
{
	METASOUND_UNREGISTER_ITEMS_IN_MODULE
	UE_LOG(LogProjectSoundSystem, Log, TEXT("ProjectSoundSystem module shutdown"));
}
