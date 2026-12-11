// Copyright ALIS. All Rights Reserved.
// License terms: see repository root LICENSE.

#pragma once

#include "Templates/Function.h"

class FAutomationTestBase;
class UWorld;

namespace ProjectUIAutomation
{
    bool RunInPlayWorld(FAutomationTestBase& Test, TFunction<bool(UWorld*)> Run);
}
