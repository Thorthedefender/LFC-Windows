"""Local current-provider account integration; no Actions or deployment."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import json,shlex,subprocess,sys

ROOT=Path(__file__).resolve().parents[1]
PIN=json.loads((ROOT/"config/account-gateway-pin.json").read_text())

def digest(path):return sha256(path.read_bytes()).hexdigest()

def main(foundation,staff,reg,compiler):
    for artifact,name in ((staff,"staff"),(reg,"reg")):
        if digest(artifact)!=PIN[name]["artifact_sha256"]:raise ValueError("Provider artifact mismatch")
    for name,expected in PIN["source_sha256"].items():
        if digest(foundation/name)!=expected:raise ValueError("Foundation gateway source mismatch")
    with TemporaryDirectory(prefix="lfc-windows-account-") as work:
        work=Path(work)
        common=["src/account/session.cpp","src/api/json.cpp","src/bench/bench_routes.cpp"]
        def source(names):return [str(ROOT/p) for p in names]
        args=[compiler,"-std=c++20","-Wall","-Wextra","-Werror","-O2"]
        unit=work/"account-session-test"
        subprocess.run([*args,*source(["tests/account_session_test.cpp",*common]),"-o",str(unit)],check=True,timeout=90)
        subprocess.run([str(unit)],check=True,timeout=10)
        flags=shlex.split(subprocess.check_output(["pkg-config","--cflags","--libs","libcurl","openssl"],text=True))
        probe=work/"account-gateway-probe"
        subprocess.run([*args,*source(["tests/account_gateway_probe.cpp",*common,"src/account/tls.cpp","src/api/session.cpp","src/api/transport_common.cpp","src/bench/bench_profile.cpp"]),*flags,"-o",str(probe)],check=True,timeout=90)
        subprocess.run([sys.executable,str(foundation/"scripts/check_account_provider_dispatch.py"),str(staff),str(reg),"--windows-probe",str(probe)],check=True,timeout=90)

if __name__=="__main__":
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("--foundation",type=Path,required=True)
    parser.add_argument("--staff",type=Path,required=True);parser.add_argument("--reg",type=Path,required=True)
    parser.add_argument("--compiler",default="g++")
    args=parser.parse_args();main(args.foundation.resolve(),args.staff.resolve(),args.reg.resolve(),args.compiler)
