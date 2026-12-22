from pathlib import Path
import hashlib,json
def verify_update_sources(root):
    p=json.loads((Path(root)/"config/native-update-source-pin.json").read_text())
    expected={"scripts/update_fixture.py",*[f"src/update/update_{name}.{ext}" for name in ("receipt","source","cng","winhttp") for ext in ("cpp","hpp")]}
    if set(p)!={"provider","provider_version","provider_commit","files"} or p["provider"]!="LFC-Foundation" or p["provider_version"]!="0.1.0-dev.27" or p["provider_commit"]!="5c1b4f4cdc426f113b734c5b6f82d95749dd8289" or set(p["files"])!=expected:raise ValueError("Invalid independent updater source pin")
    for name,digest in p["files"].items():
        file=Path(root)/name
        if file.is_symlink() or not file.is_file() or hashlib.sha256(file.read_bytes()).hexdigest()!=digest:raise ValueError("Native update source pin mismatch")
