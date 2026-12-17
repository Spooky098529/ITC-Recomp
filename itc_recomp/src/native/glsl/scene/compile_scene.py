"""Compiles the course's programs (docs/shader-rework.md, step 3) into
../../generated_scene_course.h and ../../generated_scene_course_hlsl.h,
checked in so the build doesn't need a shader compiler. Run from anywhere
after changing a hand-written course shader, its variants or
draws/course.h:

    python3 compile_scene.py [--check-hlsl] [--list]

A program is one of the course's shader pairs (a model file's vertex shader,
file N, and its pixel shader, file N + 1, in game/shaders.json's found_in)
whose vertex shader is a vertex/model.vert variant with a layer version and
whose pixel shader is a materials/course*.frag variant: the pairs the merged
course groups draw with today. Each gets a scene version of both shaders:
the same hand-written shading code (vertex/model.vert, materials/*.glsl and
*.frag, with the variant's defines), a different header in front:
- the D3D names mapped to slots of our uniform blocks, at draws/course.h's
  slots (read from that file: block 0 the pass, 2 the lights, 3 the
  material; set 1, bindings 0, 2 and 3; HLSL b0, b2, b3);
- typed vertex inputs at draws::course::vertex's locations in place of the
  360's vertex fetches (HLSL TEXCOORD<location>), with the vertex's layers
  and texture offsets read as the layer versions read them;
- plain textures (2D arrays, cube maps) and samplers, set 3: the textures in
  the order of their sampler stages, then a sampler each.
The vertex side's helpers are scene/vertex.glsl (compiled in place of
vertex/vertex.glsl), both stages' scene/scene_interface.glsl (in place of
game/xe_interface.glsl).

Optional slots: when draws/course.h declares pass::kNdcOffset,
pass::kColorScale, lights::kReaderScales or material::kAlphaTest, the
shaders read them (SCENE_PASS_NDC_OFFSET and the others in
scene_interface.glsl and vertex.glsl); else they do without.

--list prints the programs (and draws::Program's entries for them).
--check-hlsl also compiles every HLSL shader with D3DCompile under Wine.

Needs what compile_game.py needs (glslangValidator, spirv-opt, spirv-cross),
whose functions it uses."""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
GLSL = os.path.dirname(HERE)
NATIVE = os.path.dirname(GLSL)
sys.path.insert(0, GLSL)
import compile_game  # noqa: E402

COURSE_H = os.path.join(NATIVE, "..", "draws", "course.h")
LAYERS_REG = compile_game.LAYERS_REG


def read_contract():
    """draws/course.h's constants: {namespace: {name: value}}."""
    text = open(COURSE_H).read()
    contract = {}
    for match in re.finditer(r"namespace (\w+) \{(.*?)\}  // namespace \1", text, re.S):
        values = dict((name, int(value)) for name, value in re.findall(
            r"constexpr uint32_t (k\w+) = (\d+);", match.group(2)))
        contract[match.group(1)] = values
    for block in ("pass", "lights", "material", "vertex"):
        if block not in contract:
            raise SystemExit("draws/course.h has no namespace %s" % block)
    return contract


# Vertex attributes: the variant's define, the input's name, its type and
# draws::course::vertex's constant (its location below).
ATTRIBUTES = [
    ("POSITION", "in_position", "vec4", "kPosition"),
    ("NORMAL", "in_normal", "vec4", "kNormal"),
    ("TANGENT", "in_tangent", "vec4", "kTangent"),
    ("COLOR", "in_color", "vec4", "kColor"),
    ("UV0", "in_uv0", "vec2", "kUv0"),
    ("UV1", "in_uv1", "vec2", "kUv1"),
    ("UV2", "in_uv2", "vec2", "kUv2"),
]
LAYER_ATTRIBUTES = [
    ("LAYERS", "in_layers", "uvec2", "kLayers"),
    ("LAYERS_1", "in_offsets01", "vec4", "kOffsets01"),
    ("LAYERS_2", "in_offsets23", "vec4", "kOffsets23"),
]
# Locations, in course.h's order (its comments: location 0 to 9).
LOCATIONS = {name: n for n, (_, _, _, name) in enumerate(ATTRIBUTES + LAYER_ATTRIBUTES)}


