"""Compiles the game's shaders into ../generated_game_shaders.h, checked in so
the build doesn't need a GLSL compiler. Run from this directory after
porting or after changing a shader:

    py compile_game.py [--emit <folder>]

Each game shader is a port in game/ (made by tools/shader_port), unless a
variants.txt lists it (in materials/, post/, boot/ or vertex/): then it's made from
a hand-written file in that folder with the defines on its line, and the
port stays as the reference. A hand-written shader gets a header from game/shaders.json: its
descriptors where the translator has them, its constants by their D3D
names, and its textures by their sampler names.

--emit writes every shader's full source to a folder (with the files they
include), for tools/shader_port/check to compile and test.

Every shader is also written as HLSL (Shader Model 5) for the D3D11 backend,
into ../generated_game_shaders_hlsl.h (docs/d3d11-backend.md, "Shaders for
D3D11"): SPIRV-Cross from the same GLSL (compiled again with its names, for
readable HLSL), vertex shaders with Y flipped to D3D's clip space and the
draw's base vertex and first instance from b4 (VERTEX_OPTIONS). The run-time
fit becomes defines: each specialization constant SPIRV_CROSS_CONSTANT_ID_n,
and interpolator n's slot XE_SLOT_n (on if XE_SLOT_n_ON; to_hlsl; the
renderer keeps the defaults).
--check-hlsl also compiles every HLSL shader with D3DCompile under Wine
(tools/hlsl_check, Microsoft's d3dcompiler_47.dll in the prefix).

Needs glslangValidator and spirv-opt (both in the Vulkan SDK) and
spirv-cross (tools/build_spirv_cross.sh builds it into out/tools; $SPIRV_CROSS
or the PATH otherwise). The SPIR-V
isn't optimized (the driver does that; inlining every helper made the
modules several times bigger), only stripped of its debug names and unused
functions. tools/shader_port/check compiles them the same way."""
import argparse
import glob
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
GAME = os.path.join(HERE, "game")
# The folders of hand-written shaders. Their files are compiled side by
# side, so a file name is used once across them.
FOLDERS = ["materials", "post", "boot", "vertex", "merged"]
INCLUDES = [os.path.join(GAME, "xe_interface.glsl")]
for _folder in FOLDERS:
    for _pattern in ("*.glsl", "*.frag", "*.vert"):
        INCLUDES += sorted(glob.glob(os.path.join(HERE, _folder, _pattern)))


def read_variants():
    """Shader name -> (folder/file, defines)."""
    variants = {}
    for folder in FOLDERS:
        path = os.path.join(HERE, folder, "variants.txt")
        if not os.path.exists(path):
            continue
        for line in open(path):
            line = line.split("#")[0].split()
            if line:
                if line[0] in variants:
                    raise SystemExit("%s is listed twice in variants.txt" % line[0])
                variants[line[0]] = ("%s/%s" % (folder, line[1]), line[2:])
    return variants


