"""Actual portable C++ Staff session proof over independently pinned TLS."""
from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile
from threading import Thread
import json,os,subprocess,tempfile,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from consume_pin import parse_pin,verify_pin


def run(candidate,staff_package):
    pin=json.loads((ROOT/"config/staff-console-pin.json").read_text())
    assert sha256(staff_package.read_bytes()).hexdigest()==pin["artifact_sha256"]
    with ZipFile(staff_package) as archive:
        raw=archive.read("staff_system/console/console-v1.json")
        assert sha256(raw).hexdigest()==pin["contract_sha256"] and raw==(ROOT/"config/staff-console-v1.json").read_bytes()
    foundation=parse_pin((ROOT/"config/foundation-pin.json").read_bytes(),"LFC-Windows")
    artifacts=verify_pin(candidate.absolute(),foundation)
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp);jar=root/"foundation.pyz";jar.write_bytes(artifacts[foundation["artifacts"][0]["name"]])
        sys.path.insert(0,str(jar));sys.path.insert(0,str(staff_package))
        from lfc_foundation.config import Config
        from lfc_foundation.data import LocalStore,StoreConfig
        from lfc_foundation.identity import TrustPolicy,SyntheticAuthority
        from lfc_foundation.security import TlsServerPolicy
        from lfc_foundation.values import new_id
        from staff_system.domain import StaffRepository,EventScope,migrate
        from staff_system.identity import seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.console import ConsoleProvider,ConsoleServer
        staff_root=root/"staff"
        with LocalStore(StoreConfig(staff_root,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store);org,con,venue,event,other=[new_id() for _ in range(5)]
            scope=EventScope(org,event)
            repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con");repo.create_venue(org,venue,"Synthetic venue")
            for e in (event,other):repo.create_edition(EventScope(org,e),con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-02T00:00:00.000Z")
            trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
            issuer=SyntheticAuthority(Config(profile="test"),trust,clock=lambda:1000)
            subject=new_id();seed_test_operator(store,trust,scope,subject,new_id(),2000)
            token=issuer.issue(subject," ".join(ADMIN_ACTIONS)).access
            token_file=root/"synthetic-proof"
            fd=os.open(token_file,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
            with os.fdopen(fd,"w") as f:f.write(token)
            cert,key=root/"cert.pem",root/"key.pem"
            subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-desktop","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
            header=root/"foundation/presentation.hpp";header.parent.mkdir()
            with ZipFile(candidate/ foundation["artifacts"][1]["name"]) as bundle:header.write_bytes(bundle.read("native/windows/presentation.hpp"))
            target=root/"session-test"
            sources=[str(ROOT/"src/api"/name) for name in ("json.cpp","transport_common.cpp","curl_transport.cpp","session.cpp","session_controller.cpp")]
            subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-I",str(ROOT/"src"),"-I",str(root),str(ROOT/"tests/session_test.cpp"),*sources,"-lcurl","-o",str(target)],check=True,timeout=60)
            with ConsoleServer(ConsoleProvider(staff_root,trust,issuer,profile="test",clock=lambda:1000),TlsServerPolicy(cert,key),profile="test") as server:
                thread=Thread(target=server.serve_forever,daemon=True);thread.start()
                try:subprocess.run([str(target),f"https://127.0.0.1:{server.server_port}",org,event,str(cert),str(token_file),other],check=True,timeout=20)
                finally:server.shutdown();thread.join(3)
    print("Actual C++ public-private staff session TLS, MFA, scope/expiry, malformed values and certificate denial passed.")
    return 0


if __name__=="__main__":raise SystemExit(run(Path(sys.argv[1]).absolute(),Path(sys.argv[2]).absolute()))