def vertex_slot(c, contract, used):
    """A vertex shader's float constant (D3DX table entry) as GLSL: a slot of
    one of our blocks, or what stands in for it. used: the mapped names."""
    register, name = c["register"], c["name"]
    p, l, m = contract["pass"], contract["lights"], contract["material"]
    if (register, c["count"]) == (0, 4):
        used.append("%s (VS c0-c3) -> pass[kViewProjection]" % name)
        return "scene_pass[%d + (i)]" % p["kViewProjection"]
    if (register, c["count"]) == (4, 4):
        used.append("%s (VS c4-c7) -> the identity" % name)
        return "kSceneIdentity[i]"
    if register == 8:
        used.append("%s (VS c8) -> pass[kEye]" % name)
        return "scene_pass[%d + (i)]" % p["kEye"]
    if 9 <= register and register + c["count"] <= 13:
        used.append("%s (VS c%d) -> the vertex's offsets" % (name, register))
        return "xe_vertex_offsets[%d + (i)]" % (register - 9)
    if register == 13:
        used.append("%s (VS c13) -> material[kMatColorVS]" % name)
        return "scene_material[%d + (i)]" % m["kMatColorVS"]
    if 70 <= register and register + c["count"] <= 78:
        used.append("%s (VS c%d) -> lights[kTextureProjection]" % (name, register))
        return "scene_lights[%d + (i)]" % (l["kTextureProjection"] + register - 70)
    if register == 86:
        used.append("%s (VS c86) -> pass[kRange]" % name)
        return "scene_pass[%d + (i)]" % p["kRange"]
    if 87 <= register and register + c["count"] <= 91:
        used.append("%s (VS c%d) -> lights[kProjector]" % (name, register))
        return "scene_lights[%d + (i)]" % (l["kProjector"] + register - 87)
    if 119 <= register and register + c["count"] <= 135:
        used.append("%s (VS c%d) -> lights[kProjectorMasks]" % (name, register))
        return "scene_lights[%d + (i)]" % (l["kProjectorMasks"] + register - 119)
    return None


def pixel_slot(c, contract, used):
    """A pixel shader's float constant as GLSL, as vertex_slot."""
    register, count, name = c["register"], c["count"], c["name"]
    p, l, m = contract["pass"], contract["lights"], contract["material"]
    end = register + count
    if end <= 4:
        used.append("%s (PS c%d) -> pass[kView]" % (name, register))
        return "scene_pass[%d + (i)]" % (p["kView"] + register)
    if register == 4 and count == 1:
        used.append("%s (PS c4) -> pass[kEye]" % name)
        return "scene_pass[%d + (i)]" % p["kEye"]
    first = l["kPixelC0"]
    if first <= register and end <= first + 58:
        used.append("%s (PS c%d) -> lights[kPixelFirst + %d]" % (name, register, register - first))
        return "scene_lights[%d + (i)]" % (l["kPixelFirst"] + register - first)
    single = {63: ("scene_material", "kBaseColor", m), 64: ("scene_material", "kMatParam", m),
              65: ("scene_material", "kMatAmbientDiffuse", m),
              66: ("scene_material", "kMatSpecularColor", m),
              67: ("scene_material", "kModTexAlpha", m), 76: ("scene_material", "kPixelC76", m),
              77: ("scene_lights", "kShadowMapSize", l)}
    if count == 1 and register in single:
        block, slot, values = single[register]
        used.append("%s (PS c%d) -> %s[%s]" % (name, register, block[6:], slot))
        return "%s[%d + (i)]" % (block, values[slot])
    if 68 <= register and end <= 70:
        used.append("%s (PS c%d) -> lights[kProjectionPos]" % (name, register))
        return "scene_lights[%d + (i)]" % (l["kProjectionPos"] + register - 68)
    return None


def textures_of(info):
    """The shader's textures in binding order: (sampler stage, name, cube),
    by stage, and the other names of each stage."""
    names = {}
    aliases = []
    for c in info["constants"]:
        if c["set"] == "sampler":
            if c["register"] in names:
                aliases.append((c["name"], names[c["register"]]))
            else:
                names[c["register"]] = c["name"]
    views = sorted(info["textures"], key=lambda t: t["fetch_constant"])
    return [(t["fetch_constant"], names[t["fetch_constant"]], t["view"] == "cube")
            for t in views], aliases


