"""Actual reproducible unsigned Windows cross-build, PE and import checks."""
from pathlib import Path
import sys,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from build import compile_build

def run(candidate,compiler,curl):
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        a,h=compile_build(candidate,root/"a","windows",str(compiler),curl=curl)
        b,h2=compile_build(candidate,root/"b","windows",str(compiler),curl=curl)
        assert h==h2 and a.read_bytes()==b.read_bytes()
        raw=a.read_bytes();offset=int.from_bytes(raw[60:64],"little")
        assert raw[offset:offset+4]==b"PE\0\0" and int.from_bytes(raw[offset+4:offset+6],"little")==0x8664
        imports=subprocess.check_output([str(compiler.parent/"llvm-objdump"),"-p",str(a)],text=True,timeout=15)
        assert "USER32.dll" in imports and "WINHTTP.dll" in imports and "ADVAPI32.dll" in imports
        assert "libc++.dll" not in imports and "libunwind.dll" not in imports and "libcurl" not in imports.lower()
        assert "CRYPT32.dll" in imports and "bcrypt.dll" in imports.lower() and b"CertCreateCertificateChainEngine" in raw
        print("Actual reproducible x64 PE32+ cross-build and OS-only imports verified; no target execution or signature.")
if __name__=="__main__":run(Path(sys.argv[1]),Path(sys.argv[2]),Path(sys.argv[3]))
