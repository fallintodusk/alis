# Verify World source recovery

**Backlog.** The retention tests cover temporary files. Real recovery,
storage independence and access still need evidence.

- [ ] **Recover the original Kazan map if available.** On 2026-12-21 the
  [Volga extract dated 2026-08-02](../../../Plugins/World/ProjectWorldData/Data/Profiles/SourceIngestion/kazan_territory_v1.source.json#L41-L53)
  was missing from its expected location in the cache and both archives.
  Check authorized backups against the pinned size and hashes. If found,
  replay ingestion and compilation in isolation and compare with the accepted
  city. Otherwise record the missing input and retain the accepted baseline.
- [ ] **Demonstrate independent storage.** Document which physical failure
  can take each copy offline and whether either depends on the same device
  or storage service. Verify the replica is included in a real backup.
  Separate paths or disk numbers alone cannot establish recoverability.
- [ ] **Restore as an authorized developer.** Follow the [retention contract](../../../tools/World/SourceIngestion/retention/README.md#storage-and-recovery)
  using an actual backup of a permitted retained source in isolation.
  Simulate loss of the cache and primary without deleting either. Disable
  provider downloads. Verify the pinned bytes and hashes, replay acquisition
  and reject a corrupt copy without changing accepted data. Record the
  access prerequisites, procedure and outcome without private paths.
- [ ] **Check rights before sharing.** Verify permitted users, distribution
  terms, attribution and provenance per source. Obtain separate authorization
  before any external upload or access change. If sharing is restricted,
  record the permitted recovery route and unresolved access limitations.
- [ ] **Review any replacement separately.** If the original is unavailable
  and a replacement is proposed, record the new identity, rights and changes
  in an isolated candidate. Require explicit review and full affected
  [source, canonical and World acceptance](../../../docs/testing/world_pipeline_layers.md#L115-L129)
  before adopting it. A World-only run cannot qualify a changed source.

The [existing Kazan world remains usable](../../../docs/testing/world_pipeline_layers.md#L121-L126).
A newer map can support a new comparison but cannot reproduce the original input.
