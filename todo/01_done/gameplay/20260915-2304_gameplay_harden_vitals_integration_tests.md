# Harden vitals integration tests

**Done - 2026-12-21.** Existing gameplay, UI and packaged evidence covers
the integration review. No new test or runtime change was needed at closure.

## Evidence

- On 2026-12-09, six `ProjectIntegrationTests.Gameplay.Vitals` tests passed
  across [configuration loading](../../../Plugins/Gameplay/ProjectVitals/Source/ProjectVitals/Private/Tests/ProjectVitalsConfigTest.cpp)
  and [state transitions, tags and debuff lifecycle](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ProjectVitalsIntegrationTest.cpp#L275-L467).
- Six `ProjectIntegrationTests.UI.Vitals` tests passed the same day. They cover
  [definitions and layouts](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ProjectVitalsIntegrationTest.cpp#L109-L274),
  [tag priority, pawn changes and shared HUD/panel bindings](../../../Plugins/Test/ProjectIntegrationTests/Source/ProjectIntegrationTests/Private/Integration/ProjectVitalsIntegrationTest.cpp#L468-L640)
  and [condition rate text](../../../Plugins/UI/ProjectVitalsUI/Source/ProjectVitalsUI/Private/MVVM/VitalsViewModel.cpp#L490).
- The 2026-08-28 Kazan Survival Shipping success run at `0c2cc6d2fe`
  recorded hydration rising from 3.33% to 28.28% after drinking water.
  The [packaged check](../../../scripts/ue/gameplay/test/run_kazan_survival_proof.ps1#L223-L230)
  requires water use and hydration above 20%.

The Shipping screenshot shows the condition bar and a warning icon. It
does not establish a visible before-and-after hydration change or verify
the December UI changes in Shipping. No HUD defect was identified in this review.
