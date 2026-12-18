"""Compiles the course's programs (docs/shader-rework.md, step 3) into
../../generated_scene_course.h and ../../generated_scene_course_hlsl.h,
checked in so the build doesn't need a shader compiler. Run from anywhere
after changing a course shader (scene/course_<kind>.vert and .frag) or
draws/course.h:

    python3 compile_scene.py [--check-hlsl] [--list]

A program is a kind of course material and its variant (draws/course.h's
Kind and variant bits); the programs compiled are those ProgramOfPair gives
for the course's shared pairs (read from course.h). Each kind's shaders are
hand-written, one source a stage (KINDS below), the variant's switches
given as defines. In front of each source's code (after its #version line)
go course.h's constants as COURSE_<NAMESPACE>_<NAME> (pass::kColorScale is
COURSE_PASS_COLOR_SCALE), so the shaders' block sizes and slots follow it.

The generated header lists each program with its SPIR-V, its HLSL's index
(Windows), the vertex locations its vertex shader reads and its pixel
textures (count, cube bits), which scene_programs.cpp checks against
course.h's TexturesOf.

--list prints the programs. --check-hlsl also compiles every HLSL shader
with D3DCompile under Wine.

Needs glslangValidator, spirv-opt and spirv-cross (compile_game.py's
functions are used)."""
import argparse
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
GLSL = os.path.dirname(HERE)
NATIVE = os.path.dirname(GLSL)
sys.path.insert(0, GLSL)
import compile_game  # noqa: E402

COURSE_H = os.path.join(NATIVE, "..", "draws", "course.h")


def snake(name):
    """kColorScale -> COLOR_SCALE."""
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name[1:]).upper()


def read_contract(text):
    """course.h's block and vertex constants as #define lines, and the
    variant bits: (defines, {name: value})."""
    defines = []
    for match in re.finditer(r"namespace (\w+) \{(.*?)\}  // namespace \1", text, re.S):
        if match.group(1) not in ("pass", "lights", "material", "vertex"):
            continue
        for name, value in re.findall(r"constexpr uint32_t (k\w+) = (\d+);", match.group(2)):
            defines.append("#define COURSE_%s_%s %s" % (match.group(1).upper(), snake(name),
                                                        value))
    bits = {}
    match = re.search(r"namespace variant \{(.*?)\}  // namespace variant", text, re.S)
    for name, shift in re.findall(r"constexpr uint16_t (k\w+) = 1 << (\d+);", match.group(1)):
        bits[name] = 1 << int(shift)
    return defines, bits


def read_programs(text, bits):
    """The (kind, variant) pairs ProgramOfPair gives, sorted, each with its
    pairs."""
    body = re.search(r"constexpr Program ProgramOfPair\(uint32_t pair\) \{(.*?)\n\}", text,
                     re.S).group(1)
    names = dict(bits)
    for name, expr in re.findall(r"constexpr uint16_t (k\w+) = ([^;]+);", body):
        names[name] = evaluate(expr, names)
    programs = {}
    pairs = []
    for statement in re.split(r";", body):
        pairs += [int(p) for p in re.findall(r"case (\d+):", statement)]
        ret = re.search(r"return \{Kind::(k\w+),\s*([^}]+)\}", statement)
        if ret:
            key = (ret.group(1), evaluate(ret.group(2), names))
            programs.setdefault(key, []).extend(pairs)
            pairs = []
    return sorted(programs.items())


def evaluate(expr, names):
    value = 0
    for term in expr.split("|"):
        value |= names[term.strip()]
    return value