def header(info, source, defines, part=False, word=False):
    """The lines in front of a hand-written shader: the interface, the
    constants and textures by name, and the variant's defines. part: a car
    merged draw's version (PART_MATRICES in vertex/model.vert): all 256
    registers, and vertex fetch PART (after the shader's) for the part word.
    word: a course merged draw's version: vertex fetch MATERIAL_WORD (after
    the shader's, stream 0's last word) passed on in interpolator 15."""
    pixel = info["stage"] == "ps"
    lines = ["#version 450",
             "#extension GL_GOOGLE_include_directive : require",
             "// Shader %s (%s), made from %s by compile_game.py." % (
                 info["hash"], info["part_id"] or "game", source),
             "#define XE_PIXEL" if pixel else "#define XE_VERTEX"]
    # Float constants: the registers from the lowest the shader reads to the
    # highest (all 256 when it indexes them by the loop counter), as the
    # renderer gives them; a constant's place is its register less the lowest.
    used = info["float_constants"]
    packed = list(range(256)) if info["relative_constants"] or part else \
        (list(range(used[0], used[-1] + 1)) if used else [])
    lines.append("#define XE_FLOAT_CONSTANTS %d" % max(len(packed), 1))
    lines.append('#include "xe_interface.glsl"')
    textures = {}  # fetch constant -> sampler name
    aliases = []  # other sampler names for the same fetch constant
    for c in info["constants"]:
        if c["set"] == "float4":
            span = list(range(c["register"], c["register"] + c["count"]))
            used = [r for r in span if r in packed]
            if not used:
                continue  # declared but unused
            lines.append("#define %s_COUNT %d" % (c["name"], c["count"]))
            if c["count"] == 1:
                lines.append("#define %s xe_fc[%d]  // c%d" % (
                    c["name"], packed.index(c["register"]), c["register"]))
            elif used == span and packed[packed.index(span[0]):][:len(span)] == span:
                lines.append("#define %s(i) xe_fc[%d + (i)]  // c%d-c%d" % (
                    c["name"], packed.index(span[0]), span[0], span[-1]))
            else:
                # Only some elements are used: a table of where each is (0 for
                # the unused ones, which the shader doesn't read).
                slots = [packed.index(r) if r in packed else 0 for r in span]
                lines.append("const int %s_slot[%d] = int[](%s);  // c%d-c%d, some unused" % (
                    c["name"], len(span), ", ".join(map(str, slots)), span[0], span[-1]))
                lines.append("#define %s(i) xe_fc[%s_slot[i]]" % (c["name"], c["name"]))
        elif c["set"] == "bool":
            # A pixel shader's bool constants are after the vertex shader's.
            lines.append("#define %s xe_bool(%du)  // b%d" % (
                c["name"], c["register"] + (128 if pixel else 0), c["register"]))
        elif c["set"] == "sampler":
            if c["register"] in textures:
                aliases.append((c["name"], textures[c["register"]]))
            else:
                textures[c["register"]] = c["name"]
    # Textures: a view each, then the samplers (the renderer's bindings:
    # shader_ports.cpp, in the table's order).
    texture_set = 3 if pixel else 2
    names = {}
    views = info["textures"]
    for binding, t in enumerate(views):
        name = textures[t["fetch_constant"]]
        kind = "textureCube" if t["view"] == "cube" else "texture2DArray"
        lines.append("layout(set = %d, binding = %d) uniform %s %s_view;" % (
            texture_set, binding, kind, name))
        names[t["fetch_constant"]] = name
    for n, s in enumerate(info["samplers"]):
        fc = s["fetch_constant"]
        lines.append("layout(set = %d, binding = %d) uniform sampler %s_sampler;" % (
            texture_set, len(views) + n, names[fc]))
        lines.append("#define %s %s_view, %s_sampler, %du" % (
            names[fc], names[fc], names[fc], fc))
    for name, same in aliases:
        lines.append("#define %s %s" % (name, same))
    if not pixel:
        # Each vertex fetch's fields: the renderer sets them from the patched
        # instruction (src/native/shader_ports.cpp), as for the ports.
        fetches = list(info["vertex_fetches"])
        if part:
            fetches.append({"fetch_constant": 94})
            defines = list(defines) + ["PART_MATRICES", "PART=%d" % (len(fetches) - 1)]
        if word:
            fetches.append({"fetch_constant": 95})
            defines = list(defines) + ["MATERIAL_WORD=%d" % (len(fetches) - 1),
                                       "MATERIAL_WORD_REG=15"]
        for n, f in enumerate(fetches):
            base = 100 + 10 * n
            lines.append("layout(constant_id = %d) const uint XE_VF%d_CONSTANT = %du;" % (
                base, n, f["fetch_constant"]))
            lines.append("layout(constant_id = %d) const int XE_VF%d_OFFSET = 0;" % (base + 1, n))
            lines.append("layout(constant_id = %d) const uint XE_VF%d_STRIDE = 0u;" % (base + 2, n))
            lines.append("layout(constant_id = %d) const uint XE_VF%d_FORMAT = 0u;" % (base + 3, n))
            lines.append("layout(constant_id = %d) const uint XE_VF%d_FLAGS = 0u;" % (base + 4, n))
            lines.append("layout(constant_id = %d) const int XE_VF%d_EXP_ADJUST = 0;" % (base + 5, n))
            lines.append("layout(constant_id = %d) const uint XE_VF%d_SWIZZLE = 0x688u;" % (base + 6, n))
            for g in range(3):
                lines.append("layout(location = %d) in uvec4 xe_vf_in_%d_%d;" % (3 * n + g, n, g))
        lines.append("layout(constant_id = 2) const bool XE_RECTANGLE_LIST = false;")
    for d in defines:
        lines.append("#define %s" % d.replace("=", " ", 1))
    lines.append('#include "%s"' % os.path.basename(source))
    return "\n".join(lines) + "\n"