def scene_header(info, source, defines, contract, used):
    """The lines in front of a scene version of a hand-written shader."""
    pixel = info["stage"] == "ps"
    p, l, m = contract["pass"], contract["lights"], contract["material"]
    lines = ["#version 450",
             "#extension GL_GOOGLE_include_directive : require",
             "// Scene version of shader %s (%s), made from %s by scene/compile_scene.py." % (
                 info["hash"], info["part_id"] or "game", source),
             "#define XE_PIXEL" if pixel else "#define XE_VERTEX",
             "#define SCENE_PASS_SLOTS %d" % p["kSlots"],
             "#define SCENE_LIGHTS_SLOTS %d" % l["kSlots"],
             "#define SCENE_MATERIAL_SLOTS %d" % m["kSlots"],
             "#define SCENE_LIGHTS_COUNTS %d" % l["kCounts"]]
    optional = [("pass", "kNdcOffset", "SCENE_PASS_NDC_OFFSET"),
                ("pass", "kColorScale", "SCENE_PASS_COLOR_SCALE"),
                ("lights", "kReaderScales", "SCENE_LIGHTS_READER_SCALES"),
                ("material", "kAlphaTest", "SCENE_MATERIAL_ALPHA_TEST")]
    for block, name, define in optional:
        if name in contract[block]:
            lines.append("#define %s %d" % (define, contract[block][name]))
    if pixel:
        lines.append("#define XE_LAYERS_REG %d" % LAYERS_REG)
    lines.append('#include "scene_interface.glsl"')
    # (xe_vertex_offsets, TexOffsetVS's stand-in, is model.vert's own, under
    # LAYERS.)
    for c in info["constants"]:
        if c["set"] == "float4":
            slot = (pixel_slot if pixel else vertex_slot)(c, contract, used)
            if slot is None:
                raise SystemExit("%s: %s (c%d, %d) has no slot in draws/course.h" % (
                    info["hash"], c["name"], c["register"], c["count"]))
            lines.append("#define %s_COUNT %d" % (c["name"], c["count"]))
            lines.append("#define %s_REG %d" % (c["name"], c["register"]))
            if c["count"] == 1:
                lines.append("#define %s %s" % (c["name"], slot.replace("(i)", "0")))
            else:
                lines.append("#define %s(i) %s" % (c["name"], slot))
        elif c["set"] == "bool":
            if not pixel or c["register"] != 0:
                raise SystemExit("%s: bool %s (b%d) has no slot in draws/course.h" % (
                    info["hash"], c["name"], c["register"]))
            used.append("%s (PS b0) -> pass[kFlags].x" % c["name"])
            lines.append("#define %s (scene_pass[%d].x != 0.0)" % (c["name"], p["kFlags"]))
    textures, aliases = textures_of(info)
    if textures and not pixel:
        raise SystemExit("%s: a vertex shader with textures" % info["hash"])
    for binding, (stage, name, cube) in enumerate(textures):
        lines.append("layout(set = 3, binding = %d) uniform %s %s_view;" % (
            binding, "textureCube" if cube else "texture2DArray", name))
    for n, (stage, name, cube) in enumerate(textures):
        lines.append("layout(set = 3, binding = %d) uniform sampler %s_sampler;" % (
            len(textures) + n, name))
        lines.append("#define %s %s_view, %s_sampler, %du" % (name, name, name, stage))
    for name, same in aliases:
        lines.append("#define %s %s" % (name, same))
    if not pixel:
        values = dict(d.split("=", 1) if "=" in d else (d, None) for d in defines)
        kept = []
        for d in defines:
            key = d.split("=", 1)[0]
            if key not in [a[0] for a in ATTRIBUTES]:
                kept.append(d)
        defines = kept
        attributes = [a for a in ATTRIBUTES if a[0] in values] + LAYER_ATTRIBUTES
        for define, name, kind, constant in attributes:
            lines.append("layout(location = %d) in %s %s;" % (LOCATIONS[constant], kind, name))
            defines.append("%s=%s" % (define, name))
        defines.append("LAYERS_REG=%d" % LAYERS_REG)
    for d in defines:
        lines.append("#define %s" % d.replace("=", " ", 1))
    lines.append('#include "%s"' % os.path.basename(source))
    return "\n".join(lines) + "\n", textures


