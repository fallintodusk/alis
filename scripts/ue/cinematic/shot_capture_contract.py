"""Validate a raw-shot plan before launch and authenticate MRQ daylight readback."""

import argparse
import datetime as dt
import hashlib
import json
import math
import re
from pathlib import Path

import jsonschema


SCHEMA_PATH = Path(__file__).with_name("schemas") / "shot-plan.schema.json"
TICKS_PER_SECOND = 10_000_000
TICKS_PER_DAY = 86400 * TICKS_PER_SECOND
MAX_UTC_TICKS = dt.date.max.toordinal() * TICKS_PER_DAY - 1
DAYLIGHT_LOG = "[CaptureDaylight] "
WARMUP = re.compile(r"warmup ticks=(\d+)")
SAMPLE = re.compile(r"frame=(\d+) sample=(\d+) count=(\d+) ticks=(\d+)")


def _utc_ticks(value):
    whole, _, fraction = value.removesuffix("Z").partition(".")
    utc = dt.datetime.fromisoformat(whole)
    milliseconds = min((int((fraction + "0000")[:4]) + 5) // 10, 999)
    seconds = (utc.toordinal() - 1) * 86400 + utc.hour * 3600 + utc.minute * 60 + utc.second
    return seconds * TICKS_PER_SECOND + milliseconds * 10_000


def _finite_float(value):
    number = float(value)
    if not math.isfinite(number):
        raise ValueError(f"Non-finite JSON number: {value}")
    return number


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate plan key: {key}")
        result[key] = value
    return result


def parse_plan(data):
    plan = json.loads(data, parse_float=_finite_float, parse_constant=_finite_float,
                      object_pairs_hook=_unique_object)
    schema = json.loads(SCHEMA_PATH.read_bytes())
    validator_type = jsonschema.validators.validator_for(schema)
    validator_type.check_schema(schema)
    formats = jsonschema.FormatChecker()

    @formats.checks("date-time", raises=ValueError)
    def valid_utc(value):
        _utc_ticks(value)
        return True

    error = next(validator_type(schema, format_checker=formats).iter_errors(plan), None)
    if error is not None:
        raise ValueError(f"{error.json_path}: {error.message}")

    times = [float(key["t"]) for key in plan["camera"]]
    if any(first >= second for first, second in zip(times, times[1:])):
        raise ValueError("Camera keys must be strictly increasing")
    if abs(times[0]) > 1e-6 or abs(times[-1] - float(plan["duration"])) > 1e-6:
        raise ValueError("Camera keys must span exactly 0 to duration")

    daylight = plan.get("daylight")
    if daylight is not None:
        hold = daylight.get("advance_start_seconds", 0)
        advance = daylight.get("advance_duration_seconds", 0)
        rate = daylight.get("rate", 0)
        if hold + advance > plan["duration"]:
            raise ValueError("Daylight advance must fit within the shot")
        if rate > 0 and advance <= 0:
            raise ValueError("Advancing daylight requires a positive duration")
        if rate * advance >= (MAX_UTC_TICKS - _utc_ticks(daylight["start_utc"])) / TICKS_PER_SECOND:
            raise ValueError("Daylight advance would overflow the native clock")
    return plan


def freeze_plan(source, frozen):
    data = source.read_bytes()
    plan = parse_plan(data)
    frozen.parent.mkdir(parents=True, exist_ok=True)
    with frozen.open("xb") as file:
        file.write(data)
    return {"plan": plan, "sha256": hashlib.sha256(data).hexdigest()}


def _check_sample(entry, frame, sample, count, expected_ticks):
    match = SAMPLE.fullmatch(entry)
    if match is None or tuple(map(int, match.groups())) != (frame, sample, count, expected_ticks):
        raise ValueError(
            f"Daylight mismatch for frame {frame}, sample {sample}: "
            f"expected {expected_ticks} ticks, observed {entry or '<missing>'}"
        )


def verify_daylight(plan, lines, samples_per_frame):
    events = (line.partition(DAYLIGHT_LOG)[2].strip()
              for line in lines if DAYLIGHT_LOG in line)
    daylight = plan.get("daylight")
    if daylight is None:
        if next(events, None) is not None:
            raise ValueError("MRQ applied unrequested daylight")
        return None

    initial = _utc_ticks(daylight["start_utc"])
    warmup = WARMUP.fullmatch(next(events, ""))
    if warmup is None or int(warmup[1]) != initial:
        raise ValueError("MRQ did not observe the starting UTC during warm-up")
    if samples_per_frame < 1:
        raise ValueError("MRQ configured no temporal samples")

    fps = plan["fps"]
    frames = round(plan["duration"] * fps)
    hold = daylight.get("advance_start_seconds", 0)
    advance = daylight.get("advance_duration_seconds", 0)
    rate = daylight.get("rate", 0)

    def scheduled_ticks(frame):
        elapsed = min(max(frame / fps - hold, 0), advance) * rate
        return initial + math.floor(elapsed * TICKS_PER_SECOND + 0.5)

    first_change = last_change = None
    previous_ticks = initial
    for frame in range(frames):
        expected = scheduled_ticks(frame)
        for sample in range(samples_per_frame):
            _check_sample(next(events, ""), frame, sample, samples_per_frame, expected)
        if expected != previous_ticks:
            if first_change is None:
                first_change = frame
            last_change = frame
        previous_ticks = expected
    # MRQ can start sampling one last frame before its shutter crosses the cut's
    # upper bound. Only an incomplete frame beyond the decoded output is valid.
    tail_samples = 0
    for sample in range(samples_per_frame):
        entry = next(events, None)
        if entry is None:
            break
        _check_sample(entry, frames, sample, samples_per_frame, scheduled_ticks(frames))
        tail_samples += 1
    if tail_samples == samples_per_frame:
        raise ValueError("Unexpected complete daylight frame beyond the output range")
    return {
        "initial_utc_ticks": initial,
        "final_utc_ticks": previous_ticks,
        "frames": frames,
        "samples": frames * samples_per_frame,
        "samples_per_frame": samples_per_frame,
        "first_changed_frame": first_change,
        "last_changed_frame": last_change,
        "discarded_tail_samples": tail_samples,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    freeze = commands.add_parser("freeze")
    freeze.add_argument("source", type=Path)
    freeze.add_argument("frozen", type=Path)
    verify = commands.add_parser("verify")
    verify.add_argument("frozen", type=Path)
    verify.add_argument("sha256")
    verify.add_argument("log", type=Path)
    verify.add_argument("samples_per_frame", type=int)
    args = parser.parse_args()
    try:
        if args.command == "freeze":
            result = freeze_plan(args.source, args.frozen)
        else:
            data = args.frozen.read_bytes()
            if hashlib.sha256(data).hexdigest() != args.sha256:
                raise ValueError("Frozen plan bytes changed after validation")
            with args.log.open(encoding="utf-8-sig", errors="replace") as log:
                result = verify_daylight(parse_plan(data), log, args.samples_per_frame)
    except (OSError, ValueError, OverflowError, jsonschema.SchemaError) as error:
        parser.exit(1, f"[ShotCapture] {error}\n")
    print(json.dumps(result, allow_nan=False))


if __name__ == "__main__":
    main()
