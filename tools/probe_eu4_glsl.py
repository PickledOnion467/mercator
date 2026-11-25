"""Assemble selected local EU4 effects in memory for a Windows OpenGL diagnostic."""
import argparse
from pathlib import Path
import re
import subprocess

from audit_eu4_shaders import inspect


version = """#version 140
#define PDX_OPENGL
#define texture2D texture
#define texture2DLod textureLod
#define textureCube texture
#define textureCubeLod textureLod
#define MAP_SIZE_X 5632.0
#define MAP_SIZE_Y 2048.0
#define MAP_POW2_X 1.0
#define MAP_POW2_Y 1.0
#define FOW_POW2_X 1.0
#define FOW_POW2_Y 1.0
"""


def plain_shader_parts(text):
    return re.findall(r"^\s*Code\s*\[\[(.*?)\]\]", text, re.M | re.S)


def assemble(fx, name, effect, flags, stage, pair=False):
    path = fx / name
    text = path.read_text(encoding="utf-8-sig")
    manifest = inspect(text)
    entry = manifest["effects"][effect][stage]
    definition = re.search(r"\bMainCode\s+" + entry + r"\s*\[\[(.*?)\]\]", text, re.S)[1]
    outgoing, incoming = re.search(r"\b(\w+)\s+main\s*\(\s*(?:const\s+)?(\w+)", definition).groups()

    def read_fields(struct):
        declaration = re.search(r"\bVertexStruct\s+" + struct + r"\s*\{(.*?)\}", text, re.S)[1]
        return re.findall(r"(\w+)\s+(\w+)\s*:\s*(\w+)\s*;", declaration)

    def make_struct(struct, fields):
        return f"struct {struct} {{ " + " ".join(f"{kind} {field};" for kind, field, _ in fields) + " };"

    fields = read_fields(incoming)
    files = [fx / path for path in manifest["includes"]]
    headers = [file.read_text(encoding="utf-8-sig") for file in files]
    buffer_fields = [
        f"uniform {field['type']} {field['name']}" +
        (f"[{field['array_size']}];" if "array_size" in field else ";")
        for header in [*headers, text] for buffer in inspect(header)["parameters"]
        for field in buffer["fields"]
    ]
    resources = [
        ("uniform samplerCube " if props.get("Type") == "Cube" else "uniform sampler2D ") + resource + ";"
        for resource, props in manifest["stages"].get(stage, {}).get("samplers", {}).items()
    ]
    vertex = stage == "VertexShader"
    declarations = [make_struct(incoming, fields)]
    setup = [f"{incoming} values;"]
    if vertex:
        out_fields = read_fields(outgoing)
        declarations += [make_struct(outgoing, out_fields)]
        for kind, field, _ in fields:
            declarations.append(f"in {kind} host_{field};")
            setup.append(f"values.{field} = host_{field};")
        setup.append(f"{outgoing} result = effect_main(values);")
        for kind, field, semantic in out_fields:
            if semantic == "PDX_POSITION":
                setup.append(f"gl_Position = result.{field};")
            else:
                declarations.append(f"out {kind} pass_{field};")
                setup.append(f"pass_{field} = result.{field};")
    elif pair:
        for kind, field, semantic in fields:
            if semantic == "PDX_POSITION":
                setup.append(f"values.{field} = gl_FragCoord;")
            else:
                declarations.append(f"in {kind} pass_{field};")
                setup.append(f"values.{field} = pass_{field};")
        declarations.append("out vec4 result_color;")
        setup.append("result_color = effect_main(values);")
    else:
        declarations += [f"uniform {incoming} stage_inputs;", "in vec4 shadow_coord;", "out vec4 result_color;"]
        setup += ["values = stage_inputs;", "values.vShadowProj = shadow_coord;", "result_color = effect_main(values);"]

    return "\n".join((
        version,
        "#define VERTEX_SHADER" if vertex else "#define PIXEL_SHADER",
        *(f"#define {flag}" for flag in flags),
        (fx / "defines_glsl.fxh").read_text(encoding="utf-8-sig"),
        *buffer_fields, *resources,
        *declarations,
        *(code for header in [*headers, text] for code in plain_shader_parts(header)),
        definition.replace(" : PDX_COLOR", "").replace("main(", "effect_main(", 1),
        "void main() {", *setup, "}",
    ))


def function_body(text, name, return_type):
    signature = re.search(rf"\b{return_type}\s+{name}\s*\([^)]*\)\s*\{{", text)
    if not signature:
        raise ValueError(f"Missing shader function {name}")
    depth = 1
    for end, char in enumerate(text[signature.end():], signature.end()):
        depth += (char == "{") - (char == "}")
        if not depth:
            return text[signature.start():end + 1]
    raise ValueError(f"Unclosed shader function {name}")


