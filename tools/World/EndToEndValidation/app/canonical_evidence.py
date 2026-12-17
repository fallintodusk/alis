"""Bind replay to the promoted base and World consumption to the selected result."""
from __future__ import annotations

from collections.abc import Iterator
from pathlib import Path
import zipfile

from World.CanonicalCompilation.api import CanonicalCompilationError, accepted_base, validate_materialized

from .contracts import ValidationFailure, canonical_hash, file_hash, read_json
from .immutable_canonical import selected_refinement_record


COVERAGE = 'canonical/coverage.json'


def authority_record(repo: Path, active: Path, authority: dict) -> dict:
    return {
        'active_path': active.relative_to(repo).as_posix(),
        'active_sha256': file_hash(active),
        'authority_id': authority['authority_id'],
        'inputs_hash': authority['inputs_hash'],
        'bundle_sha256': authority['bundle']['sha256'],
        'compile_result_sha256': authority['compile_result_sha256'],
        **selected_refinement_record(authority),
    }


def validate_matrix_authority(repo: Path, record: dict, active: Path, authority: dict, materialized: Path) -> None:
    expected = authority_record(repo, active, authority)
    selected = expected.get('selected_refinement')
    result_hash = selected['result_sha256'] if selected else expected['compile_result_sha256']
    if (record.get('canonical_authority') != expected or
            record.get('realization_compile_result_sha256') != result_hash or file_hash(materialized) != result_hash):
        raise ValidationFailure('matrix_canonical_authority_stale',
                                'Matrix evidence does not identify the current canonical authority')


def validate_base_count(coverage: dict, settings: dict) -> None:
    actual = coverage.get('feature_count')
    if type(actual) is not int or actual != settings['expected_features']:
        raise ValidationFailure('feature_count_mismatch', 'Base compile feature count differs from the profile',
                                profile=settings.get('compiler_profile'), expected=settings['expected_features'], actual=actual)


def _coverage(root: Path | zipfile.Path, result: dict) -> dict:
    path = root / COVERAGE
    hashes = [entry['sha256'] for entry in result['outputs'] if entry['path'] == COVERAGE]
    if hashes != [file_hash(path)]:
        raise ValidationFailure('canonical_coverage_changed', 'Coverage differs from the selected output inventory')
    return read_json(path)


def _cells(root: Path | zipfile.Path, result: dict, coverage: dict) -> Iterator[tuple[str, dict]]:
    cells = {entry['path']: entry['sha256'] for entry in result['outputs'] if entry['path'].startswith('canonical/cells/')}
    for descriptor in coverage['cells']:
        relative = descriptor['path']
        path = root / relative
        if cells.pop(relative, None) != descriptor['sha256'] or file_hash(path) != descriptor['sha256']:
            raise ValidationFailure('canonical_cell_changed', 'Cell differs from its result', path=relative)
        cell = read_json(path)
        if cell['cell_id'] != descriptor['cell_id']:
            raise ValidationFailure('canonical_cell_changed', 'Cell identity differs from its coverage', path=relative)
        yield relative, cell
    if cells:
        raise ValidationFailure('canonical_cell_changed', 'Output cells are absent from coverage', paths=sorted(cells))


def _effective_count(result_path: Path, settings: dict, authority: dict) -> int:
    try:
        result = validate_materialized(result_path, authority)
    except CanonicalCompilationError as error:
        raise ValidationFailure('canonical_materialization_invalid', 'Selected World input failed verification',
                                reason=error.code, details=error.details) from error
    coverage = _coverage(result_path.parent, result)
    owned = set()
    for relative, cell in _cells(result_path.parent, result, coverage):
        ids = cell['owned_feature_ids']
        before = len(owned)
        owned.update(ids)
        if len(owned) != before + len(ids):
            raise ValidationFailure('duplicate_identity', 'An effective feature has multiple owners', path=relative)
    if (type(coverage['feature_count']) is not int or coverage['profile_id'] != settings['compiler_profile'] or
            coverage['world_data_plugin'] != settings['world_data_plugin'] or len(owned) != coverage['feature_count']):
        raise ValidationFailure('effective_coverage_mismatch', 'Selected coverage differs from its owning cells',
                                profile=settings['compiler_profile'], declared=coverage['feature_count'], owned=len(owned))
    return len(owned)


