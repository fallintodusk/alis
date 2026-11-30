# ProjectVFXSystem pitfalls

## Blocked launch paths can delay the next passage

**Symptom.** An initial flock crosses the view, followed by a long stretch
without birds, especially around buildings.

**Root cause.** An obstructed launch used the same delay as a completed pass.

**Fix.** Retry after a short delay and start the regular cadence once a
launch succeeds.

**File.** [Passage actor](../Source/ProjectVFXSystem/Private/ProjectAmbientPassageActor.cpp).

**Regression.** `Project.VFX.Integration.BirdPassageLifecycle` measures
repeat activation in both saved city experiences.
