"""Bound CPU work on already authenticated feature bytes to one archive read."""
from collections import deque
from concurrent.futures import ProcessPoolExecutor
from concurrent.futures.process import BrokenProcessPool
from contextlib import contextmanager
import json
import multiprocessing
import os
from pathlib import Path

from World.SourceIngestion.api import IngestionError
from .contracts import CompilerError, validate_document


def validate_base(payload: bytes, path: str) -> None:
    validate_document(json.loads(payload), Path(path))


def worker_count(entries: list[dict]) -> int:
    if multiprocessing.parent_process() is not None:
        return 1
    sizes = [item['byte_size'] for item in entries if item['path'].startswith('canonical/features/')]
    # Amortize interpreter startup and bound the queue even for unusually large cells.
    return max(1, min(16, os.process_cpu_count() or 1, len(sizes), sum(sizes) // (8 << 20),
                      (256 << 20) // max(1, max(sizes, default=0))))


def _check(validator, payload, path):
    try:
        validator(payload, path)
    except (CompilerError, IngestionError) as error:
        # Both exceptions require constructor arguments absent from Exception.args.
        return type(error), error.code, str(error), error.details
    return None


@contextmanager
def feature_batch(validator, workers: int):
    """Keep the original ZIP reader and report validation failures in entry order."""
    if workers <= 1:
        yield validator
        return
    pending = deque()

    def receive():
        try:
            failure = pending.popleft().result()
        except Exception:
            pending.clear()
            raise
        if failure is not None:
            pending.clear()
            error, code, message, details = failure
            raise error(code, message, **details)

    try:
        with ProcessPoolExecutor(max_workers=workers) as pool:
            def submit(payload, path):
                if len(pending) >= workers * 2:
                    receive()
                pending.append(pool.submit(_check, validator, payload, path))

            try:
                yield submit
            except Exception:
                # Earlier queued errors take precedence over a later read or digest failure.
                while pending:
                    receive()
                raise
            while pending:
                receive()
    except BrokenProcessPool as error:
        raise CompilerError('feature_worker_failed', 'Feature validation process terminated') from error
