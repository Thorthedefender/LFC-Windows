from pathlib import Path
import hashlib,json
def verify_update_sources(root):
    p=json.loads((Path(root)/"config/native-update-source-pin.json").read_text())
    expected={"scripts/update_fixture.py",*[f"src/update/update_{name}.{ext}" for name in ("receipt","source","cng","winhttp","stage","win_store","bench") for ext in ("cpp","hpp")]}
    if set(p)!={"provider","provider_version","provider_commit","files"} or p["provider"]!="LFC-Foundation" or p["provider_version"]!="0.1.0-dev.37" or p["provider_commit"]!="37452178a9ed45f3968b62f8f038d54a66ade72b" or set(p["files"])!=expected:raise ValueError("Invalid independent updater source pin")
    for name,digest in p["files"].items():
        file=Path(root)/name
        if file.is_symlink() or not file.is_file() or hashlib.sha256(file.read_bytes()).hexdigest()!=digest:raise ValueError("Native update source pin mismatch")
