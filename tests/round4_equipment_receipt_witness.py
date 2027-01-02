"""Actual Staff logistics HTTPS through the portable Windows equipment entry point."""
from pathlib import Path
from threading import Thread
from tempfile import TemporaryDirectory
import subprocess
import sys
from round4_workboard_provider_witness import verify_source

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="d91e3b70f186f911009e51e4e953cf78f83a1afd"

def main(staff,foundation,executable):
    count=verify_source(staff,STAFF_TREE)
    sys.path.insert(0,str(staff/"src"))
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from lfc_foundation.config import Config
        from lfc_foundation.data import LocalStore,StoreConfig
        from lfc_foundation.identity import TrustPolicy,SyntheticAuthority
        from lfc_foundation.security import TlsServerPolicy
        from lfc_foundation.values import new_id
        from staff_system.domain import EventScope,StaffRepository,migrate
        from staff_system.identity import StaffAuthority,seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.logistics import Inventory
        from staff_system.logistics.provider import LogisticsProvider
        from staff_system.logistics.server import LogisticsServer
        root=Path(tmp);sr=root/"staff";cert,key=root/"cert.pem",root/"key.pem"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),
                        "-days","1","-subj","/CN=synthetic-equipment","-addext","subjectAltName=IP:127.0.0.1",
                        "-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
        key.chmod(0o600)
        proof_file=root/"fixture-proof";proof_file.touch(mode=0o600)
        trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
        now=lambda:1000
        issuer=SyntheticAuthority(Config(profile="test"),trust,clock=now)
        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store)
            org,con,venue,event,dept,item,loan=(new_id() for _ in range(7))
            scope=EventScope(org,event)
            repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con")
            repo.create_venue(org,venue,"Synthetic venue")
            repo.create_edition(scope,con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-03T00:00:00.000Z")
            repo.create_department(scope,dept,"Operations")
            assert repo.transition(scope,0,"published")=="updated"
            subjects=[new_id(),new_id()];actors=[new_id(),new_id()]
            for subject,actor in zip(subjects,actors):seed_test_operator(store,trust,scope,subject,actor,2000)
            token=issuer.issue(subjects[0]," ".join(ADMIN_ACTIONS)).access
            proof_file.write_text(token)
            member=store.connection.execute("SELECT id FROM staff_memberships WHERE actor_id=? AND edition_id=?",(actors[1],event)).fetchone()[0]
            auth=StaffAuthority(store,trust,issuer,clock=now);inventory=Inventory(auth)
            assert inventory.create(token,scope,item,dept,"Synthetic radios",2)=="created"
            def rows():return store.connection.execute("SELECT * FROM logistics_loans ORDER BY id").fetchall()
            def audit():return store.connection.execute("SELECT count(*) FROM lfc_audit_v1").fetchone()[0]
            baseline=audit()
            with LogisticsServer(LogisticsProvider(sr,trust,issuer,profile="test",clock=now),TlsServerPolicy(cert,key),profile="test") as server:
                thread=Thread(target=server.serve_forever,daemon=True);thread.start()
                try:
                    def invoke(command,expected,reference=loan):
                        subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),
                            f"https://127.0.0.1:{server.server_port}",str(cert),org,event,str(proof_file),command,
                            reference,item,member,"2",expected],check=True,timeout=15)
                    invoke("checkout","drop")
                    assert len(rows())==1 and rows()[0][0]==loan and rows()[0][6]=="checked-out"
                    assert audit()==baseline+1
                    committed=rows()
                    assert repo.transition(scope,1,"closed")=="updated"
                    invoke("checkout","checked-out")
                    assert rows()==committed and audit()==baseline+1
                    invoke("return","malformed")
                    returned=rows()
                    assert len(returned)==1 and returned[0][6]=="returned"
                    assert audit()==baseline+2
                    invoke("return","returned")
                    invoke("checkout","returned")
                    # A new loan can't be created in a closed convention.
                    invoke("checkout","drop",new_id())
                    assert rows()==returned and audit()==baseline+2
                    assert store.connection.execute("PRAGMA foreign_key_check").fetchall()==[]
                finally:server.shutdown();thread.join(5)
    print("Verified exact Staff source blobs:",count)

if __name__=="__main__":main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
