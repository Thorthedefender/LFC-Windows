"""Actual Staff29 against exact Foundation60 and compiled native portable HR controller."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread
from zipfile import ZipFile
import json,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
def run(candidate,staff):
    pin=json.loads((ROOT/"config/staff-hr-console-pin.json").read_text())
    assert sha256(staff.read_bytes()).hexdigest()==pin["artifact_sha256"]
    with ZipFile(staff) as archive:
        contract=archive.read("staff_system/console/console-v1.json")
        assert sha256(contract).hexdigest()==pin["contract_sha256"] and contract==(ROOT/"config/staff-hr-console-v1.json").read_bytes()
        upstream=json.loads(archive.read("staff_system/foundation-pin.json"))
    pyz=candidate/"lfc-foundation-0.1.0-dev.60.pyz"
    assert sha256(pyz.read_bytes()).hexdigest()==next(a["sha256"] for a in upstream["artifacts"] if a["name"]==pyz.name)
    sys.path[:0]=[str(staff),str(pyz)]
    from lfc_foundation.config import Config
    from lfc_foundation.data import LocalStore,StoreConfig
    from lfc_foundation.identity import TrustPolicy,SyntheticAuthority
    from lfc_foundation.security import TlsServerPolicy
    from lfc_foundation.values import new_id
    from staff_system.domain import EventScope,StaffRepository,migrate
    from staff_system.identity import StaffAuthority,Invitations,seed_test_operator
    from staff_system.identity.directory import ADMIN_ACTIONS
    from staff_system.operations.shifts import Shifts
    from staff_system.console import ConsoleProvider,ConsoleServer
    with TemporaryDirectory() as tmp:
        root=Path(tmp);store_root=root/"staff"
        trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
        issuer=SyntheticAuthority(Config(profile="test"),trust,clock=lambda:1000)
        with LocalStore(StoreConfig(store_root,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store)
            org,con,venue,event,dept=[new_id() for _ in range(5)];scope=EventScope(org,event)
            repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con");repo.create_venue(org,venue,"Synthetic venue")
            repo.create_edition(scope,con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-02T00:00:00.000Z")
            repo.create_department(scope,dept,"Synthetic test department")
            tokens=[]
            for _ in range(2):
                subject=new_id();seed_test_operator(store,trust,scope,subject,new_id(),2000)
                tokens.append(issuer.issue(subject," ".join(ADMIN_ACTIONS)).access)
            authority=StaffAuthority(store,trust,issuer,clock=lambda:1000);inv=Invitations(authority);subject=new_id()
            request=inv.request(tokens[0],scope,subject,"volunteer",1800);assert inv.approve(tokens[1],scope,request)=="approved"
            gift=inv.issue(tokens[0],scope,request);volunteer=issuer.issue(subject,"staff.shift.read").access
            assert inv.accept(gift.secret,volunteer)=="accepted"
            # Two distinct active volunteers can legitimately share a display name.
            other_subject=new_id();other_request=inv.request(tokens[0],scope,other_subject,"volunteer",1800,display_name="Synthetic Diana")
            assert inv.approve(tokens[1],scope,other_request)=="approved"
            other_gift=inv.issue(tokens[0],scope,other_request)
            other_volunteer=issuer.issue(other_subject,"staff.shift.read").access
            assert inv.accept(other_gift.secret,other_volunteer)=="accepted"
            shift=new_id();shifts=Shifts(authority)
            assert shifts.create(tokens[0],scope,shift,dept,"Synthetic shift","2027-01-01T01:00:00.000Z","2027-01-01T02:00:00.000Z",2)=="created"
            assert shifts.apply(volunteer,scope,shift)["state"]=="pending"
            assert shifts.apply(other_volunteer,scope,shift)["state"]=="pending"
        files=[]
        for i,token in enumerate(tokens):
            p=root/f"proof-{i}";p.touch(mode=0o600);p.write_text(token);files.append(p)
        cert,key=root/"cert.pem",root/"key.pem"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-hr","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
        target=root/"native-hr"
        sources=[ROOT/"src/api"/f for f in ("json.cpp","transport_common.cpp","curl_transport.cpp","session.cpp","console.cpp","operations.cpp","desk.cpp","desk_workspace.cpp","program.cpp","program_workspace.cpp","workboard_workspace.cpp","shift_workspace.cpp","hr_workspace.cpp","hr_identity_workspace.cpp","attendance_workspace.cpp","department_workspace.cpp","role_workspace.cpp","workspace_actions.cpp")]
        # Desk dependency used by the shared typed UI registry.
        sources.extend([ROOT/"src/offline/file_storage.cpp",ROOT/"src/offline/openssl_crypto.cpp"])
        subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-O0",str(ROOT/"tests/hr_console_test.cpp"),*map(str,sources),"-lcurl","-lcrypto","-o",str(target)],check=True,timeout=90)
        with ConsoleServer(ConsoleProvider(store_root,trust,issuer,profile="test",clock=lambda:1000),TlsServerPolicy(cert,key),profile="test") as server:
            t=Thread(target=server.serve_forever,daemon=True);t.start()
            try:subprocess.run([str(target),f"https://127.0.0.1:{server.server_port}",org,event,str(cert),str(ROOT/"config/staff-hr-console-v1.json"),*map(str,files)],check=True,timeout=20)
            finally:server.shutdown();t.join(3)
        with LocalStore(StoreConfig(store_root,"LFC-Staff-System","test")) as store:
            assert store.connection.execute("SELECT count(*) FROM staff_volunteer_requests WHERE state='approved'").fetchone()[0]==1
            assert store.connection.execute("SELECT count(*) FROM staff_shift_assignments").fetchone()[0]==1
if __name__=="__main__":run(*(Path(p).absolute() for p in sys.argv[1:]))
