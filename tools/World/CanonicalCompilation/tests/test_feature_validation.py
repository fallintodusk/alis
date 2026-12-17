import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from ..app import contracts
from ..refinement.app.authority import _validate_payload


class FeatureValidationTests(unittest.TestCase):
    requires_parent_process = True

    def test_worker_budget_respects_size_cpu_and_nested_execution(self):
        from ..app import feature_validation as batch

        entries = [{'path': f'canonical/features/{i}.json', 'byte_size': 2 << 20} for i in range(100)]
        self.assertEqual(1, batch.worker_count(entries[:2]))
        with patch.object(batch.os, 'process_cpu_count', return_value=8):
            self.assertEqual(8, batch.worker_count(entries))
            with patch.object(batch.multiprocessing, 'parent_process', return_value=object()):
                self.assertEqual(1, batch.worker_count(entries))
            entries[0]['byte_size'] = 512 << 20
            self.assertEqual(1, batch.worker_count(entries))

    def test_earlier_worker_error_wins_over_later_digest_failure(self):
        from ..app.feature_validation import feature_batch, validate_base

        with self.assertRaises(contracts.CompilerError) as caught:
            with feature_batch(validate_base, 2) as submit:
                submit(b'{}', 'first.json')
                raise contracts.CompilerError('later', 'Later hash mismatch')
        self.assertEqual('contract_violation', caught.exception.code)

    def test_relative_schema_checks_follow_bytes_and_still_validate_each_document(self):
        with tempfile.TemporaryDirectory() as scratch:
            path = Path(scratch) / 'data.json'
            schema = path.with_name('schema.json')
            value = {'$schema': schema.name, 'value': 1}
            contract = {'properties': {'value': {'const': 1}}}
            schema.write_text(json.dumps(contract))
            contracts.schema_registry()
            validator = contracts.jsonschema.validators.validator_for(contract)
            with patch.object(validator, 'check_schema', wraps=validator.check_schema) as check:
                contracts.validate_document(value, path)
                with self.assertRaises(contracts.CompilerError):
                    contracts.validate_document(dict(value, value=2), path)
                self.assertLessEqual(check.call_count, 1)
            schema.write_text(json.dumps(contract).replace('1', '2'))
            with self.assertRaises(contracts.CompilerError):
                contracts.validate_document(value, path)
            schema.unlink()
            with self.assertRaises(contracts.CompilerError):
                contracts.validate_document(value, path)

    def test_workers_preserve_first_failure_and_strict_child_rules(self):
        from ..app.feature_validation import feature_batch, validate_base

        for validator, payload in ((validate_base, b'{}'), (_validate_payload, b'{"a":1e999}')):
            def failure(workers):
                with self.assertRaises(contracts.CompilerError) as caught:
                    with feature_batch(validator, workers) as submit:
                        submit(payload, 'canonical/features/first.json')
                        submit(b'{}', 'canonical/features/second.json')
                error = caught.exception
                return error.code, str(error), error.details

            with self.subTest(validator=validator.__name__):
                serial = failure(1)
                self.assertEqual('canonical/features/first.json', Path(serial[2]['path']).as_posix())
                self.assertEqual(serial, failure(2))
