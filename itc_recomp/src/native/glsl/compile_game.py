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
FOLDERS = ["materials", "post", "boot", "vertex"]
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


def header(info, source, defines, layers=False, parts=False):
    """The lines in front of a hand-written shader: the interface, the
    constants and textures by name, and the variant's defines. layers: a
    merged draw's layer version (docs/archived_docs/scenery-batches.md, merged objects):
    a vertex shader's three fetches after its own (fetch constant 95, the
    last ten words of stream 0's vertex: LAYERS in vertex/model.vert), the
    layers in interpolator 15 (a pixel shader's stages 0 and 1 read at
    them: XE_LAYERS_REG in xe_interface.glsl). parts: a car's layer version
    of a vertex shader (merged objects' cars): a fourth fetch, the vertex's
    part number (the word before the ten), picks c0-c7 from c128 + 8 * part
    (PART_MATRICES in vertex/model.vert), all 256 float registers given."""
    pixel = info["stage"] == "ps"
    lines = ["#version 450",
             "#extension GL_GOOGLE_include_directive : require",
             "// Shader %s (%s), made from %s by compile_game.py." % (
                 info["hash"], info["part_id"] or "game", source),
             "#define XE_PIXEL" if pixel else "#define XE_VERTEX"]
    if layers and pixel:
        lines.append("#define XE_LAYERS_REG %d" % LAYERS_REG)
    # Float constants: the registers from the lowest the shader reads to the
    # highest (all 256 when it indexes them by the loop counter), as the
    # renderer gives them; a constant's place is its register less the lowest.
    used = info["float_constants"]
    packed = list(range(256)) if info["relative_constants"] or parts else \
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
            lines.append("#define %s_REG %d" % (c["name"], c["register"]))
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
        if layers:
            first = len(fetches)
            fetches += [{"fetch_constant": 95}] * 3
            defines = list(defines) + ["LAYERS=%d" % first, "LAYERS_1=%d" % (first + 1),
                                       "LAYERS_2=%d" % (first + 2), "LAYERS_REG=%d" % LAYERS_REG]
            if parts:
                fetches += [{"fetch_constant": 95}]
                defines = list(defines) + ["PART_MATRICES", "PART=%d" % (first + 3)]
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


# The interpolator a merged draw's layer versions pass the layers in.
LAYERS_REG = 15


def car_part_shader(source, info, defines):
    """A model vertex shader a car's parts can draw with in one draw: c0-c7
    its only per-part constants (matWVPVS, matWorldVS) and every constant
    below c128 (PART_MATRICES's c128-c255)."""
    values = dict(d.split("=", 1) if "=" in d else (d, "") for d in defines)
    if source != "vertex/model.vert" or "POSITION" not in values or any(
            k in values for k in ("CLIP_POSITION_REG", "OLD_CLIP_POSITION_REG",
                                  "COURSE_LIGHTS_REG")):
        return False
    registers = {c["name"]: (c["register"], c["count"]) for c in info["constants"]
                 if c["set"] == "float4"}
    return registers.get("matWVPVS") == (0, 4) and \
        registers.get("matWorldVS", (4, 4)) == (4, 4) and \
        all(r + n <= 128 for r, n in registers.values())


def layer_shaders():
    """The shaders that get a layer version: the course's and the car's pixel
    shaders (materials/*.frag) and the model vertex shaders whose fetches are
    all fetch constant 95 (vertex/model.vert), and the car's part versions:
    (name, info, source, defines, parts)."""
    infos = {i["hash"]: i for i in json.load(open(os.path.join(GAME, "shaders.json")))}
    out = []
    for name, (source, defines) in sorted(read_variants().items()):
        info = infos.get(name[3:].upper())
        if not info:
            continue
        if source in ("materials/course.frag", "materials/course_projected.frag",
                      "materials/lit.frag", "materials/unlit.frag"):
            out.append((name, info, source, defines, False))
        elif source == "vertex/model.vert" and info["vertex_fetches"] and all(
                f["fetch_constant"] == 95 for f in info["vertex_fetches"]):
            out.append((name, info, source, defines, False))
            if car_part_shader(source, info, defines):
                out.append((name, info, source, defines, True))
    return out


def write_layers(folder):
    """generated_layer_shaders.h: the layer versions' SPIR-V and HLSL, by the
    port's lookup hash."""
    sources = os.path.join(folder, "layer_sources")
    os.makedirs(sources, exist_ok=True)
    for path in INCLUDES:
        shutil.copy(path, sources)
    lines = ["// Generated by src/native/glsl/compile_game.py: the layer versions of the",
             "// course's shaders (docs/archived_docs/scenery-batches.md, merged objects); don't edit.",
             "#pragma once", "#include <cstdint>", "", "namespace native {", ""]
    rows, hlsl = [], []
    for name, info, source, defines, parts in layer_shaders():
        vertex = info["stage"] == "vs"
        name = ("parts_" if parts else "") + name
        path = os.path.join(sources, "layers_%s.%s" % (name, "vert" if vertex else "frag"))
        open(path, "w", newline="\n").write(header(info, source, defines, layers=True,
                                                    parts=parts))
        words = compile_shader(path, folder)
        text = to_hlsl(compile_spirv(path, folder, names=True), vertex)
        data = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
        lines.append("inline constexpr uint32_t k_layers_%s[] = {\n%s};" % (name, ",\n".join(data)))
        hlsl.append(("layers_" + name, text))
        lookup = info.get("lookup_hash") or name[-16:]
        rows.append((int(lookup, 16) if isinstance(lookup, str) else lookup, name, parts))
    lines += ["", "#if defined(_WIN32)"]
    for name, text in hlsl:
        lines.append('inline constexpr char k_hlsl_%s[] = R"hlsl(%s)hlsl";' % (name, text))
    lines += ["#endif", "",
              "// A layer version: its port's lookup hash, SPIR-V and HLSL; parts a car's",
              "// (the part number's fetch, c128 + 8 * part).",
              "struct LayerShader {", "  uint64_t hash;", "  const uint32_t* spirv;",
              "  uint32_t spirv_words;", "  const char* hlsl;", "  bool parts;", "};",
              "inline constexpr LayerShader kLayerShaders[] = {"]
    for lookup, name, parts in rows:
        lines.append("  {0x%016XULL, k_layers_%s, uint32_t(sizeof(k_layers_%s) / 4),\n"
                     "#if defined(_WIN32)\n   k_hlsl_layers_%s,\n#else\n   nullptr,\n#endif\n"
                     "   %s},"
                     % (lookup, name, name, name, "true" if parts else "false"))
    lines += ["};", "", "}  // namespace native", ""]
    open(os.path.join(HERE, "..", "generated_layer_shaders.h"), "w", newline="\n").write(
        "\n".join(lines))
    print("%d layer versions compiled" % len(rows))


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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--emit", help="write the full sources to this folder instead")
    parser.add_argument("--check-hlsl", action="store_true",
                        help="compile every HLSL shader with D3DCompile under Wine")
    parser.add_argument("--layers-only", action="store_true",
                        help="only write generated_layer_shaders.h")
    args = parser.parse_args()
    if args.layers_only:
        with tempfile.TemporaryDirectory() as folder:
            write_layers(folder)
        return
    if args.emit:
        os.makedirs(args.emit, exist_ok=True)
        print("%d shaders written" % len(write_sources(args.emit)))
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
        write_layers(folder)
    print("%d shaders compiled (%d written by hand)" % (len(names), len(read_variants())))


if __name__ == "__main__":
    main()
