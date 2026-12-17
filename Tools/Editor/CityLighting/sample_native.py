"""Sample native L_ZB_City post-process volumes and character clearance in Unreal Editor.

Load inside an Unreal MCP execute_python call. No runtime module imports this file.
"""

import asyncio
import json
import math
from pathlib import Path

import unreal


CITY = "/Game/ZB/Maps/Raids/City/L_ZB_City"
LEAK = "lumen_skylight_leaking"
DISTANCE = "lumen_full_skylight_leaking_distance"
NO_DRAW = unreal.DrawDebugTrace.NONE


def city_world(prefer_pie=False):
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor.get_game_world() if prefer_pie else editor.get_editor_world()
    if not world or not world.get_path_name().endswith(("L_ZB_City.L_ZB_City",)):
        raise RuntimeError("Open L_ZB_City in the intended editor or PIE world first.")
    return world


def vec(value):
    return unreal.Vector(*value)


def xyz(value):
    return [value.x, value.y, value.z]


def prop(value, key, default=None):
    try:
        return value.get_editor_property(key)
    except Exception:
        return default


def dump(path, data):
    target = Path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")


class StructureSampler:
    """Generate native-collision candidate camera points from selected structural actors."""

    def __init__(self, world, spacing_cm=125.0, camera_above_floor_cm=162.5):
        if spacing_cm < 40.0 or camera_above_floor_cm <= 0.0:
            raise ValueError("Use a spacing of at least 40 cm and a positive camera height.")
        self.world = world
        self.spacing = spacing_cm
        self.camera_height = camera_above_floor_cm

    def trace(self, start, end):
        result = unreal.SystemLibrary.line_trace_single_by_profile(
            self.world, vec(start), vec(end), "Pawn", False, [], NO_DRAW)
        return result.to_dict() if result else None

    @staticmethod
    def is_structure(hit, structures):
        return bool(hit and hit["hit_actor"] and hit["hit_actor"].get_path_name() in structures)

    def elevation_samples(self, x, y, below, above, allowed):
        while above > below:
            hit = self.trace((x, y, above), (x, y, below))
            if not hit:
                break
            height = hit["impact_point"].z
            if (not hit["initial_overlap"] and hit["impact_normal"].z >= 0.7
                    and self.is_structure(hit, allowed)):
                yield height
            # Resume below the hit face so the next walkable floor can be queried.
            above = min(height - 8.0, above - 8.0)

    def is_enclosed(self, point, structures):
        x, y, z = point
        roof = self.trace(point, (x, y, z + 560.0))
        if (not self.is_structure(roof, structures) or roof["initial_overlap"]
                or roof["impact_point"].z - z < 28.0):
            return False
        walls = 0
        for dx, dy in ((-900.0, 0.0), (900.0, 0.0), (0.0, -900.0), (0.0, 900.0)):
            hit = self.trace(point, (x + dx, y + dy, z))
            if hit and hit["initial_overlap"]:
                return False
            if self.is_structure(hit, structures):
                walls += 1
        return walls >= 3

    async def route(self, building_id, structures):
        structures = tuple(structures)
        if not structures:
            raise ValueError(f"No structural actors supplied for {building_id}.")
        bounds = [actor.get_actor_bounds(False) for actor in structures]
        paths = {actor.get_path_name() for actor in structures}
        minima = [min(xyz(c)[i] - xyz(h)[i] for c, h in bounds) for i in range(3)]
        maxima = [max(xyz(c)[i] + xyz(h)[i] for c, h in bounds) for i in range(3)]
        nx, ny = [max(1, math.ceil((maxima[i] - minima[i]) / self.spacing)) for i in range(2)]
        samples = []
        for i in range(nx):
            x = minima[0] + (maxima[0] - minima[0]) * (i + 0.5) / nx
            for j in range(ny):
                y = minima[1] + (maxima[1] - minima[1]) * (j + 0.5) / ny
                for floor in self.elevation_samples(x, y, minima[2] - 20.0, maxima[2] + 20.0, paths):
                    point = [x, y, floor + self.camera_height]
                    if self.is_enclosed(point, paths):
                        samples.append({"position": point, "kind": "candidate", "floor_z": floor})
            await asyncio.sleep(0)
        return {"id": f"{building_id}-structure", "building_id": building_id, "samples": samples}


