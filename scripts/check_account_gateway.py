"""Local current-provider account integration; no Actions or deployment."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import json,shlex,subprocess,sys

ROOT=Path(__file__).resolve().parents[1]
PIN=json.loads((ROOT/"config/account-gateway-pin.json").read_text())

def digest(path):return sha256(path.read_bytes()).hexdigest()

def main(foundation,staff,reg,compiler,website=None,candidate=None,android_jar=None,android_probe=None,manual_foundation=None,
         reviewed_release=None,reviewed_key=None,expected_manifest=None,expected_key=None):
    for artifact,name in ((staff,"staff"),(reg,"reg")):
        if digest(artifact)!=PIN[name]["artifact_sha256"]:raise ValueError("Provider artifact mismatch")
    for name,expected in PIN["source_sha256"].items():
        if digest(foundation/name)!=expected:raise ValueError("Foundation gateway source mismatch")
    reviewed=(reviewed_release,reviewed_key,expected_manifest,expected_key)
    if any(value is not None for value in reviewed) and not all(value is not None for value in reviewed):
        raise ValueError("Exact reviewed release/key and independent digests required")
    if PIN["staff"]["version"]=="0.1.0-dev.37" and reviewed_release is None:
        raise ValueError("Current exact provider cohort requires a signed reviewed test release")
    if reviewed_release is not None and (website is None or candidate is None or manual_foundation is not None):
        raise ValueError("Reviewed current cohort requires exact Website/Foundation and separate native self-test")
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
        if reviewed_release is None:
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
            if reviewed_release is not None:
                # Import only the explicitly pinned Foundation source under its own local
                # test script. The actual signed reviewed-adapter gate independently
                # checks all included files, compatibility and provider contract pins.
                sys.path[:0]=[str(foundation/"src"),str(foundation/"scripts")]
                from lfc_foundation.ecosystem.manifest import verify_release
                from bench_update.connected_runtime import connected_arguments
                from bench_update.reviewed_adapter import SELECTOR,child_trust_args
                raw=(reviewed_release/"manifest.json").read_bytes();key=reviewed_key.read_bytes()
                if len(key)!=32 or sha256(raw).hexdigest()!=expected_manifest or sha256(key).hexdigest()!=expected_key:
                    raise ValueError("Independent reviewed manifest/key digest mismatch")
                data=verify_release(raw,(reviewed_release/"manifest.ed25519").read_bytes(),key,
                                    channel="bench-fixture-test",host_platform="linux-x86_64-cpython312")
                rows={r["id"]:r for r in data["artifacts"]}
                for lane,name in (("staff-service","staff"),("registration-service","reg"),("website-service","website")):
                    pin=PIN[name]
                    if any(rows[lane][field]!=pin[key] for field,key in (("sha256","artifact_sha256"),("version","version"),("source_commit","source_commit"))):
                        raise ValueError("Exact reviewed provider metadata differs")
                if rows["foundation-core"]["sha256"]!=PIN["runtime_sha256"]:
                    raise ValueError("Exact reviewed Foundation artifact differs")
                digest_,args=connected_arguments(reviewed_release)
                if digest_!=expected_manifest or args[1]!=SELECTOR:
                    raise ValueError("Exact reviewed connected adapter required")
                args=child_trust_args(args,key,"linux-x86_64-cpython312")
            else:
                args=["--cohort","round3-pairing","--foundation",str(candidate),"--staff",str(staff),
                      "--reg",str(reg),"--website",str(website)]
            subprocess.run([sys.executable,str(foundation/"scripts/account_bench.py"),*args,
                            "--self-test","--windows-paired-probe",str(probe),*android],check=True,timeout=180)

if __name__=="__main__":
    parser=ArgumentParser(description=__doc__)
    parser.add_argument("--foundation",type=Path,required=True)
    parser.add_argument("--staff",type=Path,required=True);parser.add_argument("--reg",type=Path,required=True)
    parser.add_argument("--compiler",default="g++");parser.add_argument("--website",type=Path);parser.add_argument("--foundation-candidate",type=Path);parser.add_argument("--android-jar",type=Path);parser.add_argument("--android-probe",type=Path);parser.add_argument("--manual-foundation",type=Path)
    parser.add_argument("--reviewed-release",type=Path);parser.add_argument("--reviewed-test-key",type=Path)
    parser.add_argument("--expected-reviewed-manifest-sha256");parser.add_argument("--expected-reviewed-key-sha256")
    args=parser.parse_args();main(args.foundation.resolve(),args.staff.resolve(),args.reg.resolve(),args.compiler,args.website.resolve() if args.website else None,args.foundation_candidate.resolve() if args.foundation_candidate else None,args.android_jar.resolve() if args.android_jar else None,args.android_probe.resolve() if args.android_probe else None,args.manual_foundation.resolve() if args.manual_foundation else None,
        args.reviewed_release.resolve() if args.reviewed_release else None,args.reviewed_test_key.resolve() if args.reviewed_test_key else None,
        args.expected_reviewed_manifest_sha256,args.expected_reviewed_key_sha256)
