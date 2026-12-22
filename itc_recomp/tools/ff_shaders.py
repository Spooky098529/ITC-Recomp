#!/usr/bin/env python3
"""Writes src/native/dx9_ff_shaders/ff_bytecode.h: every shader of the dx9_ff
renderer (DirectX 8 class GPUs, docs/dx9-ff-backend.md), compiled ahead of time
as vs_1_1 and ps_1_1 from the .hlsl files there, and the tables that give each
of the renderer's programs its two.

The compiler is d3dx9_31.dll (October 2006, the last that takes ps_1_1; get it
with tools/fetch_d3dx9_31.py), run under Wine by tools/ff_shader_compiler, which
this builds with the cross toolchain when it's missing or older than its source.
A shader that doesn't fit its profile stops it, with the compiler's message.

The course's programs are generated_scene_course.h's; the cars' and their
features are glsl/scene/systems/cars.py's (read, not run as a generator).

  itc_recomp/tools/ff_shaders.py [-v]     -v: each shader's instructions
"""

import os
import re
import subprocess
import sys
import tempfile

ITC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NATIVE = os.path.join(ITC, "src", "native")
FOLDER = os.path.join(NATIVE, "dx9_ff_shaders")
TOOLS = os.path.join(ITC, "out", "tools")
EXE = os.path.join(TOOLS, "ff_shader_compiler.exe")
EXE_SOURCE = os.path.join(ITC, "tools", "ff_shader_compiler", "ff_shader_compiler.cpp")
DLL = os.path.join(TOOLS, "d3dx9_31.dll")
sys.path.insert(0, os.path.join(NATIVE, "glsl", "scene", "systems"))

# Stages that read the backend's own textures (gpu/dx9_ff/backend.h's the same).
BEAM, BEAM_MASKED, REACH = 0x40, 0x41, 0x42

shaders = {}  # (profile, file, defines) -> name
info = {}     # name -> (stages, alpha test slot)
tables = {}   # table -> [(key, vertex, pixel)]


def shader(pixel, file, defines, stages=(), alpha_slot=-1):
    """The name of the shader made from `file` with `defines` ("NAME" or "NAME
    VALUE"). A pixel shader's `stages`: the draw's texture binding each D3D stage
    reads; `alpha_slot`: the material block's slot of the alpha test."""
    key = ("ps_1_1" if pixel else "vs_1_1", file, tuple(sorted(set(defines))), tuple(stages),
           alpha_slot)
    if key not in shaders:
        name = "%s_%s_%d" % (file, "ps" if pixel else "vs",
                             sum(k[0] == key[0] and k[1] == file for k in shaders))
        shaders[key] = name
        info[name] = (list(stages), alpha_slot)
    return shaders[key]


def add(table, key, vertex, pixel):
    tables.setdefault(table, []).append((key, vertex, pixel))


def course():
    kinds = {"kVertexColor": 0, "kVertexColorWorld": 1, "kLitProjected": 2,
             "kLitProjectedBump": 3, "kFog": 4}  # draws::course::Kind
    bits = ["TWO_TEXTURES", "DETAIL_BLEND", "SHADE_BASE", "SHADE_DETAIL", "SHADE_RESULT",
            "VERTEX_ALPHA", "HAS_COLOR", "ENV_CUBE", "POINT_LIGHTS"]  # course::variant
    text = open(os.path.join(NATIVE, "generated_scene_course.h")).read()
    for kind, variant in re.findall(r"\{draws::course::Kind::(\w+), (0x[0-9A-F]+),", text):
        variant = int(variant, 16)
        on = {b for i, b in enumerate(bits) if variant >> i & 1}
        key = kinds[kind] << 16 | variant
        if kind == "kFog":
            add("Course", key, shader(False, "course", ["FOG"]), shader(True, "course", ["FOG"]))
            continue
        lit = kind.startswith("kLit")
        # The lit kinds have no vertex alpha bit and don't weigh the detail by it.
        lights = (lit or "POINT_LIGHTS" in on) and "HAS_COLOR" in on
        common = on - {"ENV_CUBE", "POINT_LIGHTS"}
        two = "TWO_TEXTURES" in on
        stages = [0, 1] if two else [0]
        light = set()
        if lights:
            # The beam's two textures after the material's; with the headlights'
            # mask in the kinds that bind it (their last texture).
            n = len(stages)
            light = {"LIT", "BEAM_UV TEXCOORD%d" % n, "REACH_UV TEXCOORD%d" % (n + 1)}
            stages += [BEAM_MASKED if lit else BEAM, REACH]
        vertex = (common & {"TWO_TEXTURES", "VERTEX_ALPHA", "HAS_COLOR"}) | light
        pixel = (common - {"HAS_COLOR"}) | light
        if lights:
            pixel |= {"BEAM_SAMPLER s%d" % n, "REACH_SAMPLER s%d" % (n + 1)}
            if {"SHADE_DETAIL", "SHADE_RESULT"} <= on:
                pixel.add("NO_FACTORS")  # else past eight instructions
            elif {"DETAIL_BLEND", "SHADE_DETAIL"} <= on:
                pixel.add("NO_BASE_FACTOR")
        add("Course", key, shader(False, "course", vertex),
            shader(True, "course", pixel, stages, 7))


