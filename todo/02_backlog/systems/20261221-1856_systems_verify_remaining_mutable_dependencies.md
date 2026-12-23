# Verify remaining Mutable dependencies after the fixed Hero migration

Status: Backlog. Source and package review on 2026-12-21 identified a removal
candidate. Asset dependencies and behavior without the plugin remain unverified.

## Evidence

- [ProjectCharacter](../../../Plugins/Gameplay/ProjectCharacter/ProjectCharacter.uplugin#L23-L31)
  enables Engine Mutable. Its [module rules](../../../Plugins/Gameplay/ProjectCharacter/Source/ProjectCharacter/ProjectCharacter.Build.cs)
  have no direct Mutable module dependency. [MutableSample](../../../Alis.uproject#L169-L172)
  is disabled separately. The [Shipping audit](../../../scripts/ue/package/inspect_iostore.ps1#L175-L178)
  checks for the sample and `CO_Character`, so a clean audit can still include
  the engine plugin.
- The local Win64 Shipping receipt lists Mutable. The 3.0.0 staging manifest
  (`Manifest_UFSFiles_Win64.txt`) lists its engine descriptor, project
  [Mutable config](../../../Config/DefaultMutable.ini) and fixed Hero assets.
  It lists neither `COI_Hero` nor the sample. This establishes packaging,
  not runtime generation or a measured performance cost.
- **Full checkout only.** A string scan of 85 packages under ProjectCharacter,
  ProjectSkeletalCapabilities and ProjectObject's Human content found two leads
  under `Plugins/Resources/ProjectObject/Content/Human/Hero/`.
  `COI_Hero.uasset` names `/Script/CustomizableObject` and the sample character.
  The material `FixedAll/MI_HeroFixed_Body_h3684909043.uasset`
  contains a sample skeleton path in embedded text. Neither string proves
  that loading [Hero](../../../Plugins/Resources/ProjectObject/Content/Human/Hero/Hero.json#L38-L70)
  requires the sample.

## Remaining checks

- [ ] Use the Asset Registry to check incoming and outgoing references for
  both leads, including editor-only dependencies. Identify any supported
  consumer before changing the plugin declaration or retiring assets.
- [ ] In an isolated build, remove only confirmed unused dependencies and
  [Mutable settings](../../../Config/DefaultEngine.ini#L11-L26). Preserve
  independent groom support. Reconcile the full-checkout editor comment
  in `Config/DefaultEditor.ini` (lines 181-185)
  and [character documentation](../../../Plugins/Gameplay/ProjectCharacter/docs/design.md#L87-L96)
  with the verified owners.
- [ ] Compare affected target receipts and clean Shipping package contents.
  Verify editor asset loading, [character parity](../../../docs/testing/character_parity.md)
  and packaged character appearance and movement. Keep any required dependency
  and record its consumer. Report measured package changes separately from
  runtime performance.
