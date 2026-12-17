"""Run independent World test modules in bounded processes, preserving discovery order."""
import argparse
from concurrent.futures import ProcessPoolExecutor
from io import StringIO
import os
from pathlib import Path
import sys
import time
import unittest


class _Result(unittest.TextTestResult):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.executed = []

    def startTest(self, test):
        self.executed.append(test.id())
        super().startTest(test)


def _run_module(suite):
    log = StringIO()
    result = unittest.TextTestRunner(stream=log, verbosity=2, resultclass=_Result, durations=3).run(suite)
    return result.executed, result.wasSuccessful(), log.getvalue()


def _cases(suite):
    for item in suite:
        if isinstance(item, unittest.TestSuite):
            yield from _cases(item)
        else:
            yield item


def run(owner):
    tests = Path(__file__).resolve().parents[1] / owner / "tests"
    compiler = owner == "CanonicalCompilation"
    workers = min(8 if compiler else 2, os.process_cpu_count() or 1)
    loader = unittest.TestLoader()
    suite = loader.discover(str(tests), top_level_dir=str(tests.parents[2]) if compiler else None)
    modules = [module for module in suite if module.countTestCases()]
    expected = [case.id() for module in modules for case in _cases(module)]
    if loader.errors or not expected:
        raise RuntimeError(loader.errors or f"No tests discovered for {owner}")
    if len(set(expected)) != len(expected):
        raise RuntimeError(f"Duplicate test IDs in {owner}")

    started = time.monotonic()
    executed = []
    passed = True
    # Archive validation disables nested pools. Its real two-city test needs the parent.
    pool_tests = {index for index, module in enumerate(modules)
                  if any(getattr(case, "requires_parent_process", False) for case in _cases(module))}

    def run_local():
        return {index: _run_module(modules[index]) for index in sorted(pool_tests)}

    local = run_local() if compiler else {}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        jobs = {index: pool.submit(_run_module, module) for index, module in enumerate(modules)
                if index not in pool_tests}
        if not compiler:
            local = run_local()
        for index in range(len(modules)):
            ids, success, log = local[index] if index in local else jobs[index].result()
            print(log, flush=True)
            executed.extend(ids)
            passed &= success
    print(f"Ran {len(executed)}/{len(expected)} {owner} tests in {time.monotonic() - started:.3f}s with {workers} workers")
    if executed != expected:
        print(f"{owner} execution differed from discovery", file=sys.stderr)
        return False
    return passed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("owner", choices=("CanonicalCompilation", "EndToEndValidation"))
    sys.exit(0 if run(parser.parse_args().owner) else 1)
