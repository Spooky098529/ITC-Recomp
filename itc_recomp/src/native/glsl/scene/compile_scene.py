"""Compiles our hand-written scene programs (docs/archived_docs/shader-rework.md, steps 3
and 4), a system at a time, into ../../generated_scene_<system>.h and
../../generated_scene_<system>_hlsl.h, checked in so the build doesn't need
a shader compiler. Run from anywhere after changing a system's shaders or
the header its module reads:

    python3 compile_scene.py [system ...] [--check-hlsl] [--list]

With no system named, every system with programs is compiled. A system is
a module in systems/ (systems/<system>.py; "Step 4's groundwork" in
docs/archived_docs/shader-rework.md): the course's (systems/course.py) is the model. A
module gives:

    NAME            the system ("course": native::scene_course, the files
                    generated_scene_course.h and _hlsl.h)
    TITLE           what the programs are, for the headers' first lines
    HEADER_COMMENT  the generated header's first comment lines
    INCLUDES        #include lines the key fields need
    STRUCT_COMMENT  the comment above the Program struct
    KEY_FIELDS      the struct's first fields (C++ lines), naming a program
    contract()      #define lines put after each source's #version line
                    (the system's block slots, vertex layout...)
    programs()      the programs: dicts of key (KEY_FIELDS' initializers),
                    stem (the shaders' names' start), vertex and pixel
                    ((source file relative to native/glsl/scene/,
                    [defines])), suffix (after the shaders' names in the
                    program's name, for logs) and list (a line for --list)

A system whose programs() is empty gets no header. The generated header
lists each program with its SPIR-V, its HLSL's index in kHlsl (Windows), the
vertex locations its vertex shader reads (a bit a location) and its pixel
textures (how many; which are cubes and which plain 2D textures, a bit a
binding; the others 2D arrays). native/scene_programs.h's FillShaders makes
the shader descriptions from one.

--list prints the programs. --check-hlsl also compiles every HLSL shader
with D3DCompile under Wine.

Needs glslangValidator, spirv-opt and spirv-cross (compile_game.py's
functions are used)."""
import argparse
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
GLSL = os.path.dirname(HERE)
NATIVE = os.path.dirname(GLSL)
SYSTEMS = os.path.join(HERE, "systems")
sys.path.insert(0, GLSL)
import compile_game  # noqa: E402


def load_systems(names):
    found = sorted(f[:-3] for f in os.listdir(SYSTEMS) if f.endswith(".py"))
    for name in names:
        if name not in found:
            raise SystemExit("no system %s (systems/: %s)" % (name, " ".join(found)))
    modules = []
    for name in names or found:
        spec = importlib.util.spec_from_file_location("scene_system_" + name,
                                                      os.path.join(SYSTEMS, name + ".py"))
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        modules.append(module)
    return modules


def preprocess(path):
    """The source's text with its defines applied (glslangValidator -E)."""
    return subprocess.run(["glslangValidator", "-E", path], check=True, stdout=subprocess.PIPE,
                          text=True).stdout


def words_array(name, words):
    rows = [",".join("0x%x" % w for w in words[i:i + 12]) for i in range(0, len(words), 12)]
    return "inline constexpr uint32_t k_scene_%s[] = {\n%s};" % (name, ",\n".join(rows))


TEXTURE = r"uniform\s+(texture2DArray|textureCube|texture2D|texture3D)\s+\w+\s*;"


