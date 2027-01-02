"""Exact current Staff HTTPS -> compiled portable Windows review receipts.
No native EXE installation or actual accounts. Synthetic fixture tokens only.
"""
from pathlib import Path
from threading import Thread
import json,subprocess,sys,tempfile
from round4_workboard_provider_witness import verify_source

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="a4b62364a6a45abc3ecdfb6df69da8470fbabdc3"

def main(staff,foundation,executable,*,staff_tree=STAFF_TREE):
    count=verify_source(staff,staff_tree)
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
        for cmd in ("panel-review","vendor-review"):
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
                        def review(command,reference,approve,state,note):
                            args=[str(executable),str(contract),f"https://127.0.0.1:{server.server_port}",str(cert),org,event,tokens[0],command,reference,str(approve).lower(),state,note]
                            subprocess.run(args,check=True,timeout=15)
                        def apply(command,body):
                            assert provider.invoke(tokens[1],None,org,event,command,body)==(200,{"state":"pending"})
                        p2,p3,v2,v3,v4=(new_id() for _ in range(5))
                        for entry in (panel,p2,p3):
                            apply("panel-apply",{"application":entry,"title":"Synthetic panel","description":"Fixture only","minutes":60})
                        for entry in (vendor,v2,v3,v4):
                            apply("vendor-apply",{"application":entry,"pool":pool,"name":"Synthetic booth","kind":"artist","booths":2})
                        review("panel-review",panel,True,"approved","Recorded owning decision")
                        review("panel-review",p2,False,"rejected","Recorded owning decision")
                        review("vendor-review",vendor,True,"approved","Recorded owning decision")
                        review("vendor-review",v2,False,"rejected","Recorded owning decision")
                        review("vendor-review",v3,True,"full","No new decision confirmed")
                        assert repo.transition(scope,1,"closed")=="updated"
                        before=store.connection.execute("SELECT * FROM vendor_allocations").fetchall()
                        audit=store.connection.execute("SELECT count(*) FROM lfc_audit_v1").fetchone()[0]
                        for cmd,yes,no,new in (("panel-review",panel,p2,p3),("vendor-review",vendor,v2,v4)):
                            review(cmd,yes,True,"approved","Recorded owning decision")
                            review(cmd,yes,False,"approved","differs from requested decision")
                            review(cmd,no,False,"rejected","Recorded owning decision")
                            review(cmd,no,True,"rejected","differs from requested decision")
                            review(cmd,new,True,"unavailable","No new decision confirmed")
                        assert store.connection.execute("SELECT count(*) FROM panel_applications").fetchone()[0]==3
                        assert store.connection.execute("SELECT count(*) FROM vendor_applications").fetchone()[0]==4
                        assert len(before)==1
                        assert store.connection.execute("SELECT * FROM vendor_allocations").fetchall()==before
                        assert store.connection.execute("SELECT count(*) FROM lfc_audit_v1").fetchone()[0]==audit
                        print("PASS closed retries preserve exact review decisions, allocation and audit counts")
                    finally:server.shutdown();thread.join(5)
    print("Verified exact Staff source blobs:",count)
if __name__=="__main__":main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
