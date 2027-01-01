"""Exact current Staff HTTPS -> compiled portable Windows WorkspaceActions.
No native EXE installation or actual accounts. Synthetic fixture tokens only.
"""
from pathlib import Path
from threading import Thread
import json,subprocess,sys,tempfile
from round4_workboard_provider_witness import verify_source

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="586e125a917ee71608a6352c425d30796b724893"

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
        from staff_system.identity import seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.console import ConsoleProvider,ConsoleServer
        contract=ROOT/"config/staff-role-console-v1.json"
        owning=json.loads((staff/"src/staff_system/console/console-v1.json").read_text())
        consumer=json.loads(contract.read_text())
        for cmd in ("panel-apply","vendor-apply"):
            assert owning["commands"][cmd]==consumer["commands"][cmd]
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);sr=root/"staff";cert,key=root/"cert.pem",root/"key.pem"
            subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-application","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
            clock=lambda:1000
            trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
            issuer=SyntheticAuthority(Config(profile="test"),trust,clock=clock)
            with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
                migrate(store);repo=StaffRepository(store)
                org,con,venue,event,panel,vendor,pool=(new_id() for _ in range(7))
                scope=EventScope(org,event)
                repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con");repo.create_venue(org,venue,"Synthetic venue")
                repo.create_edition(scope,con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-03T00:00:00.000Z");repo.transition(scope,0,"published")
                tokens=[]
                for _ in range(2):
                    subject=new_id();seed_test_operator(store,trust,scope,subject,new_id(),2000)
                    tokens.append(issuer.issue(subject," ".join(ADMIN_ACTIONS)).access)
                provider=ConsoleProvider(sr,trust,issuer,profile="test",clock=clock)
                def admin(command,body):return provider.invoke(tokens[0],None,org,event,command,body)
                assert admin("vendor-pool",{"pool":pool,"name":"Synthetic booths","capacity":2,"fee":1000})==(200,{"state":"created"})
                with ConsoleServer(provider,TlsServerPolicy(cert,key),profile="test") as server:
                    thread=Thread(target=server.serve_forever,daemon=True);thread.start()
                    try:
                        args=[str(executable),str(contract),f"https://127.0.0.1:{server.server_port}",str(cert),org,event,tokens[1],panel,vendor,pool]
                        subprocess.run([*args,"pending"],check=True,timeout=15)
                        assert admin("panel-review",{"application":panel,"approve":True})==(200,{"state":"approved"})
                        assert admin("vendor-review",{"application":vendor,"approve":True})==(200,{"state":"approved"})
                        assert repo.transition(scope,1,"closed")=="updated"
                        before=store.connection.execute("SELECT * FROM vendor_allocations").fetchall()
                        audit=store.connection.execute("SELECT count(*) FROM lfc_audit_v1").fetchone()[0]
                        subprocess.run([*args,"approved"],check=True,timeout=15)
                        assert store.connection.execute("SELECT count(*) FROM panel_applications").fetchone()[0]==1
                        assert store.connection.execute("SELECT count(*) FROM vendor_applications").fetchone()[0]==1
                        assert store.connection.execute("SELECT * FROM vendor_allocations").fetchall()==before
                        assert store.connection.execute("SELECT count(*) FROM lfc_audit_v1").fetchone()[0]==audit
                        print("PASS exact retries preserve application, allocation and audit counts")
                    finally:server.shutdown();thread.join(5)
    print("Verified exact Staff source blobs:",count)
if __name__=="__main__":main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