def _cell_semantics(cell: dict) -> str:
    # Compiler and source identities can drift while the serialized World inputs stay identical.
    fields = {key: value for key, value in cell.items() if key not in ('terrain_lineage', 'feature_lineage')}
    for key in ('terrain_artifact', 'feature_artifact'):
        fields[key] = {field: value for field, value in cell[key].items() if field != 'dependencies'}
    return canonical_hash(fields)


def _semantic_contract(root: Path | zipfile.Path, coverage: dict, result: dict) -> dict:
    keys = ('profile_id', 'world_data_plugin', 'engine_georeference_origin', 'algorithm_version',
            'grid_id', 'grid', 'area_fingerprints', 'feature_count', 'rejected_feature_count', 'semantic_hash')
    return {
        **{key: coverage.get(key) for key in keys},
        'cells': {path: _cell_semantics(cell) for path, cell in _cells(root, result, coverage)},
        'artifacts': sorted((entry['path'], entry['sha256']) for entry in result['outputs']
                            if entry['path'].startswith(('canonical/terrain/', 'canonical/features/'))),
    }


def incremental_input(record: dict) -> Path:
    # A semantically identical base rebuild retains the selected child.
    if (record.get("canonical_authority") or {}).get("selected_refinement"):
        return Path(record["realization_compile_result"])
    return Path(record["incremental_root"]) / "compile_result.json"


def validate_candidate(root: Path, base_contract: dict) -> str:
    try:
        _, candidate = accepted_base(root / 'compile_result.json')
    except CanonicalCompilationError as error:
        raise ValidationFailure('canonical_candidate_invalid', 'Compiler rejected the replay output',
                                root=str(root), reason=error.code, details=error.details) from error
    coverage = _coverage(root, candidate)
    if candidate['profile_id'] != base_contract['profile_id'] or not candidate['inputs_hash']:
        raise ValidationFailure('canonical_candidate_invalid', 'Compile receipt differs from its coverage', path=str(root))
    contract = _semantic_contract(root, coverage, candidate)
    if contract != base_contract:
        raise ValidationFailure('canonical_candidate_mismatch', 'Fresh compile semantics differ from the promoted base',
                                path=str(root))
    return candidate['inputs_hash']


def validate_profile_input(repo: Path, settings: dict, record: dict, active: Path, authority: dict) -> dict:
    """Use the compiler-authenticated archive for the base, even when World consumes a child."""
    result_path = Path(record['realization_compile_result'])
    validate_matrix_authority(repo, record, active, authority, result_path)
    with zipfile.ZipFile(active.parent / authority['bundle']['path']) as bundle:
        root = zipfile.Path(bundle)
        result = root / 'compile_result.json'
        if file_hash(result) != authority['compile_result_sha256']:
            raise ValidationFailure('canonical_base_changed', 'Bundled base result changed after authentication')
        base = read_json(result)
        coverage = _coverage(root, base)
        validate_base_count(coverage, settings)
        contract = _semantic_contract(root, coverage, base) if record.get('compile_first_root') else None
    metrics = {**record['canonical_authority'], 'base_feature_count': coverage['feature_count'],
               'effective_feature_count': _effective_count(result_path, settings, authority)}
    if contract is not None:
        inputs = validate_candidate(Path(record['compile_first_root']), contract)
        metrics.update(candidate_inputs_hash=inputs, provenance_drift=inputs != base['inputs_hash'],
                       semantic_hash=contract['semantic_hash'], semantic_artifact_count=len(contract['artifacts']),
                       output_count=len(base['outputs']))
        if 'selected_refinement' in authority:
            metrics['incremental_inputs_hash'] = validate_candidate(Path(record['incremental_root']), contract)
    return metrics