def course_pairs():
    """The course's shader pairs: (vertex info, vertex variant, pixel info,
    pixel variant), sorted by the two lookup hashes."""
    infos = json.load(open(os.path.join(GLSL, "game", "shaders.json")))
    variants = compile_game.read_variants()
    layered = {name for name, *_ in compile_game.layer_shaders()}
    by_file = {}
    for info in infos:
        for f in info["found_in"]:
            by_file.setdefault(f, []).append(info)
    pairs = {}
    for f, found in by_file.items():
        if not f[:8].isdigit():
            continue
        partner = "%08d.xpu" % (int(f[:8]) + 1)
        for v in found:
            vname = "vs_" + v["hash"]
            if v["stage"] != "vs" or vname not in layered or \
                    variants[vname][0] != "vertex/model.vert":
                continue
            for ps in by_file.get(partner, []):
                pname = "ps_" + ps["hash"]
                if ps["stage"] == "ps" and pname in variants and \
                        variants[pname][0].startswith("materials/course"):
                    key = (int(v["lookup_hash"], 16), int(ps["lookup_hash"], 16))
                    pairs[key] = (v, variants[vname], ps, variants[pname])
    return [pairs[k] for k in sorted(pairs)]


def program_name(v, ps):
    return "kCourse%s_%s" % (v["lookup_hash"][:8].upper(), ps["lookup_hash"][:8].upper())