# Each kind: its sources and its variant bits' defines (vertex, pixel).
def defines_of(kind, variant, bits):
    on = lambda name: (variant & bits[name]) != 0  # noqa: E731
    vertex, pixel = [], []
    shades = [d for b, d in (("kShadeBase", "SHADE_BASE"), ("kShadeDetail", "SHADE_DETAIL"),
                             ("kShadeResult", "SHADE_RESULT")) if on(b)]
    detail = ["DETAIL_BLEND" if on("kDetailBlend") else "DETAIL_ADD"]
    if kind == "kVertexColor":
        if on("kTwoTextures"):
            vertex.append("TWO_TEXTURES")
            pixel += ["TWO_TEXTURES"] + detail
        if on("kVertexAlpha"):
            pixel.append("VERTEX_ALPHA")
        pixel += shades
    elif kind == "kVertexColorWorld":
        if not on("kTwoTextures"):
            raise SystemExit("vertex_color_world has two textures in every variant")
        pixel += detail
        if on("kVertexAlpha"):
            pixel.append("VERTEX_ALPHA")
        pixel += shades
        if on("kEnvCube"):
            pixel.append("ENV_CUBE")
        if on("kPointLights"):
            pixel.append("POINT_LIGHTS")
    elif kind == "kLitProjected":
        if on("kTwoTextures"):
            vertex.append("HAS_TX1")
            pixel += ["HAS_TX1"] + detail
        if on("kColor"):
            pixel.append("HAS_COLOR")
        pixel += shades
    elif kind == "kLitProjectedBump":
        if on("kTwoTextures"):
            vertex.append("TWO_UVS")
            pixel += ["TWO_UVS"] + detail
        if on("kColor"):
            pixel.append("VERTEX_COLOR")
        pixel += shades
    else:
        raise SystemExit("no shaders for kind %s" % kind)
    return vertex, pixel


SOURCES = {
    "kVertexColor": "course_vertex_color",
    "kVertexColorWorld": "course_vertex_color_world",
    "kLitProjected": "course_lit_projected",
    "kLitProjectedBump": "course_lit_projected_bump",
}


def preprocess(path, folder):
    """The source's text with its defines applied (glslangValidator -E)."""
    return subprocess.run(["glslangValidator", "-E", path], check=True, stdout=subprocess.PIPE,
                          text=True).stdout


