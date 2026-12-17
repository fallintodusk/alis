from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import unittest
from unittest.mock import patch

import run_suite


class WorldSuiteTests(unittest.TestCase):
    def test_worker_failure_incomplete_execution_and_empty_discovery_refuse(self):
        case = unittest.FunctionTestCase(lambda: None)
        module = unittest.TestSuite([case])
        with patch.object(run_suite.unittest, "TestLoader") as loader, \
                patch.object(run_suite, "ProcessPoolExecutor") as executor, \
                redirect_stdout(StringIO()), redirect_stderr(StringIO()):
            loader.return_value.errors = []
            loader.return_value.discover.return_value = unittest.TestSuite([module])
            report = executor.return_value.__enter__.return_value.submit.return_value.result
            for ids, success in (([case.id()], False), ([], True), (["wrong"], True)):
                report.return_value = ids, success, "worker"
                self.assertFalse(run_suite.run("CanonicalCompilation"))
            loader.return_value.discover.return_value = unittest.TestSuite([module, module])
            with self.assertRaisesRegex(RuntimeError, "Duplicate"):
                run_suite.run("EndToEndValidation")
            loader.return_value.discover.return_value = unittest.TestSuite()
            with self.assertRaisesRegex(RuntimeError, "No tests"):
                run_suite.run("CanonicalCompilation")

    def test_validation_dispatches_independent_modules_before_parent_work(self):
        def ordinary():
            pass

        with patch.object(run_suite.unittest, "TestLoader") as loader, \
                patch.object(run_suite, "ProcessPoolExecutor") as executor, redirect_stdout(StringIO()):
            submit = executor.return_value.__enter__.return_value.submit
            parent = unittest.FunctionTestCase(lambda: self.assertEqual(1, submit.call_count))
            parent.requires_parent_process = True
            other = unittest.FunctionTestCase(ordinary)
            loader.return_value.errors = []
            loader.return_value.discover.return_value = unittest.TestSuite([
                unittest.TestSuite([parent]), unittest.TestSuite([other])])
            submit.return_value.result.return_value = [other.id()], True, "worker"
            self.assertTrue(run_suite.run("EndToEndValidation"))
