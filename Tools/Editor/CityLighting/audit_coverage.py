#!/usr/bin/env python3
"""Check native UE 5.9 post-process volume coverage at recorded camera points.

Run offline with python audit_coverage.py <capture.json> <report.json>.
The capture must record native brush distances; a missing distance means the
brush was eliminated by a conservative broad phase. Use a negative distance
for a failed native query. No engine or optional Python package is required.

Schema:
  base: {"strength": 0, "distance_cm": 1000}
  volumes: [{id, priority, enabled, unbound, blend_radius_cm, blend_weight,
             strength?, distance_cm?, size_cm3?, guid?, order?, role?}]
  routes: [{id, building_id?, expected_strength?, expected_distance_cm?, samples:
            [{position: [x, y, z], kind, distances_cm: {volume_id: distance},
              expected_strength?, expected_distance_cm?, segment?, camera_layers?}]}]
  capture_notes: optional provenance or limitations retained in the output.

Kinds are interior, exterior, threshold, candidate, and unknown. Only interior
and exterior assert coverage expectations. Optional camera_layers are applied
in the given order after world volumes, each with id, blend_weight, and either
strength or distance_cm. The report covers captured positions only.
Use a 32-digit hexadecimal VolumeGuid or its four Unreal GUID words [A, B, C, D].
"""

from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import json
import math
from pathlib import Path
from typing import Any


DEFAULTS = {"strength": 0.0, "distance_cm": 1000.0}
FIELDS = ("strength", "distance_cm")
EXPECTED = {"strength": "expected_strength", "distance_cm": "expected_distance_cm"}
KINDS = {"interior", "exterior", "threshold", "candidate", "unknown"}
CONFIRMED = {"interior", "exterior"}


def number(raw: Any, label: str) -> float:
    if isinstance(raw, bool) or not isinstance(raw, (float, int)) or not math.isfinite(raw):
        raise ValueError(f"{label} must be a finite number")
    return float(raw)


def numeric_fields(row: dict[str, Any], names: dict[str, str] | None = None) -> dict[str, float]:
    names = names or {field: field for field in FIELDS}
    return {field: number(row[name], name) for field, name in names.items() if row.get(name) is not None}


def guid_sort_key(raw: Any) -> str | None:
    if isinstance(raw, str):
        digits = raw.strip("{}").replace("-", "").lower()
        if len(digits) == 32 and all(digit in "0123456789abcdef" for digit in digits):
            return digits
    if isinstance(raw, list) and len(raw) == 4 and all(type(word) is int and 0 <= word <= 0xFFFFFFFF for word in raw):
        return "".join(f"{word:08x}" for word in raw)
    return None


@dataclass(frozen=True)
class Volume:
    identifier: str
    priority: float
    enabled: bool
    unbound: bool
    radius: float
    weight: float
    fields: dict[str, float]
    size: float | None
    guid: str | None
    order: float | None
    role: str

    @classmethod
    def parse(cls, row: dict[str, Any]) -> "Volume":
        identifier = row.get("id") or row.get("name")
        if not isinstance(identifier, str) or not identifier:
            raise ValueError("each volume requires a nonempty id or name")
        raw_size = row.get("size_cm3")
        raw_order = row.get("order")
        return cls(
            identifier=identifier,
            priority=number(row.get("priority", 0), f"{identifier}.priority"),
            enabled=bool(row.get("enabled", True)),
            unbound=bool(row.get("unbound", False)),
            radius=number(row.get("blend_radius_cm", 0), f"{identifier}.blend_radius_cm"),
            weight=number(row.get("blend_weight", 1), f"{identifier}.blend_weight"),
            fields=numeric_fields(row),
            size=number(raw_size, f"{identifier}.size_cm3") if raw_size is not None else None,
            guid=guid_sort_key(row.get("guid")),
            order=number(raw_order, f"{identifier}.order") if raw_order is not None else None,
            role=str(row.get("role", "")),
        )


def order_volumes(raw: list[dict[str, Any]]) -> tuple[list[Volume], str]:
    volumes = [Volume.parse(v) for v in raw]
    if len({v.identifier for v in volumes}) != len(volumes):
        raise ValueError("volume ids must be unique")
    if volumes and all(v.order is not None for v in volumes):
        if len({v.order for v in volumes}) != len(volumes):
            raise ValueError("native volume order must be unique when supplied for every volume")
        return sorted(volumes, key=lambda v: v.order), "registered"
    # UWorld sorts by ascending priority, unbound first, descending volume
    # bounds size, then FGuid. Preserve capture order when tie data is absent.
    def sort_key(v: Volume) -> tuple[float, bool, float, str]:
        size = 0.0 if v.unbound else v.size or 0.0
        return (v.priority, not v.unbound, -size, v.guid or "")

    mode = "engine_sort" if all(v.guid and (v.unbound or v.size is not None) for v in volumes) else "partial_engine_sort"
    return sorted(volumes, key=sort_key), mode