def write_sources(folder):
    """Every shader's full source in folder, by name; returns the names."""
    infos = {os.path.splitext(i["port"])[0]: i
             for i in json.load(open(os.path.join(GAME, "shaders.json")))}
    variants = read_variants()
    file_names = [os.path.basename(path) for path in INCLUDES]
    for name in set(file_names):
        if file_names.count(name) > 1:
            raise SystemExit("two hand-written files are named %s" % name)
    for path in INCLUDES:
        shutil.copy(path, folder)
    names = []
    ports = sorted(glob.glob(os.path.join(GAME, "*.vert"))) + \
        sorted(glob.glob(os.path.join(GAME, "*.frag")))
    for port in ports:
        name, extension = os.path.splitext(os.path.basename(port))
        if name in variants:
            source, defines = variants[name]
            text = header(infos[name], source, defines)
        else:
            text = open(port).read()
        open(os.path.join(folder, name + extension), "w", newline="\n").write(text)
        names.append(name + extension)
    missing = set(variants) - set(os.path.splitext(n)[0] for n in names)
    if missing:
        raise SystemExit("variants.txt names shaders that aren't in game/: %s" % sorted(missing))
    return names


def compile_spirv(source, folder, names=False):
    """The shader's SPIR-V file, without debug names unless names."""
    raw, out = os.path.join(folder, "raw.spv"), os.path.join(folder, "out.spv")
    subprocess.run(["glslangValidator", "-V"] + ([] if names else ["-g0"]) +
                   ["--target-env", "vulkan1.3", "-o", raw, source],
                   check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["spirv-opt", "--eliminate-dead-functions", raw, "-o", out], check=True)
    return out


