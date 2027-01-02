"""Exact current Staff source, safety roles and Windows WorkspaceActions over local TEST HTTPS."""
from pathlib import Path
from threading import Thread
from tempfile import TemporaryDirectory
import os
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
        from lfc_foundation.security import SecretValue,TlsServerPolicy
        from lfc_foundation.values import new_id
        from staff_system.domain import EventScope,StaffRepository,migrate
        from staff_system.identity import StaffAuthority,Invitations,seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.incidents import Incidents
        from staff_system.console import ConsoleProvider,ConsoleServer

        root=Path(tmp);sr=root/"staff";cert,key=root/"cert.pem",root/"key.pem"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),
                        "-days","1","-subj","/CN=synthetic-safety","-addext","subjectAltName=IP:127.0.0.1",
                        "-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
        key.chmod(0o600)
        trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
        now=lambda:1000
        issuer=SyntheticAuthority(Config(profile="test"),trust,clock=now)
        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store)
            org,con,venue,event,other=(new_id() for _ in range(5));scope=EventScope(org,event)
            repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con")
            repo.create_venue(org,venue,"Synthetic venue")
            for selected in (scope,EventScope(org,other)):
                repo.create_edition(selected,con,venue,"Synthetic event","2027-01-01T00:00:00.000Z","2027-01-03T00:00:00.000Z")
                assert repo.transition(selected,0,"published")=="updated"
            admins=[]
            for _ in range(2):
                subject=new_id();seed_test_operator(store,trust,scope,subject,new_id(),2000)
                admins.append(issuer.issue(subject," ".join(ADMIN_ACTIONS)).access)
            auth=StaffAuthority(store,trust,issuer,clock=now);inv=Invitations(auth)
            def invite(role,actions):
                subject=new_id();request=inv.request(admins[0],scope,subject,role,1800)
                assert inv.approve(admins[1],scope,request)=="approved"
                issued=inv.issue(admins[0],scope,request)
                token=issuer.issue(subject,actions).access
                assert inv.accept(issued.secret,token)=="accepted"
                return token,issued.membership_id
            reporter,_=invite("volunteer","staff.shift.read staff.incident.read")
            safety,member=invite("safety-handler","staff.incident.read staff.incident.manage")
            secret=SecretValue(os.urandom(32))
            incidents=Incidents(auth,scope,secret)
            critical,routine=new_id(),new_id()
            assert incidents.report(reporter,critical,"critical","Synthetic narrative","Fixture only")=="reported"
            assert incidents.report(reporter,routine,"routine","Synthetic narrative","Fixture only")=="reported"
            proof_file=root/"fixture-proof";proof_file.touch(mode=0o600)
            def invoke(server,command,reference,expected,token=safety,edition=event):
                proof_file.write_text(token)
                subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),
                    f"https://127.0.0.1:{server.server_port}",str(cert),org,edition,str(proof_file),
                    command,reference,expected],check=True,timeout=15)
            with ConsoleServer(ConsoleProvider(sr,trust,issuer,profile="test",clock=now,
                    incident_keys={(org,event):secret,(org,other):SecretValue(os.urandom(32))}),
                    TlsServerPolicy(cert,key),profile="test") as server:
                thread=Thread(target=server.serve_forever,daemon=True);thread.start()
                try:
                    invoke(server,"queue",critical,"triaged")
                    invoke(server,"denied",critical,"",reporter)
                    invoke(server,"denied",critical,"",edition=other)
                    invoke(server,"0",critical,"triaged")
                    invoke(server,"queue",critical,"escalated")
                    # Existing owning escalation rule remains authoritative.
                    assert incidents.transition(safety,critical,1,"resolved")=="escalation-required"
                    invoke(server,"1",critical,"escalated")
                    invoke(server,"queue",critical,"resolved")
                    invoke(server,"2",critical,"resolved")
                    invoke(server,"0",routine,"triaged")
                    invoke(server,"queue",routine,"escalated or resolved")
                    invoke(server,"1",routine,"resolved")
                    assert incidents.queue(safety)==[]
                    assert auth.offboard(admins[0],scope,member)=="offboarded"
                    invoke(server,"denied",critical,"")
                    history=store.connection.execute("SELECT state,revision FROM staff_incident_history WHERE incident_id=? ORDER BY revision",(critical,)).fetchall()
                    assert history==[("reported",0),("triaged",1),("escalated",2),("resolved",3)]
                    assert store.connection.execute("PRAGMA foreign_key_check").fetchall()==[]
                finally:server.shutdown();thread.join(5)
    print("Verified exact Staff source blobs:",count)

if __name__=="__main__":main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