def set_overlap_rules(rows: list[list[str]]) -> set[frozenset[str]]:
    rules = set()
    for row in rows:
        if not isinstance(row, list) or len(row) != 2 or not all(isinstance(x, str) for x in row) or row[0] == row[1]:
            raise ValueError("allowed_overlaps must be a list of pairs of distinct volume ids")
        rules.add(frozenset(row))
    return rules


def apply_values(current: dict[str, float], overrides: dict[str, float], weight: float) -> None:
    for field, value in overrides.items():
        current[field] += (value - current[field]) * weight


def active_volume_weight(volume: Volume, distances: dict[str, float]) -> float:
    if not volume.enabled or not volume.fields:
        return 0.0
    weight = min(max(volume.weight, 0.0), 1.0)
    if volume.unbound:
        return weight
    distance = distances.get(volume.identifier)
    if distance is None or distance < 0.0 or distance > volume.radius:
        return 0.0
    return weight * (1.0 - distance / volume.radius) if volume.radius >= 1.0 else weight


def not_close(first: dict[str, float], second: dict[str, float], tolerance: dict[str, float]) -> list[str]:
    return [k for k in FIELDS if k in first and k in second and abs(first[k] - second[k]) > tolerance[k]]


def issue(code: str, level: str, **details: Any) -> dict[str, Any]:
    return {"code": code, "level": level, **details}


def inspect_stack(
    raw: dict[str, Any],
    volumes: list[Volume],
    ids: set[str],
    base: dict[str, float],
    tolerance: dict[str, float],
    allowed_overlaps: set[frozenset[str]],
) -> dict[str, Any]:
    position = raw.get("position", [])
    if not isinstance(position, list) or len(position) != 3:
        raise ValueError("each camera sample requires position [x, y, z]")
    position = [number(value, "position") for value in position]
    kind = raw.get("kind", "unknown")
    if kind not in KINDS:
        raise ValueError(f"unsupported sample kind: {kind!r}")
    distances = {key: number(value, f"distances_cm.{key}") for key, value in raw.get("distances_cm", {}).items()}
    unknown = sorted(distances.keys() - ids)
    if unknown:
        raise ValueError(f"distances_cm references unknown volume ids: {', '.join(unknown)}")

    values = base.copy()
    active: list[tuple[Volume, float]] = []
    flags: list[dict[str, Any]] = []
    indoor_actors: list[str] = []
    for volume in volumes:
        if volume.enabled and volume.fields and distances.get(volume.identifier, 0.0) < 0.0:
            flags.append(issue("native_distance_failed", "review", volume=volume.identifier))
        weight = active_volume_weight(volume, distances)
        if weight <= 0:
            continue
        if not volume.unbound and volume.role != "baseline":
            if volume.fields.get("strength", 0.0) > base["strength"] + tolerance["strength"]:
                indoor_actors.append(volume.identifier)
            for other, _ in active:
                if other.unbound or other.role == "baseline":
                    continue
                fields = not_close(volume.fields, other.fields, tolerance)
                pair = frozenset((volume.identifier, other.identifier))
                if fields and pair not in allowed_overlaps:
                    equal = volume.priority == other.priority
                    code = "same_priority_conflict" if equal else "different_priority_overlap"
                    flags.append(issue(code, "review", volumes=[other.identifier, volume.identifier], fields=fields))
        apply_values(values, volume.fields, weight)
        active.append((volume, weight))

    world_values = values.copy()
    camera_layers: list[dict[str, Any]] = []
    for row in raw.get("camera_layers", []):
        weight = min(max(number(row.get("blend_weight", 1), "camera blend_weight"), 0.0), 1.0)
        fields = numeric_fields(row)
        if fields and weight > 0:
            before = values.copy()
            apply_values(values, fields, weight)
            name = row.get("id", "camera")
            camera_layers.append({"id": name, "weight": round(weight, 6), **fields})
            changed = not_close(before, values, tolerance)
            if changed:
                flags.append(issue("camera_changes_world_mix", "review", layer=name, fields=changed))

    full_room_strength = any(w >= 0.99 and v.identifier in indoor_actors for v, w in active)
    result = {
        "position": position,
        "kind": kind,
        "effective": values,
        "world_effective": world_values,
        "active": [
            {"id": v.identifier, "priority": v.priority, "weight": round(w, 6), "role": v.role}
            for v, w in active
        ],
        "camera_layers": camera_layers,
        "flags": flags,
        "full_room_strength": full_room_strength,
    }
    if kind == "candidate":
        result["candidate_mix"] = ("full_indoor_weight" if full_room_strength else
                                   "fringe_only" if indoor_actors else "no_indoor_weight")
    if kind == "exterior" and indoor_actors:
        # Keep a low-weight fringe visible in the audit even when the final mix
        # falls within the numeric response tolerance at this point.
        flags.append(issue("bounded_volume_reaches_exterior", "review", volumes=indoor_actors))
    for field in ("id", "sequence", "segment", "t", "room_id", "clearance_cm", "wall_axis_count", "omitted_area_check",
                  "actual_ev100", "exposure_ev100", "luma", "capture_notes"):
        if field in raw:
            result[field] = raw[field]
    return result


