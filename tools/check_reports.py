"""Compare the saved rows of two unfiltered check.py reports by retail address.

check.py --compare-reports calls compare_reports to print changes and count losses.
Use reports from runs without address filters. The JSON contains no record
of which entries a particular run checked.
"""
import json
import re
from collections import Counter


UNRECORDED = object()
FIELDS = ('score', 'ours', 'size', 'first_difference')
TARGET_COUNTS = ('verified', 'differs', 'unverified')


def _unique_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate JSON key {key!r}')
        result[key] = value
    return result


def _invalid_constant(token):
    raise ValueError(f'invalid JSON constant {token}')


def _check_number(row, field, location, *, nullable=False):
    if field not in row:
        raise ValueError(f'{location}: missing {field}')
    value = row[field]
    if nullable and value is None:
        return
    # JSON booleans become Python bools, which also pass isinstance(value, int).
    if type(value) is not int or value < 0:
        expected = 'a nonnegative integer or null' if nullable else 'a nonnegative integer'
        raise ValueError(f'{location}: {field} must be {expected}')


def _report_rows(data):
    """Validate the fields used for comparison and key the rows by integer
    address. Different hex spellings of the same address count as duplicates."""
    if not isinstance(data, dict):
        raise ValueError('expected an object keyed by retail address')
    if 'measures' in data or 'units' in data:
        raise ValueError('expected a full-check report, found an objdiff report')

    rows = {}
    for key, row in data.items():
        if not re.fullmatch(r'[0-9a-fA-F]{1,8}', key):
            raise ValueError(f'invalid retail address {key!r}')
        address = int(key, 16)
        if address in rows:
            raise ValueError(f'{key}: duplicate retail address {address:#010x}')
        if not isinstance(row, dict):
            raise ValueError(f'{key}: expected a report row')
        if 'caveats' in row:
            raise ValueError(f'{key}: expected a full-check report, found a reduced-image row with caveats')
        if row.get('status') not in ('matched', 'near', 'todo'):
            raise ValueError(f'{key}: status must be matched, near or todo')
        for field in ('ours', 'size'):
            _check_number(row, field, key)
        _check_number(row, 'first_difference', key, nullable=True)
        if 'score' in row:  # an absent score is unrecorded, a null score is explicitly empty
            _check_number(row, 'score', key, nullable=True)
        if 'targets' in row:
            if not isinstance(row['targets'], dict):
                raise ValueError(f'{key}: targets must be an object')
            for field in TARGET_COUNTS:
                _check_number(row['targets'], field, f'{key}.targets')
        rows[address] = row
    return rows


def _load_report(path):
    try:
        with open(path, encoding='utf-8') as stream:
            data = json.load(stream, object_pairs_hook=_unique_keys, parse_constant=_invalid_constant)
        return _report_rows(data)
    except (OSError, ValueError, RecursionError) as exc:
        raise ValueError(f'{path}: {exc}') from exc


def _display(value):
    if value is UNRECORDED:
        return 'unrecorded'
    if value is None:
        return 'null'
    return str(value)


def _target_counts(row):
    if 'targets' not in row:
        return 'unrecorded'
    return '(' + ', '.join(f'{key}={row["targets"][key]}' for key in TARGET_COUNTS) + ')'


def _changes(before, after):
    """Details for a shared address. Metadata and differing-field samples are outside the comparison."""
    changes = []
    for field in FIELDS:
        old, new = before.get(field, UNRECORDED), after.get(field, UNRECORDED)
        if old != new:
            changes.append(f'{field} {_display(old)} -> {_display(new)}')
    if ('targets' in before) != ('targets' in after):
        changes.append(f'targets {_target_counts(before)} -> {_target_counts(after)}')
    elif 'targets' in before:
        for field in TARGET_COUNTS:
            old, new = before['targets'][field], after['targets'][field]
            if old != new:
                changes.append(f'targets.{field} {old} -> {new}')
    return changes


def compare_reports(before_path, after_path):
    """Print changes in address membership, saved status, FIELDS and target
    counts. Return the number of previously matched addresses that disappeared
    or no longer have status 'matched'."""
    before, after = _load_report(before_path), _load_report(after_path)
    counts = Counter()
    lines = []
    for address in sorted(before.keys() | after.keys()):
        old, new = before.get(address), after.get(address)
        old_status = old['status'] if old is not None else 'absent'
        new_status = new['status'] if new is not None else 'absent'
        labels = []
        if old is None or new is None:
            labels.append('added' if old is None else 'removed')
            row = new if old is None else old
            details = [f'{field} {_display(row.get(field, UNRECORDED))}' for field in ('score', 'ours', 'size')]
        else:
            details = _changes(old, new)
        if old_status != new_status:
            if old_status == 'matched':
                labels.append('lost')
            elif new_status == 'matched':
                labels.append('gained')
        elif not details:
            continue
        counts.update(labels)
        change = ', '.join(labels) or 'changed'
        description = '; '.join([f'{old_status} -> {new_status}', *details])
        lines.append(f'{address:#010x}  {change:13}  {description}')

    print(f'Report entries: {len(before)} before, {len(after)} after')
    matched_before = sum(row['status'] == 'matched' for row in before.values())
    matched_after = sum(row['status'] == 'matched' for row in after.values())
    print(f'Matched entries: {matched_before} before, {matched_after} after')
    print(f'Gained matches: {counts["gained"]}')
    print(f'Lost matches: {counts["lost"]}')
    print(f'Added entries: {counts["added"]}')
    print(f'Removed entries: {counts["removed"]}')
    print()
    if lines:
        print('Address     Change         Before -> After')
        print('\n'.join(lines))
    else:
        print('No changes.')
    return counts['lost']