def words_array(name, words):
    rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
    return "inline constexpr uint32_t k_scene_%s[] = {\n%s};" % (name, ",\n".join(rows))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check-hlsl", action="store_true",
                        help="compile every HLSL shader with D3DCompile under Wine")
    parser.add_argument("--list", action="store_true", help="print the programs only")
    args = parser.parse_args()
    contract = read_contract()
    pairs = course_pairs()
    if args.list:
        for v, (vsource, vdefines), ps, (psource, pdefines) in pairs:
            print("%s  vs_%s (%s, %s) + ps_%s (%s)" % (
                program_name(v, ps), v["hash"], v["lookup_hash"], vsource, ps["hash"], psource))
        return
    shaders = {}  # name -> (info, source, defines)
    for v, (vsource, vdefines), ps, (psource, pdefines) in pairs:
        shaders["vs_" + v["hash"]] = (v, vsource, vdefines)
        shaders["ps_" + ps["hash"]] = (ps, psource, pdefines)
    spirv, hlsl, checks, textures, used = {}, [], [], {}, []
    with tempfile.TemporaryDirectory() as folder:
        sources = os.path.join(folder, "sources")
        os.makedirs(sources)
        # The hand-written files, with ours in place of vertex.glsl and
        # xe_interface.glsl.
        for path in [os.path.join(GLSL, "vertex", "model.vert"),
                     os.path.join(HERE, "vertex.glsl"),
                     os.path.join(HERE, "scene_interface.glsl")] + \
                [os.path.join(GLSL, "materials", f) for f in os.listdir(
                    os.path.join(GLSL, "materials")) if f.endswith((".glsl", ".frag"))]:
            shutil.copy(path, sources)
        for name in sorted(shaders):
            info, source, defines = shaders[name]
            vertex = info["stage"] == "vs"
            text, textures[name] = scene_header(info, source, defines, contract, used)
            path = os.path.join(sources, "scene_%s.%s" % (name, "vert" if vertex else "frag"))
            open(path, "w", newline="\n").write(text)
            spirv[name] = compile_game.compile_shader(path, folder)
            code = compile_game.to_hlsl(compile_game.compile_spirv(path, folder, names=True),
                                        vertex)
            hlsl.append((name, code))
            hlsl_path = os.path.join(folder, name + ".hlsl")
            open(hlsl_path, "w", newline="\n").write(code)
            checks.append(("vs_5_0" if vertex else "ps_5_0", hlsl_path))
        if args.check_hlsl and not compile_game.check_hlsl(checks):
            raise SystemExit("an HLSL shader didn't compile; nothing written")

    lines = ["// Generated by src/native/glsl/scene/compile_scene.py: the course's programs",
             "// (docs/shader-rework.md, step 3), scene versions of the hand-written course",
             "// shaders reading draws/course.h's blocks; don't edit.",
             "#pragma once", "#include <cstdint>", "", '#include "draws/draws.h"', "",
             "namespace native::scene_course {", ""]
    for name in sorted(spirv):
        lines.append(words_array(name, spirv[name]))
    attributes_of = {}
    for name, (info, source, defines) in shaders.items():
        if info["stage"] == "vs":
            keys = [d.split("=", 1)[0] for d in defines]
            mask = 0
            for define, _, _, constant in ATTRIBUTES + LAYER_ATTRIBUTES:
                if define in keys or define.startswith("LAYERS"):
                    mask |= 1 << LOCATIONS[constant]
            attributes_of[name] = mask
    lines += ["",
              "// A program: its draws::Program, the replay's port hashes of the pair it",
              "// stands in for, its shaders (the HLSL's index in kHlsl, Windows only), the",
              "// vertex inputs it reads (a bit a location, draws::course::vertex's), and",
              "// its pixel textures in binding order (the game's sampler stage each takes;",
              "// cube a bit a binding).",
              "struct Program {",
              "  draws::Program program;",
              "  uint64_t vertex_hash, pixel_hash;",
              "  const uint32_t* vertex_spirv;",
              "  uint32_t vertex_words;",
              "  const uint32_t* pixel_spirv;",
              "  uint32_t pixel_words;",
              "  uint16_t vertex_hlsl, pixel_hlsl;",
              "  uint16_t attributes;",
              "  uint8_t texture_count;",
              "  uint8_t texture_stages[draws::kMaxTextures];",
              "  uint16_t cube_textures;",
              "  const char* name;",
              "};",
              "inline constexpr Program kPrograms[] = {"]
    hlsl_index = {name: n for n, (name, _) in enumerate(sorted(hlsl))}
    for v, _, ps, _ in pairs:
        vname, pname = "vs_" + v["hash"], "ps_" + ps["hash"]
        tex = textures[pname]
        if len(tex) > 12:
            raise SystemExit("%s: more textures than draws::kMaxTextures" % pname)
        stages = ", ".join(str(stage) for stage, _, _ in tex) or "0"
        cube = sum(1 << n for n, (_, _, c) in enumerate(tex) if c)
        lines.append("  {draws::Program::%s, 0x%sULL, 0x%sULL,\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   %d, %d, 0x%03X, %d, {%s}, 0x%X,\n"
                     "   \"%s + %s\"}," % (
                         program_name(v, ps), v["lookup_hash"].upper(),
                         ps["lookup_hash"].upper(), vname, vname, pname, pname,
                         hlsl_index[vname], hlsl_index[pname], attributes_of[vname], len(tex),
                         stages, cube, vname, pname))
    lines += ["};", "", "}  // namespace native::scene_course", ""]
    open(os.path.join(NATIVE, "generated_scene_course.h"), "w", newline="\n").write(
        "\n".join(lines))

    out = ["// Generated by src/native/glsl/scene/compile_scene.py: the course's programs as",
           "// HLSL (Shader Model 5) for the D3D11 backend, through SPIRV-Cross; don't edit.",
           "#pragma once", "", "namespace native::scene_course {", "", "#if defined(_WIN32)"]
    for name, text in sorted(hlsl):
        if ")hlsl\"" in text:
            raise SystemExit("%s's HLSL holds the literal's end" % name)
        out.append('inline constexpr char k_hlsl_scene_%s[] = R"hlsl(%s)hlsl";' % (name, text))
    out += ["", "// By kPrograms' vertex_hlsl and pixel_hlsl.",
            "inline constexpr const char* kHlsl[] = {"]
    out += ["    k_hlsl_scene_%s," % name for name, _ in sorted(hlsl)]
    out += ["};", "#endif", "", "}  // namespace native::scene_course", ""]
    open(os.path.join(NATIVE, "generated_scene_course_hlsl.h"), "w", newline="\n").write(
        "\n".join(out))

    print("%d programs, %d shaders compiled" % (len(pairs), len(shaders)))
    print("names mapped:")
    for line in sorted(set(used)):
        print("  " + line)


if __name__ == "__main__":
    main()