def cars():
    import json
    import cars as system
    contents = {t["hash"]: t for t in json.load(open(system.SHADERS_JSON))}
    for index, (hash_, source, defines) in enumerate(system.pixel_shaders()):
        lines, _ = system.program_defines(source, defines, contents[hash_])
        d = dict((l.split(" ", 1) + [""])[:2] for l in lines)
        layers = [t for t in ("tx0", "tx1", "tx2") if t.upper() + "_UV" in d]
        out = ["LAYERS %d" % len(layers)]
        stages = []
        for i, t in enumerate(layers):
            out.append("STAGE%d_UV %s" % (i, d[t.upper() + "_UV"]))
            stages.append(int(d[t + "_VIEW"][1:]))
            if "HAS_ModTexAlpha" in d and "TX1_OVER" not in d:
                out.append("ALPHA_SCALE%s %s" % ("1" if i else "", "xyz"[int(t[2])]))
        for name in ("TX1_OVER", "BASE_COLOR", "BASE_COLOR_OVER", "BASE_ALPHA"):
            if name in d:
                out.append(name)
        if source == "unlit.frag":
            out.append("UNLIT")
        else:
            out += [n for n in ("SPECULAR", "TWO_SIDED", "HAS_DLightDir", "HAS_PntLightPos")
                    if n in d]
        pixel = [o for o in out if o.split(" ")[0] in (
            "LAYERS", "TX1_OVER", "BASE_COLOR", "BASE_COLOR_OVER", "BASE_ALPHA", "SPECULAR")]
        for normalize in (0, system.NORMALIZE):
            add("Cars", index | normalize, shader(False, "cars", out),
                shader(True, "cars", pixel, stages, 6))


def screen():
    def program(table, key, vertex, pixel, textured=True, alpha=-1):
        add(table, key, shader(False, "screen", vertex),
            shader(True, "screen", pixel, [0] if textured else [], alpha))

    # draws::ui::Variant: colored, textured, the font's channels, sharp, bicubic
    # (the last two drawn as textured).
    program("Ui", 0, ["UI"], ["VERTEX_COLOR_ONLY"], False)
    for key in (1, 6, 7):
        program("Ui", key, ["UI"], ["TEXTURED"])
    for channel in range(4):
        program("Ui", 2 + channel, ["UI", "FLAT_Z"], ["FONT_CHANNEL %d" % channel])
    program("Sprites", 0, ["SPRITE"], ["TEXTURED"], True, 0)
    program("Sprites", 1, ["SPRITE"], ["VERTEX_COLOR_ONLY"], False, 0)
    program("Sprites", 2, ["BILLBOARD"], ["TEXTURED"], True, 0)
    # draws::post::Kind: the textured rectangles alone.
    program("Post", 2, ["RECT"], ["RECT", "VERTEX_ALPHA_ONLY"])
    program("Post", 12, ["RECT", "PIXEL_CENTER"], ["RECT"])


OWN = {"own_fullscreen": (False, []), "own_copy": (True, ["COPY"]),
       "own_matrix": (True, ["MATRIX"]), "own_channel": (True, ["CHANNEL"]),
       "own_from_alpha": (True, ["CHANNEL", "FROM_ALPHA"]), "own_clear": (True, ["CLEAR"]),
       "own_movie": (True, ["MOVIE"])}


def build_compiler():
    if not os.path.exists(DLL):
        raise SystemExit("run tools/fetch_d3dx9_31.py first")
    if os.path.exists(EXE) and os.path.getmtime(EXE) > os.path.getmtime(EXE_SOURCE):
        return
    subprocess.run(["clang++", "--target=x86_64-pc-windows-msvc", "-fuse-ld=lld", "-O1",
                    "-std=c++17", "-fms-runtime-lib=static", "-Xmicrosoft-windows-sys-root",
                    os.path.join(ITC, "out", "xwin-sdk"), EXE_SOURCE, "-o", EXE], check=True)


def windows(path):
    return "Z:" + path.replace("/", "\\")


def instructions(tokens):
    """(texture, other) instructions of vs_1_1 or ps_1_1 bytecode; two paired
    ones count once."""
    textures = others = 0
    vertex = tokens[0] >> 16 == 0xFFFE
    # Shader model 1's tokens carry no length: parameters have bit 31 set.
    i = 1
    while i < len(tokens) and tokens[i] & 0xFFFF != 0xFFFF:
        op = tokens[i] & 0xFFFF
        if op == 0xFFFE:
            i += 1 + (tokens[i] >> 16 & 0x7FFF)
            continue
        if op == 81:  # def: a register and four floats
            i += 6
            continue
        if op != 31 and not tokens[i] & 0x40000000:
            if not vertex and 64 <= op <= 66:
                textures += 1
            else:
                others += 1
        i += 1
        while tokens[i] >> 31 and tokens[i] & 0xFFFF != 0xFFFF:
            i += 1
        if op == 31:
            continue
    return textures, others