def inspect_expectations(
    sample: dict[str, Any],
    expected: dict[str, float],
    base: dict[str, float],
    exterior: dict[str, float],
    tolerance: dict[str, float],
) -> None:
    kind = sample["kind"]
    actual = sample["effective"]
    flags = sample["flags"]
    if kind == "interior":
        sample["expected"] = expected
        expected_lit = expected.get("strength", base["strength"] + 2.0 * tolerance["strength"])
        if actual["strength"] <= exterior["strength"] + tolerance["strength"] and expected_lit > exterior["strength"] + tolerance["strength"]:
            flags.append(issue("uncovered_interior", "fail"))
        elif not_close(actual, expected, tolerance):
            flags.append(issue("interior_setting_mismatch", "fail", fields=not_close(actual, expected, tolerance)))
    elif kind == "exterior":
        sample["expected"] = expected or exterior
        changed = not_close(actual, sample["expected"], tolerance)
        if changed:
            flags.append(issue("exterior_setting_changed", "fail", fields=changed))


def inspect_route(
    route: dict[str, Any],
    volumes: list[Volume],
    ids: set[str],
    base: dict[str, float],
    exterior: dict[str, float],
    tolerance: dict[str, float],
    step_cm: float,
    rules: set[frozenset[str]],
) -> dict[str, Any]:
    raw_samples = route.get("samples", [])
    rules = rules | set_overlap_rules(route.get("allowed_overlaps", []))
    points = [inspect_stack(raw, volumes, ids, base, tolerance, rules) for raw in raw_samples]
    references = {}
    for index, sample in enumerate(points):
        segment = sample.get("segment")
        if sample["kind"] == "interior" and sample["full_room_strength"] and segment not in references:
            references[segment] = {"index": index, "effective": sample["effective"].copy()}

    route_target = numeric_fields(route, EXPECTED)
    for index, (raw, sample) in enumerate(zip(raw_samples, points)):
        sample_target = numeric_fields(raw, EXPECTED)
        if sample["kind"] == "interior":
            ref = references.get(sample.get("segment"))
            expected = (ref["effective"].copy() if ref else {}) | route_target | sample_target
        else:
            expected = exterior | sample_target if sample["kind"] == "exterior" else {}
        inspect_expectations(sample, expected, base, exterior, tolerance)

        if index != 0:
            previous = points[index - 1]
            continuous = math.dist(previous["position"], sample["position"])
            if (previous["kind"] == sample["kind"] == "interior"
                    and previous.get("segment") == sample.get("segment")
                    and 0.0 < continuous <= step_cm):
                changed = not_close(previous["effective"], sample["effective"], tolerance)
                intentional = not_close(previous["expected"], sample["expected"], tolerance)
                unexpected = [field for field in changed if field not in intentional]
                if unexpected:
                    sample["flags"].append(issue(
                        "interior_step_jumps", "review", fields=unexpected,
                        from_index=index - 1, step_cm=round(continuous, 3),
                    ))

        levels = {f["level"] for f in sample["flags"]}
        status = "unverified"
        if sample["kind"] in CONFIRMED:
            status = "failed" if "fail" in levels else "review" if levels else "clean"
        elif sample["kind"] == "threshold":
            status = "observed"
        sample["status"] = status
        sample["index"] = index

    counts = Counter(sample["status"] for sample in points)
    candidate_counts = Counter(sample["candidate_mix"] for sample in points if sample["kind"] == "candidate")
    return {
        "id": route["id"],
        "building_id": route.get("building_id", route["id"]),
        "capture_notes": route.get("capture_notes"),
        "sample_counts": dict(sorted(counts.items())),
        "sample_kind_counts": dict(sorted(Counter(p["kind"] for p in points).items())),
        "candidate_mix_counts": dict(sorted(candidate_counts.items())),
        "references": [{"segment": segment, **data} for segment, data in references.items()],
        "samples": points,
    }


