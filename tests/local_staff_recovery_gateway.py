"""Actual portable C++ against the exact optional Foundation Staff recovery TLS fixture."""
from pathlib import Path
from subprocess import run,check_output,Popen,PIPE
from tempfile import TemporaryDirectory
from hashlib import sha256
import json,sys,select,shlex
ROOT=Path(__file__).resolve().parents[1]

def main(candidate,foundation,staff,enabled):
    pin=json.loads((ROOT/"config/local-staff-recovery-pin.json").read_text())
    assert check_output(["git","-C",str(foundation),"rev-parse","HEAD"],text=True).strip()==pin["foundation_host_commit"]
    assert not check_output(["git","-C",str(foundation),"status","--porcelain"],text=True).strip()
    assert sha256((foundation/pin["foundation_gateway_source"]).read_bytes()).hexdigest()==pin["foundation_gateway_sha256"]
    assert sha256(staff.read_bytes()).hexdigest()==pin["staff_sha256"]
    sys.path.insert(0,str(foundation/"tests"))
    from native_staff_recovery_integration import fixture
    with TemporaryDirectory() as tmp:
        root=Path(tmp);probe=root/"probe"
        names=["tests/local_staff_recovery_probe.cpp","src/account/local_staff.cpp","src/account/session.cpp","src/account/tls.cpp","src/api/json.cpp","src/bench/bench_routes.cpp","src/bench/bench_profile.cpp"]
        flags=shlex.split(check_output(["pkg-config","--cflags","--libs","libcurl","openssl"],text=True))
        run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-O2",*(str(ROOT/n) for n in names),*flags,"-o",str(probe)],check=True,timeout=120)
        with fixture(candidate,staff,enabled) as state:
            der=root/"ca.der";run(["openssl","x509","-in",str(state.ca),"-outform","DER","-out",str(der)],check=True)
            info=root/"connection.json";info.write_text(json.dumps({"origin":state.origin,"fingerprint":state.pin,"certificate":str(der)}))
            with Popen([str(probe),str(info),"enabled" if enabled else "disabled"],stdin=PIPE,stdout=PIPE,text=True,bufsize=1) as proc:
                try:
                    while True:
                        assert select.select([proc.stdout],[],[],30)[0]
                        line=proc.stdout.readline().strip()
                        if line=="ADVANCE":
                            state.advance();proc.stdin.write(f"{state.account.clock()} {state.otp()}\n");proc.stdin.flush()
                        elif line=="PASS":break
                        else:raise AssertionError("Unexpected recovery probe outcome")
                    assert proc.wait(timeout=10)==0
                finally:
                    if proc.poll() is None:proc.kill();proc.wait()
    print("Actual Windows Staff recovery TLS:",enabled,"PASS")
if __name__=="__main__":
    if len(sys.argv)==4:
        for mode in ("disabled","enabled"):
            run([sys.executable,str(Path(__file__).resolve()),*sys.argv[1:4],mode],check=True,timeout=180)
    else:main(*(Path(v).resolve() for v in sys.argv[1:4]),sys.argv[4]=="enabled")