def main():
    course()
    cars()
    screen()
    for name, (pixel, defines) in OWN.items():
        key = ("ps_1_1" if pixel else "vs_1_1", "own", tuple(defines), (0,), -1)
        shaders[key] = name
        info[name] = ([0, 1, 2] if name == "own_movie" else [0], -1)
    build_compiler()
    common = open(os.path.join(FOLDER, "common.hlsl")).read()
    env = dict(os.environ, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=;d3dx9_31=n")
    env.setdefault("WINEPREFIX", os.path.join(ITC, "out", "wineprefix"))
    code = {}
    with tempfile.TemporaryDirectory() as folder:
        jobs = []
        for (profile, file, defines, _, _), name in shaders.items():
            text = "#define %s\n" % ("PIXEL" if profile[0] == "p" else "VERTEX")
            text += "".join("#define %s\n" % d for d in defines)
            if profile[0] == "v":
                text += common
            text += open(os.path.join(FOLDER, file + ".hlsl")).read()
            path = os.path.join(folder, name)
            open(path, "w").write(text)
            jobs.append("%s:%s" % (profile, windows(path)))
        result = subprocess.run(["wine", EXE, windows(DLL)] + jobs, env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=110)
        if result.returncode:
            for (_, _, defines, _, _), name in shaders.items():
                if name + ":" in result.stdout:
                    print(name, defines)
            raise SystemExit(result.stdout.replace(windows(folder), "") + "\nnothing written")
        for name in shaders.values():
            data = open(os.path.join(folder, name + ".bin"), "rb").read()
            code[name] = [int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data), 4)]
    # The compiler lets some shaders past ps_1_1's limits; Windows' D3D9 doesn't.
    for key, name in shaders.items():
        textures, others = instructions(code[name])
        if others > (8 if key[0] == "ps_1_1" else 128) or textures > 4:
            raise SystemExit("%s has %d instructions and %d textures, too many; nothing written"
                             % (name, others, textures))
    if "-v" in sys.argv:
        for key, name in shaders.items():
            print("%-18s %d textures, %3d instructions  %s" %
                  (name, *instructions(code[name]), " ".join(key[2])))
    lines = ["// Generated by itc_recomp/tools/ff_shaders.py from the .hlsl files beside it; don't",
             "// edit (docs/dx9-ff-backend.md).", "", "#pragma once", "", "#include <cstdint>", "",
             "namespace native::dx9_ff {", "",
             "struct Shader {",
             "  const char* name;  // what ShaderDesc::hlsl holds",
             "  bool pixel;",
             "  const uint32_t* tokens;",
             "  uint32_t token_count;",
             "  int8_t stages[4];  // the draw's texture binding each D3D stage reads; -1 none",
             "  int8_t alpha_test_slot;  // of the material block (3); -1 none",
             "  bool factors_as_one;     // the course's texture factors not applied",
             "  int8_t first_uv;         // a car's vertex shader: the uv set stage 0 reads",
             "};",
             "// A program's two shaders, by its variant (the course's: kind << 16 | variant).",
             "struct Program {", "  uint32_t key;", "  const char* vertex;", "  const char* pixel;",
             "};", ""]
    for name, tokens in code.items():
        lines.append("inline constexpr uint32_t k_%s[] = {" % name)
        for i in range(0, len(tokens), 8):
            lines.append("    " + " ".join("0x%08Xu," % t for t in tokens[i:i + 8]))
        lines.append("};")
    lines += ["", "inline constexpr Shader kShaders[] = {"]
    for key, name in shaders.items():
        stages, alpha = info[name]
        stages = (stages + [-1] * 4)[:4]
        lines.append('    {"%s", %s, k_%s, %d, {%s}, %d, %s, %d},' %
                     (name, "true" if key[0][0] == "p" else "false", name, len(code[name]),
                      ", ".join(map(str, stages)), alpha,
                      "true" if {"NO_FACTORS", "NO_BASE_FACTOR"} & set(key[2]) else "false",
                      next((int(d[-1]) for d in key[2] if d.startswith("STAGE0_UV uv")), 0)))
    lines.append("};")
    for table, programs in tables.items():
        lines += ["", "inline constexpr Program k%s[] = {" % table]
        lines += ['    {0x%X, "%s", "%s"},' % p for p in programs]
        lines.append("};")
    lines += ["", "}  // namespace native::dx9_ff", ""]
    open(os.path.join(FOLDER, "ff_bytecode.h"), "w").write("\n".join(lines))
    print("%d shaders (%d pixel), %d bytes" %
          (len(shaders), sum(k[0][0] == "p" for k in shaders), 4 * sum(map(len, code.values()))))


if __name__ == "__main__":
    main()
