# Clarify what resource generation receipts verify

Status: Backlog.

The [surface](../../../Plugins/Resources/ProjectMaterial/Source/ProjectMaterialEditor/Private/ProjectMaterialSurfaceGenerateCommandlet.cpp#L63),
[texture](../../../Plugins/Resources/ProjectTexture/Source/ProjectTextureEditor/Private/ProjectTextureGenerateCommandlet.cpp#L62)
and [mesh](../../../Plugins/Resources/ProjectMesh/Source/ProjectMeshEditor/Private/ProjectMeshGenerateCommandlet.cpp#L56)
commandlets write `authentication_sha256`. The [host](../../../scripts/ue/material/run_material_generation.ps1#L350-L365)
checks a consistency digest of operation, status, manifest digest and counts.
The [host summary](../../../scripts/ue/material/run_material_generation.ps1#L190)
already uses `receipt_sha256` for the whole commandlet receipt.

- Choose a distinct name such as `result_fields_sha256`. Update all writers,
  the host, diagnostics and [recovery fixtures](../../../scripts/ue/material/test/material_host_recovery.Tests.ps1)
  together. Preserve the separate full-file digest and operation ID checks.
- Verify accepted runs in all three domains. Reject wrong operation IDs,
  inconsistent fields, missing digests and failed commandlets. Check that
  refusal preserves the last accepted output and manifests.
- Keep the [recovery writer](../../../scripts/ue/material/material_host_recovery.ps1)
  local unless a consumer requires identical serialized bytes across hosts.
  [Outer recovery](../../../scripts/ue/generated_content/generated_content_outer_recovery.ps1#L135-L175)
  reads receipt fields. Rollback checks compare snapshot trees. No shared byte-level contract
  was identified for the host summary, rollback receipt or journal.
