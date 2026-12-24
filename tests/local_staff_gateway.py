"""Local exact reviewed windows-staff gateway actual C++ TLS probe."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run,check_output,Popen,PIPE
from hashlib import sha256
from zipfile import ZipFile
import json,os,sys,select,secrets,shlex

ROOT=Path(__file__).resolve().parents[1]
PASSWORD="Synthetic-only portable Staff passphrase"


def main(candidate,foundation,cohort,enabled):
    pin=json.loads((ROOT/"config/local-staff-account-pin.json").read_text())
    # Source remains identical on the independently reviewed 021.23 handoff.
    assert check_output(["git","-C",str(foundation),"rev-parse","HEAD"],text=True).strip() in (pin["foundation_host_commit"],"f315e48442da61bca45b966952ddb91d7e673ae0","0d36426d2e6c21f5e2d2f2713d106c9e9fcf5f4b")
    assert not check_output(["git","-C",str(foundation),"status","--porcelain"],text=True).strip()
    assert sha256((foundation/pin["foundation_gateway_source"]).read_bytes()).hexdigest()==pin["foundation_gateway_sha256"]
    providers={"lfc-staff-system-0.1.0-dev.37.pyz":pin["staff_sha256"],
               "lfc-reg-system-0.1.0-dev.31.pyz":"e66a2da3dbc8cfa0880ad54db241789b1c080fdbee873f660ab1cc1a0231d147",
               "lfc-website-0.1.0-dev.36.pyz":"5733b5d6c07a25dd70172bff20006ada884666896dd608fecfe70b4f2e20defe"}
    for name,digest in providers.items():assert sha256((cohort/name).read_bytes()).hexdigest()==digest
    with ZipFile(cohort/"lfc-staff-system-0.1.0-dev.37.pyz") as z:
        assert sha256(z.read("staff_system/identity/local-credentials-v1.json")).hexdigest()==pin["credential_contract_sha256"]
    sys.path[:0]=[str(foundation/"scripts"),*(str(cohort/n) for n in providers)]
    from native_bench.providers import build_providers
    with TemporaryDirectory(prefix="lfc-win-local-staff-") as directory:
        root=Path(directory);probe=root/"probe"
        if enabled:
            unit=root/"local-staff-unit"
            unit_names=["tests/local_staff_session_test.cpp","src/account/local_staff.cpp","src/account/session.cpp","src/api/json.cpp","src/bench/bench_routes.cpp"]
            run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-O2",*(str(ROOT/n) for n in unit_names),"-o",str(unit)],check=True,timeout=90)
            run([str(unit)],check=True,timeout=10)
        names=["tests/local_staff_gateway_probe.cpp","src/account/local_staff.cpp","src/account/session.cpp","src/account/tls.cpp",
               "src/api/json.cpp","src/bench/bench_routes.cpp","src/bench/bench_profile.cpp"]
        flags=shlex.split(check_output(["pkg-config","--cflags","--libs","libcurl","openssl"],text=True))
        run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-O2",*(str(ROOT/n) for n in names),*flags,"-o",str(probe)],check=True,timeout=90)
        fixture=root/"fixture";fixture.mkdir(mode=0o700)
        with build_providers(fixture,candidate,900,account_binding=("127.0.0.1",("127.0.0.1",),900,True),
            round2_hr=True,hr_identity=True,attendance=True,wake_cohort=True,department_cohort=True,role_cohort=True,
            local_attendee=enabled,local_staff=enabled,staff_self_test=True) as state:
            gateway=state["gateway"];assert gateway.local_staff_available()==enabled
            config=root/"connection.json"
            data={"origin":gateway.origin,"fingerprint":gateway.fingerprint,"certificate":str(gateway.certificate),
                  "paired_code":gateway.code("windows-staff",manual=True)}
            with os.fdopen(os.open(config,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600),"w") as f:json.dump(data,f)
            cmd=[str(probe),str(config)]
            if not enabled:
                result=run([*cmd,"disabled"],input="1800000000 123456\n",text=True,capture_output=True,check=True,timeout=30)
                assert result.stdout.strip()=="ABSENT_DENIED"
            else:
                from staff_system.identity.local_mfa import otp
                from lfc_foundation.security import SecretValue
                training=state["staff_training"];clock=training.clock
                seed,other=secrets.token_bytes(32),secrets.token_bytes(32)
                def value(s):return otp(s,clock()//30)
                for handle,key,role in (("test-portable-volunteer",seed,"volunteer"),("test-portable-desk",other,"registration-desk")):
                    training.enroll(handle,SecretValue(PASSWORD.encode()),SecretValue(key),SecretValue(value(key).encode()),role)
                def send(proc,key):
                    clock.advance();proc.stdin.write(f"{clock()} {value(key)}\n");proc.stdin.flush()
                def expect(proc,line):
                    assert select.select([proc.stdout],[],[],30)[0],f"Timed out waiting for {line}"
                    actual=proc.stdout.readline().strip();assert actual==line,(line,actual)
                with Popen(cmd,stdin=PIPE,stdout=PIPE,text=True,bufsize=1) as proc:
                    try:
                        send(proc,seed);expect(proc,"READY_ROTATE")
                        send(proc,seed);expect(proc,"READY_RELOGIN")
                        send(proc,seed);expect(proc,"READY_DESK");send(proc,other)
                        expect(proc,"PORTABLE_STAFF_PASSED")
                        assert proc.wait(timeout=15)==0
                    finally:
                        if proc.poll() is None:proc.kill();proc.wait()
            assert not (fixture/"proofs").exists()
    print("Actual reviewed Windows Staff local accounts and paired gateway TLS regressions passed:",enabled)


if __name__=="__main__":
    if len(sys.argv)==4:
        for mode in ("disabled","enabled"):run([sys.executable,str(Path(__file__).resolve()),*sys.argv[1:4],mode],check=True,timeout=240)
    else:
        assert sys.argv[4] in ("disabled","enabled")
        main(*(Path(v).resolve() for v in sys.argv[1:4]),enabled=sys.argv[4]=="enabled")
