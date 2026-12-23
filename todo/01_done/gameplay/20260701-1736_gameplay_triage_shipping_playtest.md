# Triage the June Shipping playtest

**Done - triage only, 2026-12-21.** The [original playtest](https://github.com/fallintodusk/alis/blob/e39c14fa5dfd0ff12bd115f48ffce1645920f3fd/todo/02_backlog/gameplay/30.06.26_playtest_report.md)
contains the landmarks and comparison entrance. Its reports remain
historical observations until checked on a current package.

| Report | Follow-up owner |
|---|---|
| A, C - falls and blocked open doors | City17 reconstruction retains the P0 and P1 checks on the supported apartment and generated replacement. |
| B, H - see-through surfaces and hand trails | Current first-person camera and animation investigation. City17 owns confirmed gaps between building parts. |
| D - apparent one-shot death | Combat and damage investigation separates weapon hits, hazards and balance. |
| E - Escape | Shared menu implemented. City17 retains the original route check. |
| F, G - small bathroom door and loot | City17 scenario design evaluates purpose, supplies and quest dependencies. |

The [Escape binding](../../../Plugins/Gameplay/ProjectSinglePlay/Source/ProjectSinglePlayClient/Private/SinglePlayController.cpp#L556-L562)
and [packaged tour](../../../Plugins/World/ProjectWorld/Source/ProjectWorld/Private/Presentation/ProjectWorldPlayableTourDriver.cpp#L225-L276)
cover pause and resume. The accepted 3.0.0 Shipping water runs for Kazan
and Manhattan at `b9198565c8` both recorded `pause_menu_opened` and
`pause_menu_closed`. Neither exercised the apartment or return to main menu.
No defect was closed solely because a later release shipped.
