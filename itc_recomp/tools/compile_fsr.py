#!/usr/bin/env python3
"""FSR 3.1's shaders (thirdparty/FidelityFX-SDK) compiled into
src/native/generated_rt_fsr.h, with the names and bindings FSR's Vulkan part
asks for: AMD's own tool for this only runs on Windows. Only the variants we
use: HDR color, motion at the render size without jitter, near depth 0, 32-bit
math. Needs glslangValidator and spirv-dis. Run it again only when the SDK's
version changes: python3 itc_recomp/tools/compile_fsr.py"""
import pathlib
import re
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
SDK = ROOT / "thirdparty/FidelityFX-SDK/sdk"
GPU = SDK / "include/FidelityFX/gpu"
OUT = ROOT / "src/native/generated_rt_fsr.h"
# FfxFsr3UpscalerPass's name: the file. Its variants: the Lanczos table (GPUs
# with groups of 32 and 64), and sharpening for the pass that has it.
PASSES = {
    "PREPARE_INPUTS": "prepare_inputs", "LUMA_PYRAMID": "luma_pyramid",
    "SHADING_CHANGE_PYRAMID": "shading_change_pyramid", "SHADING_CHANGE": "shading_change",
    "PREPARE_REACTIVITY": "prepare_reactivity", "LUMA_INSTABILITY": "luma_instability",
    "ACCUMULATE": "accumulate", "ACCUMULATE_SHARPEN": "accumulate", "RCAS": "rcas",
    "DEBUG_VIEW": "debug_view", "GENERATE_REACTIVE": "autogen_reactive",
}


def run(*args):
    done = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(done.stdout + done.stderr)
    return done.stdout


def build(name, table, sharpen, folder):
    o = "-DFFX_FSR3UPSCALER_OPTION_"
    path = pathlib.Path(folder) / "shader.spv"
    run("glslangValidator", "-e", "main", "-S", "comp", "--target-env", "vulkan1.2", "-Os",
        "-DFFX_GPU=1", "-DFFX_GLSL=1", "-DFFX_HALF=0",
        o + "UPSAMPLE_SAMPLERS_USE_DATA_HALF=0", o + "ACCUMULATE_SAMPLERS_USE_DATA_HALF=0",
        o + "REPROJECT_SAMPLERS_USE_DATA_HALF=1", o + "POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0",
        o + "UPSAMPLE_USE_LANCZOS_TYPE=2", o + f"REPROJECT_USE_LANCZOS_TYPE={table}",
        o + "HDR_COLOR_INPUT=1", o + "LOW_RESOLUTION_MOTION_VECTORS=1",
        o + "JITTERED_MOTION_VECTORS=0", o + "INVERTED_DEPTH=0", o + f"APPLY_SHARPENING={sharpen}",
        f"-I{GPU}", f"-I{GPU / 'fsr3upscaler'}",
        SDK / f"src/backends/vk/shaders/fsr3upscaler/ffx_fsr3upscaler_{name}_pass.glsl", "-o", path)
    return path.read_bytes(), run("spirv-dis", "--raw-id", path)


def bindings(text):
    """{kind: [(name, binding)]} of what the shader binds."""
    names = dict(re.findall(r'OpName (%\d+) "([^"]*)"', text))
    at = {k: int(v) for k, v in re.findall(r"OpDecorate (%\d+) Binding (\d+)", text)}
    pointers = {k: (s, t) for k, s, t in re.findall(r"(%\d+) = OpTypePointer (\w+) (%\d+)", text)}
    types = dict(re.findall(r"(%\d+) = (OpType\w+[^\n]*)", text))
    out = {"cbv": [], "srv_texture": [], "uav_texture": [], "srv_buffer": [], "uav_buffer": [],
           "sampler": []}
    for variable, pointer in re.findall(r"(%\d+) = OpVariable (%\d+)", text):
        if variable not in at:
            continue
        storage, target = pointers[pointer]
        kind = types[target]
        name = names.get(variable) or names.get(target)
        if not name:
            raise SystemExit(f"no name for {variable}")
        if storage == "Uniform":
            slot = "cbv"
        elif storage == "StorageBuffer":
            slot = "uav_buffer"
        elif kind.startswith("OpTypeSampler"):
            slot = "sampler"
        else:  # OpTypeImage type dim depth arrayed ms sampled format: 2 is a storage image
            slot = "uav_texture" if kind.split()[6] == "2" else "srv_texture"
        out[slot].append((name, at[variable]))
    return {k: sorted(v, key=lambda b: b[1]) for k, v in out.items()}


def main():
    lines = ["// FSR 3.1's shaders (thirdparty/FidelityFX-SDK, MIT, Copyright (C) 2024 Advanced Micro",
             "// Devices, Inc.), compiled by tools/compile_fsr.py. Not edited by hand.",
             "#pragma once", "#include <cstdint>", "#include <FidelityFX/host/ffx_fsr3upscaler.h>", "",
             "namespace fsr_shaders {", ""]
    codes, rows = {}, []
    with tempfile.TemporaryDirectory() as folder:
        for enum, name in PASSES.items():
            for table in (0, 1):
                code, text = build(name, table, int(enum == "ACCUMULATE_SHARPEN"), folder)
                if code not in codes:
                    codes[code] = i = len(codes)
                    words = [f"0x{int.from_bytes(code[k:k + 4], 'little'):x}" for k in range(0, len(code), 4)]
                    lines.append(f"inline constexpr uint32_t k_code_{i}[] = {{  // {name}")
                    lines += ["  " + ",".join(words[k:k + 12]) + "," for k in range(0, len(words), 12)]
                    lines.append("};")
                    for kind, bound in bindings(text).items():
                        if bound:
                            lines.append(f"inline const char* k_{kind}_names_{i}[] = {{" +
                                         ", ".join(f'"{n}"' for n, _ in bound) + "};")
                            lines.append(f"inline constexpr uint32_t k_{kind}_{i}[] = {{" +
                                         ", ".join(str(b) for _, b in bound) + "};")
                    lines.append("")
                    codes[code] = (i, bindings(text))
                i, bound = codes[code]
                cells = [f"k_code_{i}, sizeof(k_code_{i})"]
                for kind, b in bound.items():
                    cells.append(f"{{{len(b)}, k_{kind}_names_{i}, k_{kind}_{i}}}" if b else "{}")
                rows.append(f"    {{FFX_FSR3UPSCALER_PASS_{enum}, {'true' if table else 'false'}, " +
                            ", ".join(cells) + "},")
    lines += ["struct Bound {", "  uint32_t count = 0;", "  const char** names = nullptr;",
              "  const uint32_t* bindings = nullptr;", "};", "struct Shader {",
              "  FfxFsr3UpscalerPass pass;", "  bool lanczos_table;", "  const uint32_t* code;",
              "  uint32_t bytes;",
              "  Bound cbv, srv_texture, uav_texture, srv_buffer, uav_buffer, sampler;", "};",
              "inline const Shader kShaders[] = {", *rows, "};", "", "}  // namespace fsr_shaders", ""]
    OUT.write_text("\n".join(lines))
    print(f"{len(rows)} variants, {len(codes)} shaders")


if __name__ == "__main__":
    main()
