"""Actual compiled Windows typed department affiliation controller through owning Staff TLS."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread
from zipfile import ZipFile
from datetime import datetime,timezone
import json,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def run(candidate,staff):
    pin=json.loads((ROOT/"config/staff-department-console-pin.json").read_text())
    assert sha256(staff.read_bytes()).hexdigest()==pin["artifact_sha256"]
    with ZipFile(staff) as archive:
        contract=archive.read("staff_system/console/console-v1.json")
        assert sha256(contract).hexdigest()==pin["contract_sha256"] and contract==(ROOT/"config/staff-department-console-v1.json").read_bytes()
        upstream=json.loads(archive.read("staff_system/foundation-pin.json"))
    row=next(a for a in upstream["artifacts"] if a["name"].endswith(".pyz"))
    pyz=candidate/row["name"];assert sha256(pyz.read_bytes()).hexdigest()==row["sha256"]
    sys.path[:0]=[str(staff),str(pyz)]
    from lfc_foundation.config import Config
    from lfc_foundation.data import LocalStore,StoreConfig
    from lfc_foundation.identity import TrustPolicy,SyntheticAuthority
    from lfc_foundation.security import TlsServerPolicy
    from lfc_foundation.values import new_id,format_timestamp
    from staff_system.domain import EventScope,StaffRepository,migrate
    from staff_system.identity import StaffAuthority,seed_test_operator
    from staff_system.identity.directory import ADMIN_ACTIONS
    from staff_system.operations.shifts import Shifts
    from staff_system.console import ConsoleProvider,ConsoleServer
    now=1800000000;clock=lambda:now;stamp=lambda n:format_timestamp(datetime.fromtimestamp(n,timezone.utc))
    with TemporaryDirectory() as tmp:
        root=Path(tmp);store_root=root/"staff"
        trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
        issuer=SyntheticAuthority(Config(profile="test"),trust,clock=clock)
        with LocalStore(StoreConfig(store_root,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store);org,con,venue,event,dept=[new_id() for _ in range(5)];scope=EventScope(org,event)
            repo.create_organization(org,"Synthetic");repo.create_convention(org,con,"Synthetic");repo.create_venue(org,venue,"Synthetic")
            repo.create_edition(scope,con,venue,"Synthetic",stamp(now-100),stamp(now+1200))
            repo.create_department(scope,dept,"Synthetic department")
            repo.create_department(scope,new_id(),"Other department")
            subjects=[new_id() for _ in range(3)]
            members=[seed_test_operator(store,trust,scope,s,new_id(),now+1200) for s in subjects]
            token=issuer.issue(subjects[0]," ".join(ADMIN_ACTIONS)).access
            second=issuer.issue(subjects[1]," ".join(ADMIN_ACTIONS)).access
            auth=StaffAuthority(store,trust,issuer,clock=clock);shifts=Shifts(auth)
            assert auth.publish_edition(token,scope,0)=="published"
            for i in range(2):
                shift=new_id();assert shifts.create(token,scope,shift,dept,"Synthetic shift",stamp(now-10+i*200),stamp(now+100+i*200),3)=="created"
                if i==0:
                    for member in members:assert shifts.assign(token,scope,shift,member)=="assigned"
            with store.transaction() as db:
                for member in members:db.execute("INSERT INTO staff_personnel_labels VALUES(?,?,?,?,?)",(member,org,event,"Synthetic same",1))
        proof=root/"proof";proof.touch(mode=0o600);proof.write_text(token)
        other=root/"other-proof";other.touch(mode=0o600);other.write_text(second)
        cert,key=root/"cert.pem",root/"key.pem"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-sha256","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-department","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
        target=root/"department"
        sources=[ROOT/"src/api"/f for f in ("json.cpp","transport_common.cpp","curl_transport.cpp","session.cpp","console.cpp","operations.cpp","desk.cpp","desk_workspace.cpp","program.cpp","program_workspace.cpp","workboard_workspace.cpp","shift_workspace.cpp","hr_workspace.cpp","hr_identity_workspace.cpp","attendance_workspace.cpp","department_workspace.cpp","role_workspace.cpp","workspace_actions.cpp")]
        sources.extend([ROOT/"src/offline/file_storage.cpp",ROOT/"src/offline/openssl_crypto.cpp"])
        subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-O0",str(ROOT/"tests/department_console_test.cpp"),*map(str,sources),"-lcurl","-lcrypto","-o",str(target)],check=True,timeout=120)
        with ConsoleServer(ConsoleProvider(store_root,trust,issuer,profile="test",clock=clock),TlsServerPolicy(cert,key),profile="test") as server:
            t=Thread(target=server.serve_forever,daemon=True);t.start()
            try:subprocess.run([str(target),f"https://127.0.0.1:{server.server_port}",org,event,str(cert),str(ROOT/"config/staff-department-console-v1.json"),str(proof),str(other)],check=True,timeout=30)
            finally:server.shutdown();t.join(3)
        with LocalStore(StoreConfig(store_root,"LFC-Staff-System","test")) as store:
            assert store.connection.execute("SELECT department_id,revision FROM staff_department_affiliations").fetchall()==[(None,2)]
            assert store.connection.execute("SELECT count(*) FROM staff_department_affiliation_events").fetchone()[0]==2
            assert store.connection.execute("SELECT count(*) FROM staff_shift_attendance").fetchone()[0]==0
if __name__=="__main__":run(*(Path(p).absolute() for p in sys.argv[1:]))
