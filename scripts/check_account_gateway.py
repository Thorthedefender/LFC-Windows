"""Local current-provider account integration; no Actions or deployment."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import json,shlex,subprocess,sys

ROOT=Path(__file__).resolve().parents[1]
PIN=json.loads((ROOT/"config/account-gateway-pin.json").read_text())

def digest(path):return sha256(path.read_bytes()).hexdigest()

def main(foundation,staff,reg,compiler,website=None,candidate=None,android_jar=None,android_probe=None,manual_foundation=None):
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
        subprocess.run([*args,*source(["tests/account_gateway_probe.cpp",*common,"src/account/tls.cpp","src/api/session.cpp","src/api/transport_common.cpp","src/bench/bench_profile.cpp","src/api/console.cpp","src/api/desk.cpp","src/api/finance.cpp","src/api/department_workspace.cpp","src/api/role_workspace.cpp","src/api/workspace_actions.cpp","src/offline/gateway.cpp"]),*flags,"-o",str(probe)],check=True,timeout=90)
        subprocess.run([sys.executable,str(foundation/"scripts/check_account_provider_dispatch.py"),str(staff),str(reg),"--windows-probe",str(probe)],check=True,timeout=90)
        if manual_foundation is not None:
            manual_pin=json.loads((ROOT/"config/manual-pairing-pin.json").read_text())
            for name,expected in manual_pin["source_sha256"].items():
                if digest(manual_foundation/name)!=expected:raise ValueError("Foundation manual gateway source mismatch")
            subprocess.run([sys.executable,str(manual_foundation/"scripts/check_account_provider_dispatch.py"),
                str(staff),str(reg),"--windows-probe",str(probe),"--manual"],check=True,timeout=90)

        if (website is None)!=(candidate is None):raise ValueError("Both current Website and Foundation candidate required.")
        if website is not None:
            if digest(website)!=PIN["website"]["artifact_sha256"] or digest(candidate/("lfc-foundation-"+PIN["provider_version"]+".pyz"))!=PIN["runtime_sha256"]:
                raise ValueError("Current Website/Foundation account artifact mismatch")
            from zipfile import ZipFile
            with ZipFile(staff) as archive:
                if archive.read("staff_system/console/console-v1.json")!=(ROOT/"config/staff-role-console-v1.json").read_bytes():raise ValueError("Current Windows console contract mismatch")
            if (android_jar is None)!=(android_probe is None):raise ValueError("Both Android JAR and paired probe required together.")
            android=[] if android_jar is None else ["--android-jar",str(android_jar),"--android-paired-probe",str(android_probe)]
            subprocess.run([sys.executable,str(foundation/"scripts/account_bench.py"),"--cohort","round3-pairing","--foundation",str(candidate),"--staff",str(staff),
                "--reg",str(reg),"--website",str(website),"--self-test","--windows-paired-probe",str(probe),*android],check=True,timeout=130)

if __name__=="__main__":
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("--foundation",type=Path,required=True)
    parser.add_argument("--staff",type=Path,required=True);parser.add_argument("--reg",type=Path,required=True)
    parser.add_argument("--compiler",default="g++");parser.add_argument("--website",type=Path);parser.add_argument("--foundation-candidate",type=Path);parser.add_argument("--android-jar",type=Path);parser.add_argument("--android-probe",type=Path);parser.add_argument("--manual-foundation",type=Path)
    args=parser.parse_args();main(args.foundation.resolve(),args.staff.resolve(),args.reg.resolve(),args.compiler,args.website.resolve() if args.website else None,args.foundation_candidate.resolve() if args.foundation_candidate else None,args.android_jar.resolve() if args.android_jar else None,args.android_probe.resolve() if args.android_probe else None,args.manual_foundation.resolve() if args.manual_foundation else None)