def compile_shader(source, folder):
    data = open(compile_spirv(source, folder), "rb").read()
    return struct.unpack("<%dI" % (len(data) // 4), data)


def spirv_cross():
    if os.environ.get("SPIRV_CROSS"):
        return os.environ["SPIRV_CROSS"]
    built = os.path.join(REPO, "itc_recomp", "out", "tools", "spirv-cross", "spirv-cross")
    return built if os.path.exists(built) else "spirv-cross"


# Vertex shaders: Y flipped to D3D's clip space, and gl_VertexIndex and
# gl_InstanceIndex with the draw's base vertex and first instance added from
# a constant block at b4 (D3D's SV_VertexID and SV_InstanceID leave them
# out; Vulkan's include them, and the shaders pass the index on as r0).
VERTEX_OPTIONS = ["--flip-vert-y", "--hlsl-support-nonzero-basevertex-baseinstance",
                  "--hlsl-basevertex-baseinstance-binding", "4", "0"]


def to_hlsl(spirv, vertex, interpolators=True):
    """The SPIR-V file as Shader Model 5 HLSL. With interpolators, both
    stages declare the same 16 interpolator slots (TEXCOORD0-15, first in
    the vertex shader's outputs and the pixel shader's inputs: D3D links the
    two by register, which follows declaration order; Vulkan by location),
    interpolator n written to or read from slot XE_SLOT_n if XE_SLOT_n_ON
    (else not written, or read as 0). Undefined: slot n, on, which is what
    the renderer gives (SpecializePort moves a location in both stages of a
    pair alike, so interpolator n always pairs with n)."""
    text = subprocess.run([spirv_cross(), "--hlsl", "--shader-model", "50"] +
                          (VERTEX_OPTIONS if vertex else []) + [spirv],
                          check=True, stdout=subprocess.PIPE, text=True).stdout
    if not interpolators:
        return text
    struct_name = "SPIRV_Cross_Output" if vertex else "SPIRV_Cross_Input"
    match = re.search(r"^struct %s\n\{\n.*?^\};\n" % struct_name, text, re.M | re.S)
    if not match:
        return text  # no interpolators
    # (name, array size or "" for one, first slot)
    members = re.findall(r"^    float4 (\w+)(?:\[(\d+)\])? : TEXCOORD(\d+);\n", match.group(0),
                         re.M)
    if not members:
        return text
    block = re.sub(r"^    float4 \w+(\[\d+\])? : TEXCOORD\d+;\n", "", match.group(0), flags=re.M)
    slots = "".join("    float4 xe_slot_%d : TEXCOORD%d;\n" % (k, k) for k in range(16))
    block = block.replace("{\n", "{\n" + slots, 1)
    body = text[match.end():]
    for name, size, k in members:
        if size:  # an array (a pixel shader's): an element a slot
            if vertex:
                raise SystemExit("an array output %s" % name)
            pattern = r"^(\s*)(\w+) = stage_input\.%s;$" % name

            def elements(m, name=name, size=int(size), first=int(k)):
                lines = []
                for i in range(size):
                    lines += ["#if XE_SLOT_%d_ON" % (first + i),
                              "%s%s[%d] = stage_input.XE_SLOT_%d;" % (m.group(1), m.group(2), i,
                                                                      first + i),
                              "#else", "%s%s[%d] = 0.0f.xxxx;" % (m.group(1), m.group(2), i),
                              "#endif"]
                return "\n".join(lines)
            body, count = re.subn(pattern, elements, body, flags=re.M)
            if count != 1:
                raise SystemExit("interpolator %s: %d copies found" % (name, count))
            continue
        if vertex:
            pattern = r"^(\s*)stage_output\.%s = (.+);$" % name
            replacement = ("#if XE_SLOT_%s_ON\n\\1stage_output.XE_SLOT_%s = \\2;\n#endif" %
                           (k, k))
        else:
            pattern = r"^(\s*)(\w+) = stage_input\.%s;$" % name
            replacement = ("#if XE_SLOT_%s_ON\n\\1\\2 = stage_input.XE_SLOT_%s;\n#else\n"
                           "\\1\\2 = 0.0f.xxxx;\n#endif" % (k, k))
        body, count = re.subn(pattern, replacement, body, flags=re.M)
        if count != 1:
            raise SystemExit("interpolator %s: %d copies found" % (name, count))
    prelude = ["// The interpolator slots (to_hlsl in compile_game.py): interpolator n in",
               "// slot XE_SLOT_n if XE_SLOT_n_ON, as the renderer defines them."]
    for k in range(16):
        prelude += ["#ifndef XE_SLOT_%d" % k, "#define XE_SLOT_%d xe_slot_%d" % (k, k),
                    "#define XE_SLOT_%d_ON 1" % k, "#endif"]
    return "\n".join(prelude) + "\n" + text[:match.start()] + block + body


def check_hlsl(files):
    """Compiles HLSL files ((profile, path) pairs) with D3DCompile under Wine;
    False if any fails."""
    exe = os.path.join(REPO, "itc_recomp", "out", "tools", "hlsl_check.exe")
    if not os.path.exists(exe):
        raise SystemExit("build tools/hlsl_check first (its build.sh)")
    env = dict(os.environ, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=")
    env.setdefault("WINEPREFIX", os.path.join(REPO, "itc_recomp", "out", "wineprefix"))
    result = subprocess.run(["wine", exe] + ["%s:%s" % (p, f) for p, f in files], env=env,
                            stdout=subprocess.PIPE, text=True)
    print(result.stdout.strip().splitlines()[-1] if result.returncode == 0 else result.stdout)
    return result.returncode == 0


def hlsl_header(comment, shaders):
    """A header of raw string literals: shaders is (name, text) pairs."""
    lines = comment + ["#pragma once"]
    for name, text in shaders:
        if ")hlsl\"" in text:
            raise SystemExit("%s's HLSL holds the literal's end" % name)
        lines.append("inline constexpr char k_hlsl_%s[] = R\"hlsl(%s)hlsl\";" % (name, text))
    return "\n".join(lines) + "\n"


def hlsl_table(shaders):
    """The game shaders' HLSL by their SPIR-V (the port table's GamePort::spirv),
    for shader_ports.cpp."""
    lines = ["", '#include "generated_game_shaders.h"', "", "namespace native {", "",
             "struct GamePortHlsl {", "  const uint32_t* spirv;", "  const char* hlsl;", "};", "",
             "inline constexpr GamePortHlsl kGamePortsHlsl[] = {"]
    for name, _ in shaders:
        lines.append("  {k_%s, k_hlsl_%s}," % (name, name))
    lines += ["};", "", "}  // namespace native", ""]
    return "\n".join(lines)


# --scenery_batches (native/merged_draws.h): merged/course_merged.frag, once
# for each layout of model.vert's interpolators the course's vertex shaders
# write, and the tables that say which course shader is which: a vertex
# shader's layout and what it writes, a pixel shader's features and what it
# reads (bits as merged_draws.cpp's kMerged*).
MERGED_OUTPUTS = [("WORLD_POSITION_REG", "POSITION_REG", 1), ("NORMAL_REG", "NORMAL_REG", 2),
                  ("TANGENT_REG", "TANGENT_REG", 4), ("UV0_REG", "UV0_REG", 8),
                  ("UV1_REG", "UV1_REG", 16), ("COURSE_LIGHTS_REG", "COURSE_LIGHTS_REG", 32),
                  ("COLOR_REG", "COLOR_REG", 64), ("SHADOW_REG", "SHADOW_REG", 128)]
# --merged_car_parts: merged/car_merged.frag's feature bits for lit.frag's and
# unlit.frag's defines (the shaders with others aren't merged).
CAR_FEATURES = [("NORMALIZE_NORMAL", 1 << 1), ("TX0_UV", 1 << 2), ("TX1_UV", 1 << 3),
                ("TX1_OVER", 1 << 4), ("BASE_COLOR", 1 << 5), ("BASE_ALPHA", 1 << 6),
                ("BASE_COLOR_OVER", 1 << 7), ("SPECULAR", 1 << 8), ("TWO_SIDED", 1 << 10),
                ("BACKLIT_HIGHLIGHT", 1 << 11), ("REFLECTION_MASK", 1 << 12),
                ("FRESNEL", 1 << 14), ("SPECULAR_ALPHA", 1 << 15),
                ("SPHERE_NORMALIZE", 1 << 16), ("ENV_SPHERE", 1 << 17),
                ("PROJTEX_CLAMP", 1 << 18), ("ALPHA_SATURATE", 1 << 19),
                ("FIXED_LIGHTS", 1 << 20), ("SHADOW_REG", 1 << 22)]
CAR_UNSUPPORTED = ("ENV_CUBE", "TX2_UV", "BTX0_UV", "SPTX0_UV", "TANGENT_REG", "UV2_REG",
                   "DIRECTIONAL_COUNT")


def car_pixel_row(name, source, values, info):
    """(hash, features, reads) of a part shader merged/car_merged.frag draws, or None."""
    if any(k in values for k in CAR_UNSUPPORTED):
        return None
    if values.get("TX0_UV", "uv0") != "uv0" or values.get("TX1_UV", "uv1") != "uv1":
        return None
    if values.get("POINT_COUNT", "2") != "2" or values.get("SPECULAR_FLOOR", "0.0") != "0.0":
        return None
    features = 1 if source == "materials/unlit.frag" else 0
    for define, bit in CAR_FEATURES:
        if define in values:
            features |= bit
    if "SPECULAR_FLOOR" in values:
        features |= 1 << 9
    if values.get("REFLECTION_MASK") == "uv1":
        features |= 1 << 13
    elif values.get("REFLECTION_MASK", "uv0") != "uv0":
        return None
    if "POINT_COUNT" in values:
        features |= 1 << 21
    names = {c["name"] for c in info["constants"]} if info else set()
    if not info:
        return None
    features |= (1 << 23) if "DLightDir" in names else 0
    features |= (1 << 24) if "PntLightPos" in names else 0
    features |= (1 << 25) if "ModTexAlpha" in names else 0
    reads = 0
    for vertex_name, pixel_name, bit in MERGED_OUTPUTS:
        if pixel_name in values:
            reads |= bit
    return (int(name[3:], 16), features, reads)


MERGED_FEATURES = [("DETAIL_ADD", 1 << 5), ("DETAIL_BLEND", 1 << 6), ("VERTEX_ALPHA", 1 << 7),
                   ("SHADE_BASE", 1 << 8), ("SHADE_DETAIL", 1 << 9), ("SHADE_RESULT", 1 << 10)]


def merged_tables():
    """(layouts: [(name, defines)], vertex rows, pixel rows) from variants.txt."""
    variants = read_variants()
    shaders = {i["hash"]: i for i in json.load(open(os.path.join(GAME, "shaders.json")))}
    layouts, vertex_rows, pixel_rows, car_rows = [], [], [], []
    part_rows = []  # (name, port lookup hash, info, source, defines): PART_MATRICES versions
    word_rows = []  # the same: MATERIAL_WORD versions (the course's)
    for name, (source, defines) in sorted(variants.items()):
        values = dict(d.split("=", 1) if "=" in d else (d, "") for d in defines)
        if source == "vertex/model.vert" and "POSITION" in values and not any(
                k in values for k in ("CLIP_POSITION_REG", "OLD_CLIP_POSITION_REG")):
            outputs = 0
            layout = []
            for vertex_name, pixel_name, bit in MERGED_OUTPUTS:
                if vertex_name in values:
                    outputs |= bit
                    layout.append("%s=%s" % (pixel_name, values[vertex_name]))
            if layout not in [l for _, l in layouts]:
                layouts.append(("merged_%d" % len(layouts), layout))
            index = [l for _, l in layouts].index(layout)
            # Found by the port's lookup hash (the layout-free one).
            lookup = shaders.get(name[3:].upper(), {}).get("lookup_hash") or name[3:]
            vertex_rows.append((int(lookup, 16), index, outputs))
            info = shaders.get(name[3:].upper())
            if info and info["vertex_fetches"] and all(
                    f["fetch_constant"] == 95 for f in info["vertex_fetches"]):
                word_rows.append((name, int(lookup, 16), info, source, defines))
            if info and "COURSE_LIGHTS_REG" not in values:
                registers = {c["name"]: (c["register"], c["count"]) for c in info["constants"]
                             if c["set"] == "float4"}
                # c0-c7 a part's (matWVPVS, matWorldVS); c128-c255 the parts'.
                if registers.get("matWVPVS") == (0, 4) and \
                        registers.get("matWorldVS", (4, 4)) == (4, 4) and \
                        all(r + n <= 128 for r, n in registers.values()):
                    part_rows.append((name, int(lookup, 16), info, source, defines))
        elif source in ("materials/course.frag", "materials/course_projected.frag"):
            features = 1 if source.endswith("course_projected.frag") else 0
            features |= (1 << 1) if "POINT_LIGHTS" in values else 0
            features |= (1 << 2) if "ENV_CUBE" in values else 0
            features |= (1 << 3) if "COLOR_REG" in values else 0
            features |= (1 << 4) if "TX1_UV" in values else 0
            features |= (1 << 11) if "BTX0_UV" in values else 0
            for define, bit in MERGED_FEATURES:
                if define in values:
                    features |= bit
            reads = 0
            for vertex_name, pixel_name, bit in MERGED_OUTPUTS:
                if pixel_name == "SHADOW_REG":
                    continue  # the course's is COURSE_LIGHTS_REG's
                if pixel_name in values or (pixel_name == "COURSE_LIGHTS_REG" and
                                            "SHADOW_REG" in values):
                    reads |= bit
            pixel_rows.append((int(name[3:], 16), features, reads))
        elif source in ("materials/lit.frag", "materials/unlit.frag"):
            row = car_pixel_row(name, source, values, shaders.get(name[3:].upper()))
            if row:
                car_rows.append(row)
    return layouts, vertex_rows, pixel_rows, car_rows, part_rows, word_rows


def write_merged(folder):
    """generated_merged_shaders.h: each layout's SPIR-V and HLSL of the course's and the
    car's merged shaders, and the tables."""
    layouts, vertex_rows, pixel_rows, car_rows, part_rows, word_rows = merged_tables()
    sources = os.path.join(folder, "merged_sources")
    os.makedirs(sources, exist_ok=True)
    for path in INCLUDES:
        shutil.copy(path, sources)
    lines = ["// Generated by src/native/glsl/compile_game.py from merged/course_merged.frag,",
             "// merged/car_merged.frag and the variants.txt files; don't edit.", "#pragma once",
             "#include <cstdint>", "", "namespace native {", ""]
    hlsl = []
    families = [("", "course_merged.frag"), ("car_", "car_merged.frag")]
    for name, layout in layouts:
        for prefix, frag in families:
            text = ["#version 450", "#extension GL_GOOGLE_include_directive : require",
                    "#define XE_PIXEL", "#define XE_FLOAT_CONSTANTS 256",
                    '#include "xe_interface.glsl"']
            text += ["#define %s" % d.replace("=", " ", 1) for d in layout]
            text.append('#include "%s"' % frag)
            source = os.path.join(sources, prefix + name + ".frag")
            open(source, "w", newline="\n").write("\n".join(text) + "\n")
            words = compile_shader(source, folder)
            rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
            lines.append("// %s%s" % (prefix, " ".join(layout)))
            lines.append("inline constexpr uint32_t k_%s%s[] = {\n%s};" % (
                prefix, name, ",\n".join(rows)))
            text = to_hlsl(compile_spirv(source, folder, names=True), False)
            # Its samplers from s0 (D3D11 has 16 sampler slots; the renderer
            # binds them from 0 for this shader, ShaderDesc's samplers_at_zero).
            first = min(int(n) for n in re.findall(r"register\(s(\d+)\)", text))
            text = re.sub(r"register\(s(\d+)\)",
                          lambda m: "register(s%d)" % (int(m.group(1)) - first), text)
            # The position where the vertex shader has it (after its 16 slots):
            # D3D11 drivers other than DXVK match a stage's inputs to the
            # previous stage's outputs by register.
            # (A layout reading no interpolators: first.)
            marker = "    float4 xe_slot_15 : TEXCOORD15;\n"
            if marker not in text:
                marker = "struct SPIRV_Cross_Input\n{\n"
            if text.count(marker) != 1 or "SV_Position" in text:
                raise SystemExit("%s%s: no input to put the position after" % (prefix, name))
            text = text.replace(marker, marker + "    float4 xe_position : SV_Position;\n")
            hlsl.append((prefix + name, text))
    # The car's part vertex shaders (vertex/model.vert with PART_MATRICES).
    for name, _, info, source, defines in part_rows:
        path = os.path.join(sources, "part_" + name + ".vert")
        open(path, "w", newline="\n").write(header(info, source, defines, part=True))
        words = compile_shader(path, folder)
        rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
        lines.append("inline constexpr uint32_t k_part_%s[] = {\n%s};" % (name, ",\n".join(rows)))
        hlsl.append(("part_" + name, to_hlsl(compile_spirv(path, folder, names=True), True)))
    # The course's material word vertex shaders (vertex/model.vert with
    # MATERIAL_WORD_REG).
    for name, _, info, source, defines in word_rows:
        path = os.path.join(sources, "word_" + name + ".vert")
        open(path, "w", newline="\n").write(header(info, source, defines, word=True))
        words = compile_shader(path, folder)
        rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
        lines.append("inline constexpr uint32_t k_word_%s[] = {\n%s};" % (name, ",\n".join(rows)))
        hlsl.append(("word_" + name, to_hlsl(compile_spirv(path, folder, names=True), True)))
    lines += ["", "#if defined(_WIN32)"]
    for name, text in hlsl:
        if ")hlsl\"" in text:
            raise SystemExit("%s's HLSL holds the literal's end" % name)
        lines.append("inline constexpr char k_hlsl_%s[] = R\"hlsl(%s)hlsl\";" % (name, text))
    lines += ["#endif", "", "struct MergedLayout {", "  const uint32_t* spirv;",
              "  uint32_t spirv_words;", "  const char* hlsl;",
              "  // merged/car_merged.frag's", "  const uint32_t* car_spirv;",
              "  uint32_t car_spirv_words;", "  const char* car_hlsl;", "};",
              "inline constexpr MergedLayout kMergedLayouts[] = {"]
    for name, _ in layouts:
        lines.append("  {k_%s, uint32_t(sizeof(k_%s) / 4),\n#if defined(_WIN32)\n   k_hlsl_%s,\n"
                     "#else\n   nullptr,\n#endif\n"
                     "   k_car_%s, uint32_t(sizeof(k_car_%s) / 4),\n#if defined(_WIN32)\n"
                     "   k_hlsl_car_%s\n#else\n   nullptr\n#endif\n  }," % (
                         name, name, name, name, name, name))
    lines += ["};", "", "// A model vertex shader (its port's lookup hash): its layout and what it writes.",
              "struct MergedVertexShader {", "  uint64_t hash;", "  uint32_t layout, outputs;",
              "};", "inline constexpr MergedVertexShader kMergedVertexShaders[] = {"]
    lines += ["  {0x%016XULL, %d, 0x%X}," % row for row in vertex_rows]
    lines += ["};", "", "// A course pixel shader (its hash): its features and what it reads.",
              "struct MergedPixelShader {", "  uint64_t hash;", "  uint32_t features, reads;",
              "};", "inline constexpr MergedPixelShader kMergedPixelShaders[] = {"]
    lines += ["  {0x%016XULL, 0x%X, 0x%X}," % row for row in pixel_rows]
    lines += ["};", "", "// A car part pixel shader (its hash): merged/car_merged.frag's features",
              "// and what it reads.",
              "inline constexpr MergedPixelShader kCarMergedPixelShaders[] = {"]
    lines += ["  {0x%016XULL, 0x%X, 0x%X}," % row for row in car_rows]
    lines += ["};", "",
              "// A car part vertex shader (its port's lookup hash): vertex/model.vert with",
              "// PART_MATRICES, its vertex fetch PART last (a word of fetch constant",
              "// fetch_constant's stream); and a course one with MATERIAL_WORD_REG, its",
              "// vertex fetch MATERIAL_WORD last.",
              "struct CarPartVertexShader {", "  uint64_t hash;", "  const uint32_t* spirv;",
              "  uint32_t spirv_words;", "  const char* hlsl;", "  uint32_t fetch_constant;", "};",
              "inline constexpr CarPartVertexShader kCarPartVertexShaders[] = {"]
    for name, lookup, _, _, _ in part_rows:
        lines.append("  {0x%016XULL, k_part_%s, uint32_t(sizeof(k_part_%s) / 4),\n"
                     "#if defined(_WIN32)\n   k_hlsl_part_%s,\n#else\n   nullptr,\n#endif\n"
                     "   94},"  % (lookup, name, name, name))
    lines += ["};", "inline constexpr CarPartVertexShader kCourseWordVertexShaders[] = {"]
    for name, lookup, _, _, _ in word_rows:
        lines.append("  {0x%016XULL, k_word_%s, uint32_t(sizeof(k_word_%s) / 4),\n"
                     "#if defined(_WIN32)\n   k_hlsl_word_%s,\n#else\n   nullptr,\n#endif\n"
                     "   95},"  % (lookup, name, name, name))
    lines += ["};", "", "}  // namespace native", ""]
    open(os.path.join(HERE, "..", "generated_merged_shaders.h"), "w", newline="\n").write(
        "\n".join(lines))
    print("%d merged layouts compiled, %d car pixel shaders, %d car part vertex shaders, "
          "%d course word vertex shaders" % (len(layouts), len(car_rows), len(part_rows),
                                             len(word_rows)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--emit", help="write the full sources to this folder instead")
    parser.add_argument("--merged-only", action="store_true",
                        help="only write generated_merged_shaders.h")
    parser.add_argument("--check-hlsl", action="store_true",
                        help="compile every HLSL shader with D3DCompile under Wine")
    args = parser.parse_args()
    if args.emit:
        os.makedirs(args.emit, exist_ok=True)
        print("%d shaders written" % len(write_sources(args.emit)))
        return
    if args.merged_only:
        with tempfile.TemporaryDirectory() as folder:
            write_merged(folder)
        return
    lines = ["// Generated by src/native/glsl/compile_game.py from game/ and the hand-written",
             "// shaders (materials/, post/, boot/, vertex/);",
             "// don't edit.", "#pragma once", "#include <cstdint>"]
    hlsl = []
    with tempfile.TemporaryDirectory() as folder:
        sources = os.path.join(folder, "sources")
        os.makedirs(sources)
        names = write_sources(sources)
        checks = []
        for file_name in names:
            name = os.path.splitext(file_name)[0]
            source = os.path.join(sources, file_name)
            words = compile_shader(source, folder)
            rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
            lines.append("inline constexpr uint32_t k_game_%s[] = {\n%s};" % (name, ",\n".join(rows)))
            vertex = file_name.endswith(".vert")
            text = to_hlsl(compile_spirv(source, folder, names=True), vertex)
            hlsl.append(("game_" + name, text))
            path = os.path.join(folder, name + ".hlsl")
            open(path, "w", newline="\n").write(text)
            checks.append(("vs_5_0" if vertex else "ps_5_0", path))
        if args.check_hlsl and not check_hlsl(checks):
            raise SystemExit("an HLSL shader didn't compile; nothing written")
    open(os.path.join(HERE, "..", "generated_game_shaders.h"), "w", newline="\n").write(
        "\n".join(lines) + "\n")
    open(os.path.join(HERE, "..", "generated_game_shaders_hlsl.h"), "w", newline="\n").write(
        hlsl_header(["// Generated by src/native/glsl/compile_game.py: the game's shaders as HLSL",
                     "// (Shader Model 5) for the D3D11 backend, through SPIRV-Cross; don't edit."],
                    hlsl) + hlsl_table(hlsl))
    with tempfile.TemporaryDirectory() as folder:
        write_merged(folder)
    print("%d shaders compiled (%d written by hand)" % (len(names), len(read_variants())))


if __name__ == "__main__":
    main()
