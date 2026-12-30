import gzip
import pathlib
import re
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import embed_webui  # noqa: E402


class EmbedWebuiTest(unittest.TestCase):
    def test_deterministic_generation_and_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            dist = root / "dist"
            assets = dist / "assets"
            assets.mkdir(parents=True)
            html = "<!doctype html><html><body>Hello OpenDraft</body></html>"
            js = "console.log('opendraft');"
            (dist / "index.html").write_text(html, encoding="utf-8")
            (assets / "app-abc123.js").write_text(js, encoding="utf-8")

            out1 = root / "gen1.h"
            out2 = root / "gen2.h"
            raw1, gz1 = embed_webui.generate_header(dist, out1)
            raw2, gz2 = embed_webui.generate_header(dist, out2)

            self.assertEqual(raw1, raw2)
            self.assertEqual(gz1, gz2)
            text1 = out1.read_text(encoding="utf-8")
            self.assertEqual(text1, out2.read_text(encoding="utf-8"))
            self.assertIn('"/index.html", "text/html; charset=utf-8"', text1)
            self.assertIn('"/assets/app-abc123.js", "application/javascript; charset=utf-8"', text1)
            self.assertIn("true, kAsset_assets_app_abc123_js", text1)
            self.assertIn("false, kAsset_index_html", text1)
            self.assertIn("kEmbeddedAssetCount = 2;", text1)

            match = re.search(r"kAsset_index_html\[\] = \{([^}]+)\};", text1)
            self.assertIsNotNone(match)
            assert match is not None
            raw_bytes = bytes(int(tok, 16) for tok in re.findall(r"0x[0-9a-f]{2}", match.group(1)))
            self.assertEqual(gzip.decompress(raw_bytes).decode("utf-8"), html)

    def test_missing_index_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            (dist / "app.js").write_text("1", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "index.html"):
                embed_webui.generate_header(dist, root / "out.h")

    def test_budget_exceeded_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = pathlib.Path(tmp)
            dist = root / "dist"
            dist.mkdir()
            (dist / "index.html").write_text("hello world" * 100, encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "exceeds budget"):
                embed_webui.generate_header(dist, root / "out.h", max_bytes=16)


if __name__ == "__main__":
    unittest.main()
