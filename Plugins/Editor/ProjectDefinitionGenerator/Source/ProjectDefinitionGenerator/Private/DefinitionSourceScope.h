#pragma once
class UDefinitionGeneratorSubsystem;

// Nested writer and validation calls share one freshly validated source batch.
class FDefinitionSourceScope
{
public:
	explicit FDefinitionSourceScope(UDefinitionGeneratorSubsystem& InGenerator);
	~FDefinitionSourceScope();
	FDefinitionSourceScope(const FDefinitionSourceScope&) = delete;
	FDefinitionSourceScope& operator=(const FDefinitionSourceScope&) = delete;
private:
	UDefinitionGeneratorSubsystem& Generator;
};
