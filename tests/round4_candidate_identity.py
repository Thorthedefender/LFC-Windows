"""Compile-free Staff Windows candidate-label check."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class CandidateIdentity(unittest.TestCase):
    def test_current_build_labels_match_source(self):
        source = (ROOT / "src/config.hpp").read_text()
        version = re.search(r'\bversion\s*=\s*"([^"]+)"', source).group(1)
        self.assertEqual(version, "0.1.0-dev.35")
        build = (ROOT / "scripts/build.py").read_text()
        self.assertIn('"lfc-windows-' + version + '.exe"', build)
        self.assertIn('"lfc-windows-portable-' + version + '"', build)
        self.assertIn("Development " + version, (ROOT / "README.md").read_text())

    def test_historical_artifact_not_relabelled(self):
        readme = (ROOT / "README.md").read_text()
        self.assertIn("778a4629842bd46cab5ce2be2a20ddc6c93349315b8ce993d413210b40df9d85", readme)
        self.assertIn('version `0.1.0-dev.33`', readme)


if __name__ == "__main__":
    unittest.main()
