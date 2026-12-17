"""Base replay and effective World input are independent Matrix proofs."""
from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'tools'))

from World.EndToEndValidation.app import execution, validation
from World.EndToEndValidation.app.canonical_evidence import incremental_input, validate_profile_input
from World.EndToEndValidation.app.contracts import ValidationFailure, file_hash
from World.EndToEndValidation.app.immutable_canonical import selected_refinement_record


class CanonicalCoverageTests(unittest.TestCase):
    def setUp(self):
        scratch = ROOT / 'tmp/world/canonical_coverage_tests'
        scratch.mkdir(parents=True, exist_ok=True)
        temporary = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.settings = {'compiler_profile': 'city', 'compiler_profile_path': 'compiler.json',
                         'world_data_plugin': 'Fixture', 'source_profile': 'source',
                         'canonical_authority': True, 'expected_features': 1}
        self.base = self.make_result('base')
        archive = self.root / 'base.zip'
        with zipfile.ZipFile(archive, 'w') as bundle:
            for path in self.base.parent.rglob('*.json'):
                bundle.write(path, path.relative_to(self.base.parent))
        self.active = self.root / 'active.json'
        self.authority = {'authority_id': 'city:base', 'profile_id': 'city', 'inputs_hash': 'a' * 64,
                          'world_data_plugin': 'Fixture', 'compile_result_sha256': file_hash(self.base),
                          'bundle': {'path': archive.name, 'sha256': file_hash(archive)}}
        self.child = self.make_result('child', ('road', 'pier'), 2, refined=True)
        self.select(self.child)

    def make_result(self, directory, owners=('road', None), count=1, *, refined=False, inputs='a' * 64, offset=0):
        root = self.root / directory
        outputs = []

        def emit(relative, data):
            path = root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(json.dumps(data), encoding='utf-8')
            entry = {'kind': 'compiler_document', 'path': relative, 'sha256': file_hash(path), 'byte_size': path.stat().st_size}
            outputs.append(entry)
            return entry

        cells = []
        for index, owner in enumerate(owners):
            cell_id = str(index)
            entry = emit(f'canonical/cells/{index}.json', {'cell_id': cell_id,
                         'cell_x': index + offset, 'cell_y': 0, 'terrain_lineage': {'producer': inputs},
                         'terrain_artifact': {'path': f'terrain/{index}', 'dependencies': [inputs]},
                         'feature_artifact': {'path': f'features/{index}'},
                         'owned_feature_ids': [owner] if owner else [],
                         'referenced_feature_ids': ['pier'] if refined and index == 0 else []})
            cells.append({**entry, 'cell_id': cell_id})
            emit(f'canonical/features/{index}.json', {'features': [{'feature_id': owner}] if owner else []})
            emit(f'canonical/terrain/{index}.json', {'height': index})
        emit('canonical/coverage.json', {'profile_id': 'city', 'world_data_plugin': 'Fixture',
             'cells': cells, 'feature_count': count, 'semantic_hash': ('b' if refined else 'a') * 64})
        family = 'refinement' if refined else 'compile'
        result = {'status': 'accepted', 'operation': 'refine' if refined else 'compile', 'profile_id': 'city',
                  'schema_version': 1, 'inputs_hash': inputs, 'outputs': outputs,
                  'operation_id': directory, 'path_base': 'output_root', 'errors': [],
                  '$schema': f'https://alis.world/schemas/world-compiler/{family}-result-v1.json'}
        if refined:
            result['base_result_sha256'] = file_hash(self.base)
        path = root / (family + '_result.json')
        path.write_text(json.dumps(result), encoding='utf-8')
        return path

    def select(self, result):
        if result == self.base:
            self.authority.pop('selected_refinement', None)
        else:
            self.authority['selected_refinement'] = {'effective_identity': 'd' * 64,
                'inputs_hash': json.loads(result.read_bytes())['inputs_hash'],
                'result_sha256': file_hash(result), 'base_result_sha256': file_hash(self.base),
                'bundle': {'sha256': 'e' * 64}}
        self.active.write_text(json.dumps(self.authority), encoding='utf-8')
        self.record = {'realization_compile_result': str(result), 'realization_compile_result_sha256': file_hash(result),
            'canonical_authority': {'active_path': 'active.json', 'active_sha256': file_hash(self.active),
                'authority_id': 'city:base', 'inputs_hash': 'a' * 64, 'bundle_sha256': file_hash(self.root / 'base.zip'),
                'compile_result_sha256': file_hash(self.base), **selected_refinement_record(self.authority)}}

    def check(self):
        return validate_profile_input(self.root, self.settings, self.record, self.active, self.authority)

    def test_selected_count_uses_ownership_once_and_base_contract_still_binds(self):
        self.assertEqual(2, self.check()['effective_feature_count'])
        self.settings['expected_features'] = 2
        with self.assertRaises(ValidationFailure) as error:
            self.check()
        self.assertEqual('feature_count_mismatch', error.exception.code)

    def test_plain_base_and_same_count_refinement_keep_distinct_identity(self):
        self.select(self.base)
        self.assertEqual(1, self.check()['effective_feature_count'])
        self.select(self.make_result('equal', (None, 'pier'), refined=True))
        self.assertEqual(1, self.check()['effective_feature_count'])
        self.record.update(realization_compile_result=str(self.base), realization_compile_result_sha256=file_hash(self.base))
        with self.assertRaises(ValidationFailure):
            self.check()

    def test_fresh_and_incremental_match_the_base_before_reusing_selected_result(self):
        fresh = self.make_result('fresh', inputs='c' * 64)
        incremental = self.make_result('incremental', inputs='f' * 64)
        self.record.update(compile_first_root=str(fresh.parent), incremental_root=str(incremental.parent))
        self.assertTrue(self.check()['provenance_drift'])
        self.assertEqual(self.child, incremental_input(self.record))
        bad = self.make_result('bad', ('other', None))
        for key in ('compile_first_root', 'incremental_root'):
            with self.subTest(key=key), patch.dict(self.record, {key: str(bad.parent)}), self.assertRaises(ValidationFailure):
                self.check()
        self.select(self.base)
        self.record['incremental_root'] = str(incremental.parent)
        self.assertEqual(incremental, incremental_input(self.record))

    def test_fresh_compile_checks_artifact_bytes_and_coverage_semantics(self):
        fresh = self.make_result('fresh', inputs='c' * 64)
        self.record.update(compile_first_root=str(fresh.parent), incremental_root=str(self.base.parent))
        artifact = fresh.parent / 'canonical/features/0.json'
        original = artifact.read_bytes()
        artifact.write_bytes(b'changed')
        with self.assertRaises(ValidationFailure) as error:
            self.check()
        self.assertEqual('canonical_candidate_invalid', error.exception.code)
        self.assertEqual('base_output_changed', error.exception.details['reason'])
        artifact.write_bytes(original)
        coverage = fresh.parent / 'canonical/coverage.json'
        data = json.loads(coverage.read_bytes())
        data['semantic_hash'] = 'd' * 64
        coverage.write_text(json.dumps(data), encoding='utf-8')
        result = json.loads(fresh.read_bytes())
        next(entry for entry in result['outputs'] if entry['path'] == 'canonical/coverage.json')['sha256'] = file_hash(coverage)
        fresh.write_text(json.dumps(result), encoding='utf-8')
        with self.assertRaises(ValidationFailure) as error:
            self.check()
        self.assertEqual('canonical_candidate_mismatch', error.exception.code)

    def test_rehashed_cell_coordinate_change_is_not_provenance_drift(self):
        shifted = self.make_result('shifted', offset=1)
        self.record.update(compile_first_root=str(self.base.parent), incremental_root=str(shifted.parent))
        with self.assertRaises(ValidationFailure) as error:
            self.check()
        self.assertEqual('canonical_candidate_mismatch', error.exception.code)

    def test_changed_cell_bytes_refuse_both_replays_before_reusing_selected_result(self):
        fresh = self.make_result('fresh')
        incremental = self.make_result('incremental')
        self.record.update(compile_first_root=str(fresh.parent), incremental_root=str(incremental.parent))
        for candidate in (fresh, incremental):
            with self.subTest(path=candidate):
                cell = candidate.parent / 'canonical/cells/1.json'
                original = cell.read_bytes()
                cell.write_bytes(original + b' ')
                with self.assertRaises(ValidationFailure) as error:
                    self.check()
                self.assertEqual('base_output_changed', error.exception.details['reason'])
                cell.write_bytes(original)

    def test_rejected_incremental_compile_cannot_reuse_selected_result(self):
        incremental = self.make_result('incremental')
        self.record.update(compile_first_root=str(self.base.parent), incremental_root=str(incremental.parent))
        data = json.loads(incremental.read_bytes())
        data['status'] = 'rejected'
        incremental.write_text(json.dumps(data), encoding='utf-8')
        with self.assertRaises(ValidationFailure) as error:
            self.check()
        self.assertEqual('canonical_candidate_invalid', error.exception.code)

    def test_unreal_incremental_receipt_cannot_substitute_the_unrefined_base(self):
        selected = {'input_sha256': file_hash(self.child)}
        wrong = {'input_sha256': file_hash(self.base)}
        with (patch.object(validation, '_accepted', side_effect=[selected, selected, selected, wrong]),
              patch.object(validation, '_validate_manifest_lifecycle'), self.assertRaises(ValidationFailure) as error):
            validation._validate_realization(self.child, self.child, self.child, {}, {}, 1,
                incremental_path=self.base, realization_compile_result_sha256=file_hash(self.child),
                incremental_input_sha256=file_hash(incremental_input(self.record)))
        self.assertEqual('realization_compile_result_mismatch', error.exception.code)

    def test_wrong_total_or_duplicate_ownership_refuses_even_with_matching_hashes(self):
        for label, owners in (('count', ('road', None)), ('duplicate', ('road', 'road'))):
            self.select(self.make_result(label, owners, 2, refined=True))
            with self.subTest(case=label), self.assertRaises(ValidationFailure):
                self.check()

    def test_materialized_outputs_must_still_match_at_completion(self):
        for result in (self.base, self.child):
            self.select(result)
            self.check()
            for relative in ('coverage.json', 'cells/1.json', 'features/0.json', 'terrain/1.json'):
                path = result.parent / 'canonical' / relative
                original = path.read_bytes()
                changed = original.replace(b'{', b'[', 1)
                path.write_bytes(changed)
                with self.subTest(result=result.name, path=relative), self.assertRaises(ValidationFailure):
                    self.check()
                self.assertEqual(changed, path.read_bytes())
                path.write_bytes(original)

    def test_second_profile_refuses_before_world_lock_and_first_dispatch(self):
        profile = {'profiles': {'first': self.settings, 'other': {**self.settings, 'expected_features': 2}}}
        with (patch.object(execution, 'REPO_ROOT', self.root), patch.object(execution, '_powershell'),
              patch.object(execution, 'validate_against'), patch.object(execution, '_run') as native,
              patch.object(execution, '_world_data_roots', return_value=(self.root, self.root)),
              patch.object(execution, 'canonical_active_path', return_value=self.active),
              patch.object(execution, 'validate_canonical_authority', return_value=self.authority),
              patch.object(execution, 'materialize_canonical', return_value=self.child),
              patch.object(execution, '_content_mutation_lock', side_effect=AssertionError('late refusal')) as lock):
            for mode in ('canonical_authority', 'immutable_canonical'):
                with self.subTest(mode=mode):
                    with self.assertRaises(ValidationFailure) as error:
                        execution.execute(profile, mode, self.root, self.active, {}, mode)
                    self.assertEqual('feature_count_mismatch', error.exception.code)
            native.assert_not_called()
            lock.assert_not_called()
