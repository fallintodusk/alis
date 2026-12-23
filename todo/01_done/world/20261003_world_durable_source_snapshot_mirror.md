# Retain and recover verified World source snapshots

**Done for SourceIngestion.** The implementation protects newly accepted
provider files against loss of the disposable cache. It cannot restore a file
that was never retained.

## What shipped in the source tools

- [Snapshot storage](../../../tools/World/SourceIngestion/retention/app/storage.py#L13-L95)
  keeps two verified copies outside the checkout. It checks the pinned size
  and hashes, locks each object and verifies staged bytes before replacement.
- [Acquisition](../../../tools/World/SourceIngestion/app/acquisition.py#L88-L109)
  tries the archives before the provider when a cached file is missing.
  A valid replica can restore the cache and repair a corrupt primary.
- [Ingestion](../../../tools/World/SourceIngestion/app/cli.py#L197-L230)
  requires both verified copies before publishing a successful provider result.
  A failed retry preserves the prior accepted result.

## Verification on 2026-12-21

All nine [retention tests](../../../tools/World/SourceIngestion/tests/test_retention.py)
passed. The offline recovery case used a missing cache, a corrupt primary and
a valid replica. Other cases covered missing storage, overlapping paths,
unreadable inputs and failure before publication.

```powershell
$env:PYTHONPATH = "tools"
python -B -m unittest -v World.SourceIngestion.tests.test_retention
```

The configured [archive roots](../../../tools/World/SourceIngestion/retention/README.md#storage-and-recovery)
were on separate Windows disks. The tests used temporary files. Restoring a
real backup and replaying the original Kazan input remain unverified.
