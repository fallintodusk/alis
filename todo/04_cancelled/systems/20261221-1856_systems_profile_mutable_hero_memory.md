# Profile Mutable working memory for the old Hero

Status: Cancelled on 2026-12-21. The workload was retired.

The April City17 investigation recorded about 240 MiB of pending demand
during Hero generation and raised the [working memory setting](../../../Config/DefaultEngine.ini#L22-L26)
to 256 MiB. The proposed Unreal Insights capture was conditional on further
pressure. That observation was never a measured worst-case peak.

In September, commit `849061ba60` removed the Mutable customization capability.
[Hero](../../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json#L38-L70)
uses fixed meshes and the [local body](../../../Plugins/Gameplay/ProjectSkeletalCapabilities/docs/architecture.md#L87-L94)
copies the retargeted pose. The old City17 sequence no longer exercises
that generation path. No new capture or budget adjustment was made.
