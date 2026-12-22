"""Actual PE package signing/staging and rollback pointer; no install/launch."""
import sys,tempfile,json
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from test_package import pack,verify,stage,select
from cryptography.exceptions import InvalidSignature
def run(old,new,license_file):
    with tempfile.TemporaryDirectory() as d:
        root=Path(d);staging=root/"staging"
        commits=["1"*40,"2"*40];exes=[old,new]
        versions=[p.name.removeprefix("lfc-windows-").removesuffix(".exe") for p in exes]
        dirs=[root/"first",root/"second"]
        for exe,v,c,p in zip(exes,versions,commits,dirs,strict=True):
            pack(exe,v,c,license_file,p);verify(p,p/"test-public-key.bin",v,c)
            stage(p,p/"test-public-key.bin",v,c,staging);select(staging,p/"test-public-key.bin",v,c)
        try:verify(dirs[1],dirs[0]/"test-public-key.bin",versions[1],commits[1]);raise AssertionError()
        except InvalidSignature:pass
        damaged=staging/(versions[1]+"-"+commits[1])/new.name
        with damaged.open("ab") as f:f.write(b"x")
        try:select(staging,dirs[1]/"test-public-key.bin",versions[1],commits[1]);raise AssertionError()
        except ValueError:pass
        select(staging,dirs[0]/"test-public-key.bin",versions[0],commits[0])
        assert json.loads((staging/"current.json").read_bytes())["version"]==versions[0]
        print("Actual signed development package, independent-key/tamper denial, staged rollback passed; no Authenticode or launch.")
if __name__=="__main__":run(*(Path(p) for p in sys.argv[1:]))