class VolumeSampler:
    def __init__(self, world):
        volumes = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume)
        self.records = []
        self.brushes = []
        names = set()
        for actor in volumes:
            name = actor.get_actor_label()
            if name in names:
                raise RuntimeError("Duplicate post-process actor label: " + name)
            names.add(name)
            center, half = actor.get_actor_bounds(False)
            settings = actor.get_editor_property("settings")
            guid = prop(actor, "volume_guid")
            fields = {
                "id": name,
                "actor_path": actor.get_path_name(),
                "priority": actor.get_editor_property("priority"),
                "enabled": actor.get_editor_property("enabled"),
                "unbound": actor.get_editor_property("unbound"),
                "blend_radius_cm": actor.get_editor_property("blend_radius"),
                "blend_weight": actor.get_editor_property("blend_weight"),
                "center": xyz(center),
                "half_size": xyz(half),
                "size_cm3": 8.0 * half.x * half.y * half.z,
                "tags": [str(tag) for tag in actor.get_editor_property("tags")],
            }
            if guid is not None:
                parts = [prop(guid, key) for key in ("a", "b", "c", "d")]
                if all(isinstance(part, int) for part in parts):
                    fields["guid"] = [part & 0xFFFFFFFF for part in parts]
            if settings.get_editor_property("override_" + LEAK):
                fields["strength"] = settings.get_editor_property(LEAK)
            if settings.get_editor_property("override_" + DISTANCE):
                fields["distance_cm"] = settings.get_editor_property(DISTANCE)
            self.records.append(fields)
            if "strength" in fields or "distance_cm" in fields:
                self.brushes.append((fields, actor.get_component_by_class(unreal.BrushComponent)))

    def distances(self, point, include_disabled=False):
        distances = {}
        unreal_point = vec(point)
        for volume, brush in self.brushes:
            if not include_disabled and not volume["enabled"]:
                continue
            if volume["unbound"]:
                distances[volume["id"]] = 0.0
                continue
            radius = volume["blend_radius_cm"]
            if any(abs(p - c) > h + radius + 0.1 for p, c, h in zip(point, volume["center"], volume["half_size"])):
                continue
            distances[volume["id"]] = (
                round(brush.get_closest_point_on_collision(unreal_point)[0], 4) if brush else -1.0
            )
        return distances

    async def capture(self, spec, output_path, include_disabled=False):
        routes = []
        for route in spec["routes"]:
            samples = []
            for sample in route["samples"]:
                distances = self.distances(sample["position"], include_disabled=include_disabled)
                samples.append({**sample, "distances_cm": distances})
            routes.append({**route, "samples": samples})
            await asyncio.sleep(0)
        result = {"units": "cm", "base": {"strength": 0, "distance_cm": 1000}, "volumes": self.records,
                  "routes": routes, "capture_notes": spec.get("capture_notes", "")}
        dump(output_path, result)
        return result


class CharacterSweep:
    """Editor-phase first blocking collision and floor checks, independent of PPV logic."""

    def __init__(self, world, radius, half_height, step_height, ignore=()):
        self.world = world
        self.radius = radius
        self.half_height = half_height
        self.step_height = step_height
        self.ignore = list(ignore)

    def floor(self, point, above=55.0, below=65.0):
        x, y, z = point
        hit = unreal.SystemLibrary.line_trace_single_by_profile(
            self.world, vec((x, y, z + above)), vec((x, y, z - below)),
            "Pawn", False, self.ignore, NO_DRAW)
        if not hit:
            return None
        data = hit.to_dict()
        return data["impact_point"].z if data["impact_normal"].z >= 0.7 else None

    def capsule(self, start, end):
        return unreal.SystemLibrary.capsule_trace_single_by_profile(
            self.world, vec(start), vec(end), self.radius, self.half_height,
            "Pawn", False, self.ignore, NO_DRAW)

    def make_center(self, x, y, floor):
        return (x, y, floor + self.half_height + 2.5)

    @staticmethod
    def actor_of(hit):
        if not hit:
            return None
        actor = hit.to_dict().get("hit_actor")
        return actor.get_actor_label() if actor else None

    def walk_segment(self, start, end, floor_guess, step_cm=25.0):
        points = max(1, math.ceil(math.dist(start[:2], end[:2]) / step_cm))
        trace = []
        current = None
        floor_z = floor_guess
        for i in range(points + 1):
            t = i / points
            x, y = [a + (b - a) * t for a, b in zip(start[:2], end[:2])]
            ground = self.floor((x, y, floor_z))
            if ground is None or abs(ground - floor_z) > self.step_height + 2.0:
                return {"status": "no_walkable_floor", "at": [x, y, floor_z], "samples": trace}
            center = self.make_center(x, y, ground)
            if current is not None:
                flat_end = (x, y, current[2])
                hit = self.capsule(current, flat_end)
                if hit:
                    lift = max(ground - floor_z + 2.5, 4.0)
                    elevated_start = (current[0], current[1], current[2] + lift)
                    elevated_end = (x, y, max(current[2], center[2]) + lift)
                    up = self.capsule(current, elevated_start)
                    later = self.capsule(elevated_start, elevated_end)
                    if up or later:
                        return {"status": "capsule_blocked", "at": list(center),
                                "obstacle": self.actor_of(up or later or hit), "samples": trace}
            overlap = self.capsule(center, center)
            if overlap and overlap.to_dict()["initial_overlap"]:
                return {"status": "capsule_start_overlap", "at": list(center),
                        "obstacle": self.actor_of(overlap), "samples": trace}
            trace.append(list(center))
            current = center
            floor_z = ground
        return {"status": "capsule_path_clear", "samples": trace}

    async def scan_entrances(self, groups, output_path):
        output = []
        for group in groups:
            report = {key: group[key] for key in ("building_id", "family", "label", "status")}
            probes = []
            for probe in group["probes"]:
                floor = probe.get("outside_floor_z")
                if floor is None:
                    probes.append({**probe, "status": "no_start_floor_estimate", "samples": []})
                    continue
                if probe.get("requires_route") or "upper" in probe["source"]:
                    probes.append({**probe, "status": "upper_requires_route", "samples": []})
                    continue
                result = self.walk_segment(probe["outside"], probe["inside"], floor)
                probes.append({**probe, **result})
            report["probes"] = probes
            output.append(report)
            await asyncio.sleep(0)
        dump(output_path, {"capsule": {"radius": self.radius, "half_height": self.half_height,
                                      "step_height": self.step_height},
                           "groups": output,
                           "notes": "Straight capsule sweep is a route candidate, not PIE acceptance."})
        return output
