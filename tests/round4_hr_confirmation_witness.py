"""Actual current Staff HTTPS HR review with an interleaved convention closure."""
import json,subprocess,sys,tempfile
from pathlib import Path
from threading import Thread
from round4_workboard_provider_witness import verify_source

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="94bc320c3cbb893907f45599587f37de01c59d60"

def main(staff,foundation,executable):
    count=verify_source(staff,STAFF_TREE)
    sys.path[:0]=[str(staff/"src")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation):
        from lfc_foundation.config import Config
        from lfc_foundation.data import LocalStore,StoreConfig
        from lfc_foundation.identity import TrustPolicy,SyntheticAuthority
        from lfc_foundation.security import TlsServerPolicy
        from lfc_foundation.values import new_id
        from staff_system.domain import EventScope,StaffRepository,migrate
        from staff_system.identity import seed_test_operator,StaffAuthority
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.operations.shifts import Shifts
        from staff_system.console import ConsoleProvider,ConsoleServer
        contract=ROOT/"config/staff-role-console-v1.json"
        owning=json.loads((staff/"src/staff_system/console/console-v1.json").read_text())
        consumer=json.loads(contract.read_text())
        for cmd in ("hr-roster","hr-shift-review"):
            assert owning["commands"][cmd]==consumer["commands"][cmd]
        for closes in (True,False):
            with tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp);sr=root/"staff";cert,key=root/"cert.pem",root/"key.pem"
                subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-hr","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
                clock=lambda:1000
                trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
                issuer=SyntheticAuthority(Config(profile="test"),trust,clock=clock)
                with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
                    migrate(store);repo=StaffRepository(store)
                    org,con,venue,event,department,shift=(new_id() for _ in range(6));scope=EventScope(org,event)
                    repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con");repo.create_venue(org,venue,"Synthetic venue")
                    repo.create_edition(scope,con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-03T00:00:00.000Z")
                    repo.create_department(scope,department,"Synthetic desk");repo.transition(scope,0,"published")
                    subjects=[new_id(),new_id()]
                    for subject in subjects:seed_test_operator(store,trust,scope,subject,new_id(),2000)
                    tokens=[issuer.issue(s," ".join(ADMIN_ACTIONS)).access for s in subjects]
                    shifts=Shifts(StaffAuthority(store,trust,issuer,clock=clock))
                    assert shifts.create(tokens[0],scope,shift,department,"Synthetic shift","2027-01-01T01:00:00.000Z","2027-01-01T02:00:00.000Z",2)=="created"
                    assert shifts.apply(tokens[1],scope,shift)["state"]=="pending"
                proof=root/"proof";proof.touch(mode=0o600);proof.write_text(tokens[0])
                observed={"reads":0,"writes":0}
                provider=ConsoleProvider(sr,trust,issuer,profile="test",clock=clock)
                original=provider.invoke
                def interleaved(staff_token,reg_token,org_id,event_id,command,body):
                    if command=="hr-roster":
                        observed["reads"]+=1
                    if command=="hr-shift-review":observed["writes"]+=1
                    result=original(staff_token,reg_token,org_id,event_id,command,body)
                    if closes and command=="hr-roster" and observed["reads"]==1:
                        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as db:
                            assert StaffRepository(db).transition(scope,1,"closed")=="updated"
                    return result
                provider.invoke=interleaved
                with ConsoleServer(provider,TlsServerPolicy(cert,key),profile="test") as server:
                    thread=Thread(target=server.serve_forever,daemon=True);thread.start()
                    try:
                        subprocess.run([str(executable),str(contract),org,event,f"https://127.0.0.1:{server.server_port}",str(cert),str(proof),"false" if closes else "true"],check=True,timeout=20)
                    finally:server.shutdown();thread.join(5)
                assert observed=={"reads":2,"writes":0 if closes else 1},observed
                with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
                    assert store.connection.execute("SELECT state FROM staff_volunteer_requests").fetchall()==[("pending" if closes else "approved",)]
                    assert store.connection.execute("SELECT count(*) FROM staff_shift_assignments").fetchone()[0]==(0 if closes else 1)
                print("PASS actual HTTPS "+("interleaved convention closure denies stale rejection without write" if closes else "unchanged review approves once"))
    print("Verified exact Staff source blobs:",count)
if __name__=="__main__":main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
