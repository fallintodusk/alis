#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace ProjectMeshResources
{
    // Reads the accepted package and its build identity. Call once at kit admission.
    PROJECTMESHEDITOR_API bool Resolve(FStringView Id, UStaticMesh*& Mesh, FString& Revision, FString& Error);
}
