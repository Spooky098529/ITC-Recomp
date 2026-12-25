#!/usr/bin/env python3
"""Writes itc_recomp/mod_sdk/itc_mod_structs.h: the car physics' host structs
(src/schema/car_physics.h, itself written by tools/schema_gen.py) as plain C
structs for logic mods (docs/logic-mods.md).

  python3 itc_recomp/tools/mod_structs.py          # write it
  python3 itc_recomp/tools/mod_structs.py --check  # exit 1 if it's out of date

A change to what it writes breaks mods built before it: raise
ITC_MOD_API_VERSION (mod_sdk/itc_mod.h) with it.
"""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src/schema/car_physics.h"
OUTPUT = ROOT / "mod_sdk/itc_mod_structs.h"

# Ours -> the mods' name, what it is; inner ones first.
STRUCTS = [
    ("VehicleWheelData", "ItcVehicleWheel", "One of a vehicle's wheels."),
    ("VehicleAxleData", "ItcVehicleAxle", "One of a vehicle's axles."),
    ("CarDataAxleData", "ItcCarDataAxle", "One of the car data's axles."),
    ("CarDataData", "ItcCarData", "A car's specs: mass, gears, torque curve, brakes."),
    ("VehicleData", "ItcVehicle", "A car in a race: its physics state."),
]
# (struct, field) -> (type, count): records kept as bytes in ours.
RECORDS = {
    ("VehicleData", "wheels"): ("ItcVehicleWheel", 4),
    ("VehicleData", "front_axle"): ("ItcVehicleAxle", 1),
    ("VehicleData", "rear_axle"): ("ItcVehicleAxle", 1),
    ("VehicleData", "car_data_block"): ("ItcCarData", 1),
    ("CarDataData", "front_axle"): ("ItcCarDataAxle", 1),
    ("CarDataData", "rear_axle"): ("ItcCarDataAxle", 1),
}


def convert(text, ours, name, what):
    match = re.search(r"struct %s \{\n(.*?)\n\};\n" % ours, text, re.S)
    size = re.search(r"static_assert\(sizeof\(%s\) == (\d+)\)" % ours, text)
    if not match or not size:
        sys.exit(f"mod_structs: no {ours} in {SOURCE.name}")
    lines = [f"/* {what} */", f"typedef struct {name} {{"]
    done = set()
    for line in match.group(1).splitlines():
        field = re.match(r"\s*(\w+) (\w+)(\[\d+\])?(?: = [^;]*)?;(?:\s*// (\+\d+).*)?$", line)
        if not field:
            sys.exit(f"mod_structs: {ours}: can't read: {line}")
        kind, field_name, array, offset = field.groups()
        record = RECORDS.get((ours, field_name))
        if record:
            done.add(field_name)
            kind, count = record
            array = f"[{count}]" if count > 1 else ""
        comment = f"  /* {offset} */" if offset else ""
        lines.append(f"  {kind} {field_name}{array or ''};{comment}")
    missing = {f for s, f in RECORDS if s == ours} - done
    if missing:
        sys.exit(f"mod_structs: {ours} has no {', '.join(sorted(missing))}")
    lines += [f"}} {name};", f"ITC_MOD_SIZE_CHECK({name}, {size.group(1)});", ""]
    return lines


def main():
    text = SOURCE.read_text()
    out = [
        "/* The game's car physics structs for logic mods: written by",
        " * itc_recomp/tools/mod_structs.py from src/schema/car_physics.h. Don't edit it",
        " * by hand. Offsets are in bytes. An \"unknown\" field is one whose meaning isn't",
        " * worked out yet. A uint32_t named for a record (body, car_data) is one of the",
        " * game's 32-bit addresses, not a pointer. */",
        "",
        "#ifndef ITC_MOD_STRUCTS_H",
        "#define ITC_MOD_STRUCTS_H",
        "",
        "#include <stdint.h>",
        "",
        "/* Fails to compile when a compiler lays a struct out another way. */",
        "#define ITC_MOD_SIZE_CHECK(type, size) \\",
        "  typedef char itc_mod_size_of_##type[sizeof(type) == (size) ? 1 : -1]",
        "",
        "#pragma pack(push, 1)",
        "",
    ]
    for ours, name, what in STRUCTS:
        out += convert(text, ours, name, what)
    out += ["#pragma pack(pop)", "", "#endif  /* ITC_MOD_STRUCTS_H */", ""]
    result = "\n".join(out)
    if "--check" in sys.argv[1:]:
        if not OUTPUT.exists() or OUTPUT.read_text() != result:
            sys.exit(f"{OUTPUT.name} is out of date: run itc_recomp/tools/mod_structs.py, "
                     "and raise ITC_MOD_API_VERSION")
        return
    OUTPUT.write_text(result)


if __name__ == "__main__":
    main()
