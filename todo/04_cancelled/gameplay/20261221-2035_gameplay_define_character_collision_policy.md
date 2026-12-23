# Define character collision policy

**Cancelled 2026-12-21.** The remaining checks belong to existing investigations.

[DefinitionCharacter](../../../Plugins/Gameplay/ProjectCharacter/Source/ProjectCharacter/Private/DefinitionCharacter.cpp#L66-L111)
already sets a 23 cm radius and half-heights of 88 cm standing and 60 cm crouched.
The first-person camera and animation investigation now covers hand and arm
penetration. The building assembly route test plan compares player clearance
with navigation through the same openings.

The proposed 56 cm minimum lacks traversal evidence. No required route has
demonstrated a need for a squeeze mechanic. Revisit it only if a gameplay
scenario requires deliberate passage through a gap narrower than the character.
