"""Verify exact Foundation header consumption and portable diagnostic binary."""
from pathlib import Path
import json,re,shutil,subprocess,sys,tempfile
from zipfile import ZipFile

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from build import compile_build


def run(candidate):
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp)
        a,h1=compile_build(candidate,root/"a","portable")
        b,h2=compile_build(candidate,root/"b","portable")
        assert h1==h2 and a.read_bytes()==b.read_bytes()
        # Keep diagnostic version and deterministic package filename in lockstep
        # with the actual declared source version, not a stale prior transaction.
        match=re.search(r'\bversion\s*=\s*"([0-9]+\.[0-9]+\.[0-9]+-dev\.[0-9]+)"', (ROOT/"src/config.hpp").read_text())
        assert match, "Declared native version unavailable"
        expected=match.group(1)
        assert a.name=="lfc-windows-portable-"+expected
        info=json.loads(subprocess.check_output([str(a),"test"],text=True,timeout=5))
        assert info=={"service":"LFC-Windows","version":expected,"foundation_version":"0.1.0-dev.18","profile":"test",
                     "audience":"staff-only","authenticated":False,"network":"disabled"}
        assert subprocess.run([str(a),"production"],capture_output=True,timeout=5).returncode==2
        header=root/"foundation/presentation.hpp";header.parent.mkdir()
        with ZipFile(next(candidate.glob("*-shared.zip"))) as archive:header.write_bytes(archive.read("native/windows/presentation.hpp"))
        tool=root/"workspace-test"
        subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-I",str(root),"-I",str(ROOT/"src"),str(ROOT/"tests/workspace.cpp"),"-o",str(tool)],check=True,timeout=30)
        subprocess.run([str(tool)],check=True,timeout=5)
        bad=root/"bad";shutil.copytree(candidate,bad)
        with next(bad.glob("*-shared.zip")).open("ab") as stream:stream.write(b"tampered")
        try:compile_build(bad,root/"reject","portable")
        except ValueError:pass
        else:raise AssertionError("Tamper not rejected")
    print("Portable C++ compiler, reproducible binary, pinned Foundation, staff-only diagnostics and tamper denial passed. Native EXE not verified.")
    return 0


if __name__=="__main__":raise SystemExit(run(Path(sys.argv[1]).absolute()))