def compile_system(system, check_hlsl, list_only):
    programs = system.programs()
    if not programs:
        print("%s: no programs" % system.NAME)
        return
    shaders = {}  # (source file, defines) -> name
    entries = []  # (program, vertex name, pixel name)
    for program in programs:
        names = []
        for ext, stage in (("vertex", "vs"), ("pixel", "ps")):
            source, defines = program[ext]
            key = (source, tuple(defines))
            if key not in shaders:
                # Numbered among its source's shaders, then past any name
                # taken: two sources for one stage (the cars' lit.frag and
                # unlit.frag) would otherwise give two shaders one name, the
                # later compiled standing in for both.
                n = sum(1 for k in shaders if k[0] == key[0])
                while "%s_%s_%d" % (program["stem"], stage, n) in shaders.values():
                    n += 1
                shaders[key] = "%s_%s_%d" % (program["stem"], stage, n)
            names.append(shaders[key])
        entries.append((program, names[0], names[1]))
    if list_only:
        for program, vname, pname in entries:
            print("%s: %s: %s [%s] + %s [%s]" % (
                system.NAME, program["list"], vname, " ".join(program["vertex"][1]), pname,
                " ".join(program["pixel"][1])))
        return

    contract = system.contract()
    spirv, hlsl, checks, info = {}, {}, [], {}
    with tempfile.TemporaryDirectory() as folder:
        for (source, defines), name in sorted(shaders.items(), key=lambda s: s[1]):
            code = open(os.path.join(HERE, source)).read()
            head = ["// Made from scene/%s by scene/compile_scene.py." % source] + contract + \
                ["#define %s" % d.replace("=", " ", 1) for d in defines]  # NAME=VALUE too
            code, n = re.subn(r"^#version 450\n", lambda m: m.group(0) + "\n".join(head) + "\n",
                              code, count=1, flags=re.M)
            if not n:
                raise SystemExit("%s has no #version 450 line" % source)
            vertex = source.endswith(".vert")
            path = os.path.join(folder, "%s.%s" % (name, "vert" if vertex else "frag"))
            open(path, "w", newline="\n").write(code)
            flat = preprocess(path)
            if vertex:
                mask = 0
                for location in re.findall(r"layout\s*\(\s*location\s*=\s*(\d+)\s*\)\s*in\b", flat):
                    mask |= 1 << int(location)
                info[name] = mask
            else:
                views = re.findall(TEXTURE, flat)
                info[name] = (len(views),
                              sum(1 << i for i, v in enumerate(views) if v == "textureCube"),
                              sum(1 << i for i, v in enumerate(views) if v == "texture2D"))
            spirv[name] = compile_game.compile_shader(path, folder)
            code = compile_game.to_hlsl(compile_game.compile_spirv(path, folder, names=True),
                                        vertex, interpolators=False)
            hlsl[name] = code
            hlsl_path = os.path.join(folder, name + ".hlsl")
            open(hlsl_path, "w", newline="\n").write(code)
            checks.append(("vs_5_0" if vertex else "ps_5_0", hlsl_path))
        if check_hlsl and not compile_game.check_hlsl(checks):
            raise SystemExit("an HLSL shader didn't compile; nothing written")

    space = "native::scene_%s" % system.NAME
    lines = list(system.HEADER_COMMENT) + ["#pragma once", "#include <cstdint>", ""] + \
        list(system.INCLUDES) + ["", "namespace %s {" % space, ""]
    for name in sorted(spirv):
        lines.append(words_array(name, spirv[name]))
    hlsl_index = {name: n for n, name in enumerate(sorted(hlsl))}
    lines += [""] + list(system.STRUCT_COMMENT) + ["struct Program {"] + list(system.KEY_FIELDS)
    lines += ["  const uint32_t* vertex_spirv;",
              "  uint32_t vertex_words;",
              "  const uint32_t* pixel_spirv;",
              "  uint32_t pixel_words;",
              "  uint16_t vertex_hlsl, pixel_hlsl;",
              "  uint16_t attributes;",
              "  uint8_t texture_count;",
              "  uint16_t cube_textures;",
              "  const char* name;",
              "  uint16_t plain_2d_textures;  // texture2D, not an array",
              "};",
              "inline constexpr Program kPrograms[] = {"]
    for program, vname, pname in entries:
        count, cube, plain = info[pname]
        lines.append("  {%s,\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   k_scene_%s, uint32_t(sizeof(k_scene_%s) / 4),\n"
                     "   %d, %d, 0x%03X, %d, 0x%X,\n"
                     "   \"%s + %s%s\", 0x%X}," % (
                         program["key"], vname, vname, pname, pname, hlsl_index[vname],
                         hlsl_index[pname], info[vname], count, cube, vname, pname,
                         program["suffix"], plain))
    lines += ["};", "", "}  // namespace %s" % space, ""]
    out_name = os.path.join(NATIVE, "generated_scene_%s.h" % system.NAME)
    open(out_name, "w", newline="\n").write("\n".join(lines))

    out = ["// Generated by src/native/glsl/scene/compile_scene.py: %s as" % system.TITLE,
           "// HLSL (Shader Model 5) for the D3D11 backend, through SPIRV-Cross; don't edit.",
           "#pragma once", "", "namespace %s {" % space, "", "#if defined(_WIN32)"]
    for name in sorted(hlsl):
        if ")hlsl\"" in hlsl[name]:
            raise SystemExit("%s's HLSL holds the literal's end" % name)
        out.append('inline constexpr char k_hlsl_scene_%s[] = R"hlsl(%s)hlsl";' % (
            name, hlsl[name]))
    out += ["", "// By kPrograms' vertex_hlsl and pixel_hlsl.",
            "inline constexpr const char* kHlsl[] = {"]
    out += ["    k_hlsl_scene_%s," % name for name in sorted(hlsl)]
    out += ["};", "#endif", "", "}  // namespace %s" % space, ""]
    open(os.path.join(NATIVE, "generated_scene_%s_hlsl.h" % system.NAME), "w",
         newline="\n").write("\n".join(out))

    print("%s: %d programs, %d shaders compiled" % (system.NAME, len(entries), len(shaders)))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("systems", nargs="*", help="the systems (systems/<name>.py); all if none")
    parser.add_argument("--check-hlsl", action="store_true",
                        help="compile every HLSL shader with D3DCompile under Wine")
    parser.add_argument("--list", action="store_true", help="print the programs only")
    args = parser.parse_args()
    for system in load_systems(args.systems):
        compile_system(system, args.check_hlsl, args.list)


if __name__ == "__main__":
    main()