def words_array(name, words):
    rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
    return "inline constexpr uint32_t k_scene_%s[] = {\n%s};" % (name, ",\n".join(rows))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check-hlsl", action="store_true",
                        help="compile every HLSL shader with D3DCompile under Wine")
    parser.add_argument("--list", action="store_true", help="print the programs only")
    args = parser.parse_args()
    text = open(COURSE_H).read()
    contract, bits = read_contract(text)
    programs = read_programs(text, bits)
    shaders = {}  # (source file, defines) -> name
    entries = []  # (kind, variant, pairs, vertex name, pixel name)
    for (kind, variant), pairs in programs:
        vdefines, pdefines = defines_of(kind, variant, bits)
        names = []
        for ext, defines, stage in (("vert", vdefines, "vs"), ("frag", pdefines, "ps")):
            key = ("%s.%s" % (SOURCES[kind], ext), tuple(defines))
            if key not in shaders:
                shaders[key] = "%s_%s_%d" % (SOURCES[kind][7:], stage,
                                             sum(1 for k in shaders if k[0] == key[0]))
            names.append(shaders[key])
        entries.append((kind, variant, pairs, names[0], names[1], vdefines, pdefines))
    if args.list:
        for kind, variant, pairs, vname, pname, vdefines, pdefines in entries:
            print("%s variant 0x%03X (pairs %s): %s [%s] + %s [%s]" % (
                kind, variant, " ".join(map(str, pairs)), vname, " ".join(vdefines), pname,
                " ".join(pdefines)))
        return

    spirv, hlsl, checks, info = {}, {}, [], {}
    with tempfile.TemporaryDirectory() as folder:
        for (source, defines), name in sorted(shaders.items(), key=lambda s: s[1]):
            code = open(os.path.join(HERE, source)).read()
            head = ["// Made from scene/%s by scene/compile_scene.py." % source] + contract + \
                ["#define %s" % d for d in defines]
            code, n = re.subn(r"^#version 450\n", lambda m: m.group(0) + "\n".join(head) + "\n",
                              code, count=1, flags=re.M)
            if not n:
                raise SystemExit("%s has no #version 450 line" % source)
            vertex = source.endswith(".vert")
            path = os.path.join(folder, "%s.%s" % (name, "vert" if vertex else "frag"))
            open(path, "w", newline="\n").write(code)
            flat = preprocess(path, folder)
            if vertex:
                mask = 0
                for location in re.findall(r"layout\s*\(\s*location\s*=\s*(\d+)\s*\)\s*in\b", flat):
                    mask |= 1 << int(location)
                info[name] = mask
            else:
                views = re.findall(r"uniform\s+(texture2DArray|textureCube)\s+\w+\s*;", flat)
                info[name] = (len(views), sum(1 << i for i, v in enumerate(views)
                                              if v == "textureCube"))
            spirv[name] = compile_game.compile_shader(path, folder)
            code = compile_game.to_hlsl(compile_game.compile_spirv(path, folder, names=True),
                                        vertex, interpolators=False)
            hlsl[name] = code
            hlsl_path = os.path.join(folder, name + ".hlsl")
            open(hlsl_path, "w", newline="\n").write(code)
            checks.append(("vs_5_0" if vertex else "ps_5_0", hlsl_path))
        if args.check_hlsl and not compile_game.check_hlsl(checks):
            raise SystemExit("an HLSL shader didn't compile; nothing written")

    lines = ["// Generated by src/native/glsl/scene/compile_scene.py: the course's programs",
             "// (docs/shader-rework.md, step 3), our hand-written course shaders",
             "// (native/glsl/scene/course_*) by kind and variant; don't edit.",
             "#pragma once", "#include <cstdint>", "", '#include "draws/course.h"', "",
             "namespace native::scene_course {", ""]
    for name in sorted(spirv):
        lines.append(words_array(name, spirv[name]))
    hlsl_index = {name: n for n, name in enumerate(sorted(hlsl))}
    lines += ["",
              "// A program: its kind and variant (draws/course.h), its shaders (the",
              "// HLSL's index in kHlsl, Windows only), the vertex locations it reads",
              "// (a bit a location, draws::course::vertex's) and its pixel textures",
              "// (how many, which are cubes: a bit a binding).",
              "struct Program {",
              "  draws::course::Kind kind;",
              "  uint16_t variant;",
              "  const uint32_t* vertex_spirv;",
              "  uint32_t vertex_words;",
              "  const uint32_t* pixel_spirv;",
              "  uint32_t pixel_words;",
              "  uint16_t vertex_hlsl, pixel_hlsl;",
              "  uint16_t attributes;",
              "  uint8_t texture_count;",
              "  uint16_t cube_textures;",
              "  const char* name;",
              "};",
              "inline constexpr Program kPrograms[] = {"]
    for kind, variant, pairs, vname, pname, vdefines, pdefines in entries:
        count, cube = info[pname]
        lines.append("  {draws::course::Kind::%s, 0x%03X,\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   %d, %d, 0x%03X, %d, 0x%X,\n"
                     "   \"%s + %s (pairs %s)\"}," % (
                         kind, variant, vname, vname, pname, pname, hlsl_index[vname],
                         hlsl_index[pname], info[vname], count, cube, vname, pname,
                         " ".join(map(str, pairs))))
    lines += ["};", "", "}  // namespace native::scene_course", ""]
    open(os.path.join(NATIVE, "generated_scene_course.h"), "w", newline="\n").write(
        "\n".join(lines))

    out = ["// Generated by src/native/glsl/scene/compile_scene.py: the course's programs as",
           "// HLSL (Shader Model 5) for the D3D11 backend, through SPIRV-Cross; don't edit.",
           "#pragma once", "", "namespace native::scene_course {", "", "#if defined(_WIN32)"]
    for name in sorted(hlsl):
        if ")hlsl\"" in hlsl[name]:
            raise SystemExit("%s's HLSL holds the literal's end" % name)
        out.append('inline constexpr char k_hlsl_scene_%s[] = R"hlsl(%s)hlsl";' % (
            name, hlsl[name]))
    out += ["", "// By kPrograms' vertex_hlsl and pixel_hlsl.",
            "inline constexpr const char* kHlsl[] = {"]
    out += ["    k_hlsl_scene_%s," % name for name in sorted(hlsl)]
    out += ["};", "#endif", "", "}  // namespace native::scene_course", ""]
    open(os.path.join(NATIVE, "generated_scene_course_hlsl.h"), "w", newline="\n").write(
        "\n".join(out))

    print("%d programs, %d shaders compiled" % (len(entries), len(shaders)))


if __name__ == "__main__":
    main()