def audit(
    document: dict[str, Any],
    strength_tolerance: float = 0.03,
    distance_tolerance_cm: float = 15.0,
    max_step_cm: float = 150.0,
) -> dict[str, Any]:
    if document.get("units", "cm") != "cm":
        raise ValueError("camera coordinates, radii, and distances must be in cm")
    tolerance = {"strength": number(strength_tolerance, "strength_tolerance"),
                 "distance_cm": number(distance_tolerance_cm, "distance_tolerance_cm")}
    step_cm = number(max_step_cm, "max_step_cm")
    if min(tolerance.values()) < 0 or step_cm <= 0:
        raise ValueError("tolerances must be nonnegative and max_step_cm positive")
    base = DEFAULTS | numeric_fields(document.get("base", {}))
    exterior = base | numeric_fields(document.get("expected_exterior", {}))
    volumes, order_mode = order_volumes(document["volumes"])
    ids = {v.identifier for v in volumes}
    rules = set_overlap_rules(document.get("allowed_overlaps", []))
    routes = [inspect_route(route, volumes, ids, base, exterior, tolerance, step_cm, rules)
              for route in document["routes"]]
    if len({route["id"] for route in routes}) != len(routes):
        raise ValueError("route ids must be unique")
    by_building: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for route in routes:
        by_building[route["building_id"]].append(route)
    buildings = []
    for building, items in sorted(by_building.items()):
        counts = Counter()
        kinds = Counter()
        candidates = Counter()
        for item in items:
            counts.update(item["sample_counts"])
            kinds.update(item["sample_kind_counts"])
            candidates.update(item["candidate_mix_counts"])
        # A clean exterior alone is not evidence of interior coverage.
        status = ("failures_detected" if counts["failed"] else "review_needed" if counts["review"] else
                  "confirmed_points_clean" if kinds["interior"] else "no_confirmed_interior")
        buildings.append({"id": building, "status": status, "routes": [item["id"] for item in items],
                          "sample_counts": dict(sorted(counts.items())),
                          "sample_kind_counts": dict(sorted(kinds.items())),
                          "candidate_mix_counts": dict(sorted(candidates.items()))})
    events = []
    shots = Counter()
    candidates = Counter()
    for route in routes:
        shots.update(route["sample_counts"])
        candidates.update(route["candidate_mix_counts"])
        for sample in route["samples"]:
            for flag in sample["flags"]:
                events.append({"route": route["id"], "building": route["building_id"],
                               "sample": sample["index"], "kind": sample["kind"], **flag})
    return {
        "schema": 1,
        "units": "cm",
        "scope": "Recorded camera sample coverage only. This does not confirm reachability, visual stability, or unobserved rooms.",
        "capture_notes": document.get("capture_notes"),
        "map": document.get("map"),
        "base": base,
        "expected_exterior": exterior,
        "tolerance": tolerance,
        "max_step_cm": step_cm,
        "volume_order_mode": order_mode,
        "volume_count": len(volumes),
        "summary": {
            "routes": len(routes),
            "buildings": len(buildings),
            "by_building_status": dict(sorted(Counter(b["status"] for b in buildings).items())),
            "samples": sum(shots.values()),
            "by_sample_status": dict(sorted(shots.items())),
            "candidate_mix_counts": dict(sorted(candidates.items())),
            "confirmed_interior_samples": sum(b["sample_kind_counts"].get("interior", 0) for b in buildings),
            "issues": dict(sorted(Counter(f["code"] for f in events).items())),
        },
        "buildings": buildings,
        "issues": events,
        "routes": routes,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("capture", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--strength-tolerance", type=float, default=0.03)
    parser.add_argument("--distance-tolerance-cm", type=float, default=15.0)
    parser.add_argument("--max-step-cm", type=float, default=150.0)
    args = parser.parse_args()
    if args.capture.resolve() == args.report.resolve():
        parser.error("report path must differ from the capture path")
    try:
        source = json.loads(args.capture.read_text(encoding="utf-8-sig"))
        report = audit(source, args.strength_tolerance, args.distance_tolerance_cm, args.max_step_cm)
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(report["summary"], ensure_ascii=False))


if __name__ == "__main__":
    main()
