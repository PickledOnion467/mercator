"""Synthetic fixtures for the declaration reader's source and effect handling."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_eu4_shaders import audit, inspect


class ShaderMetadataTests(unittest.TestCase):
    def test_code_delimiters_keep_declarations_and_lines(self):
        report = inspect("""
## metadata comment
Includes = { "shared.fxh" }
PixelShader = {
    Samplers = { Surface = { Index = 2 Type = "Cube" AddressU = "Mirror" } }
}
PixelShader = {
    MainCode ReadSurface
    [[
    #ifdef LOCAL_VARIANT
    // Fake declarations should stay out of the report.
    Effect fake { PixelShader = "fake" }
    #endif
    ]]
}

Effect main {
    PixelShader = "ReadSurface"
    Defines = { "LOCAL_VARIANT" }
}
""")
        self.assertEqual(report["includes"], ["shared.fxh"])
        self.assertEqual(report["variant_symbols"], ["LOCAL_VARIANT"])
        self.assertEqual(report["effects"], {"main": {
            "line": 17, "PixelShader": "ReadSurface", "defines": ["LOCAL_VARIANT"],
        }})
        self.assertEqual(report["stages"]["PixelShader"], {
            "entrypoints": ["ReadSurface"],
            "samplers": {"Surface": {"slot": 2, "Type": "Cube", "AddressU": "Mirror"}},
        })

    def test_transitive_include_errors_and_unresolved_entries(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fx = root / "gfx" / "FX"
            fx.mkdir(parents=True)
            (fx / "root.shader").write_text(
                'Includes = { "shared.fxh" }\nEffect primary { VertexShader = "missing" }\n',
                encoding="utf-8",
            )
            (fx / "shared.fxh").write_text('Includes = { "final.fxh" }\n', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "missing shader include"):
                audit(root)
            target = fx / "final.fxh"
            target.write_text("ConstantBuffer(7, 9) { float4 entry; }\n", encoding="utf-8")
            report = audit(root)
            self.assertEqual(report["files"]["root.shader"]["include_closure"], ["final.fxh", "shared.fxh"])
            self.assertEqual(report["files"]["final.fxh"]["parameters"][0]["fields"],
                             [{"type": "float4", "name": "entry"}])
            self.assertEqual(report["unresolved_stage_references"][0]["entrypoint"], "missing")
            target.write_text('Includes = { "shared.fxh" }\n', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "shader include cycle"):
                audit(root)


if __name__ == "__main__":
    unittest.main()