def wave_comparison(fx):
    """Run the source functions alongside Mercator's normal calculation on the same sampler."""
    shader = (fx / "pdxwater.shader").read_text(encoding="utf-8-sig")
    manifest = inspect(shader)
    references = []
    for effect in ("water", "PdxLake"):
        entry = manifest["effects"][effect]["PixelShader"]
        block = re.search(r"\bMainCode\s+" + re.escape(entry) + r"\s*\[\[(.*?)\]\]", shader, re.S)[1]
        references.append(function_body(block, "CalcWaterNormal", "float3").replace("CalcWaterNormal", f"reference_{effect}", 1))

    def constant(file, name):
        source = (fx / file).read_text(encoding="utf-8-sig")
        return re.search(rf"\b{name}\s*=\s*([^;]+);", source)[1]

    engine = Path(__file__).resolve().parents[1] / "src" / "extension" / "world_preview_map_glsl.hpp"
    implementation = function_body(engine.read_text(encoding="utf-8"), "water_wave_normal", "vec3")
    return "\n".join((
        version, "#define PIXEL_SHADER", "#define MERCATOR_WATER_STUDY", "#define MERCATOR_SOURCE_WAVE_NORMAL",
        (fx / "defines_glsl.fxh").read_text(encoding="utf-8-sig"),
        "uniform sampler2D wave_noise, waves;",
        "uniform float wave_time, probe_clock_multiplier;",
        "uniform int probe_patch;",
        "const int water_study = 0;", "const float wave_clock_rate = 1.0;",
        "#define WaterNoise wave_noise",
        "#define vTime_HalfPixelOffset (vec3(wave_time * probe_clock_multiplier, 0.0, 0.0))",
        f"const float source_tile = {constant('constants.fxh', 'WATER_TILE')};",
        f"const float source_time_scale = ({constant('pdxmap.fxh', 'vTimeScale')}) * ({constant('constants.fxh', 'WATER_TIME_SCALE')});",
        *references, implementation,
        """out vec4 result_color;
void main() {
    vec2 local = gl_FragCoord.xy / 32.0 - 0.5;
    vec2 uv = vec2(0.598, 0.313) + local * vec2(0.002, 0.004);
    if (probe_patch == 1) uv = vec2(0.3, 0.76) + local * vec2(0.025, 0.018);
    if (probe_patch == 2) uv = vec2(1.0, 0.51) + local * 0.004;
    vec3 sea = reference_water(uv * source_tile, source_time_scale);
    vec3 lake = reference_PdxLake(uv * source_tile, source_time_scale);
    vec3 mercator = water_wave_normal(uv, dFdx(uv), dFdy(uv));
    result_color = vec4(abs(sea - mercator), length(sea - lake));
}""",
    ))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    parser.add_argument("gl_probe_executable", type=Path)
    args = parser.parse_args()
    fx = (args.installation / "gfx" / "FX").resolve(strict=True)
    diagnostic = str(args.gl_probe_executable.resolve(strict=True))

    def run(label, mode, source, *arguments):
        result = subprocess.run([diagnostic, mode, *arguments], input=source, text=True, timeout=30,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        print(f"{label} ({result.returncode})")
        print(result.stdout.strip())
        return result.returncode == 0

    tests = (
        ("border.shader", "border", ()),
        ("border.shader", "WaterFoam", ()),
        ("pdxwater.shader", "waterunlit", ()),
        ("pdxwater.shader", "water", ()),
        ("pdxwater.shader", "PdxLake", ()),
        ("pdxmap.shader", "underwater", ()),
        ("restorescene.shader", "Restore", ()),
        ("restorescene.shader", "RestoreBloom", ()),
        ("pdxmap.shader", "terrain", ("TERRAIN_SHADER", "COLOR_SHADER")),
        ("pdxmap.shader", "terrain", ("TERRAIN_SHADER", "COLOR_SHADER", "USE_VERTEX_TEXTURE")),
    )
    results = []
    for shader, effect, flags in tests:
        fragment = assemble(fx, shader, effect, flags, "PixelShader", pair=True)
        vertex = assemble(fx, shader, effect, flags, "VertexShader", pair=True)
        label = " ".join((shader, effect, *flags))
        results.append(run(label, "pair", vertex + "\n@@MERCATOR_FRAGMENT@@\n" + fragment))
    border_fragment = assemble(fx, "border.shader", "border", (), "PixelShader", pair=True)
    border_fixture_vertex = """#version 140
out vec3 pass_pos;
out vec2 pass_uv;
out vec4 pass_vScreenCoord;
void main() {
    ivec2 point = ivec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(vec2(point) * 2.0 - 1.0, 0.0, 1.0);
    pass_pos = vec3(0.0);
    pass_uv = vec2(0.5);
    pass_vScreenCoord = vec4(0.5, 0.5, 0.0, 1.0);
}
"""
    results.append(run("Installed border tint, glow, shadow and visibility", "border",
                       border_fixture_vertex + "\n@@MERCATOR_FRAGMENT@@\n" + border_fragment))
    fragment = assemble(fx, "pdxwater.shader", "waterunlit", (), "PixelShader")
    results.append(run("waterunlit synthetic inputs", "draw", fragment))
    noise = args.installation / "map" / "terrain" / "noise-2d.dds"
    results.append(run("Installed sea and lake wave normals against Mercator", "wave", wave_comparison(fx), str(noise)))
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
