"""Exact current Staff/Reg source and actual TLS portable Windows admission receipt.
Only isolated synthetic attendees and fixture staff; no native installation or host changes.
"""
from contextlib import ExitStack
from pathlib import Path
from threading import Thread
import json,subprocess,sys,tempfile

from round4_workboard_provider_witness import verify_source

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="959d5d36829b0dd8eb39a90288c401681d17da33"
REG_TREE="70c1b3fc204662f0bfbf9631cfdd522ba25c410e"


def main(staff,reg,foundation,exe):
    counts=(verify_source(staff,STAFF_TREE),verify_source(reg,REG_TREE))
    def read(path):return json.loads(path.read_bytes())
    own=read(staff/"src/staff_system/console/console-v1.json")
    web=read(ROOT/"config/staff-role-console-v1.json")
    for key in ("authentication","method","path","profile","provider","session_context_fields"):
        assert own[key]==web[key]
    for cmd in ("desk","session-info"):assert own["commands"][cmd]==web["commands"][cmd]
    own=read(reg/"src/reg_system/desk/desk-v1.json")
    relay=read(staff/"src/staff_system/integration/reg-desk-v1.2.json")
    for action in ("checkin",):
        route="/staff/v1/orgs/{org_id}/events/{event_id}/"+action+"/{resource_id}"
        assert own["paths"][route]==relay["paths"][route]
    for schema in ("Scan","Status"):assert own["components"]["schemas"][schema]==relay["components"]["schemas"][schema]
    assert (staff/"src/staff_system/integration/event-reference-v1.json").read_bytes()==(reg/"src/reg_system/integration/event-reference-v1.json").read_bytes()
    sys.path[:0]=[str(staff/"src"),str(reg/"src"),str(ROOT/"src")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),tempfile.TemporaryDirectory() as tmp,ExitStack() as stack:
        from lfc_foundation.config import Config
        from lfc_foundation.data import LocalStore,StoreConfig
        from lfc_foundation.identity import TrustPolicy,SyntheticAuthority,SubjectBinding
        from lfc_foundation.permissions import Grant
        from lfc_foundation.security import SecretValue,TlsServerPolicy,TlsClientPolicy
        from lfc_foundation.values import new_id,parse_id
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from staff_system.domain import EventScope,StaffRepository,migrate
        from staff_system.identity import seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.integration import EventReferenceProvider,ServiceDirectory,ReferenceServer
        from staff_system.integration.desk_client import RegDeskClient
        from staff_system.console import ConsoleProvider,ConsoleServer
        from reg_system.domain import EventScope as RegScope,RegRepository,migrate as reg_migrate
        from reg_system.integration import StaffEventClient
        from reg_system.catalog import CatalogAdmin,CatalogStaffDirectory,CatalogSales
        from reg_system.identity import AttendeeAuthority
        from reg_system.orders import Orders
        from reg_system.badges import Badges,BadgeStaff
        from reg_system.badges.credential import BadgeCredential
        from reg_system.desk import DeskProvider,DeskServer

        root=Path(tmp);sr=root/"staff";rr=root/"reg";now=1800000000;clock=lambda:now
        cert,key=root/"cert.pem",root/"key.pem"
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-admission","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
        tls=TlsServerPolicy(cert,key);client_tls=TlsClientPolicy(ca_file=cert)
        org,con,venue,event,service_subject,service_actor=(new_id() for _ in range(6))
        scope=EventScope(org,event);regscope=RegScope(org,event)
        st=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
        rt=TrustPolicy(st.issuer,"lfc-reg-api","staff",staff_acr=st.staff_acr)
        si=SyntheticAuthority(Config(profile="test"),st,clock=clock);ri=SyntheticAuthority(Config(profile="test"),rt,clock=clock)
        subjects=[new_id(),new_id()];actors=[new_id(),new_id()]
        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as store:
            migrate(store);repo=StaffRepository(store);repo.create_organization(org,"Synthetic org");repo.create_convention(org,con,"Synthetic con");repo.create_venue(org,venue,"Synthetic venue")
            repo.create_edition(scope,con,venue,"Synthetic event","2027-01-15T00:00:00.000Z","2027-01-16T00:00:00.000Z");repo.transition(scope,0,"published")
            for subject,actor in zip(subjects,actors,strict=True):seed_test_operator(store,st,scope,subject,actor,now+1000)
        actions=("reg.catalog.manage","reg.badge.checkin")
        stokens=[SecretValue(si.issue(s," ".join(ADMIN_ACTIONS)).access.encode()) for s in subjects]
        rtokens=[SecretValue(ri.issue(s," ".join(actions)).access.encode()) for s in subjects]
        mapping=dict(zip(subjects,actors,strict=True))
        class Directory:
            def resolve(self,issuer,subject):return SubjectBinding(mapping[subject],"staff",True) if issuer==rt.issuer and subject in mapping else None
        grants=tuple(Grant(a,"staff",org,event,action,"allow",now+1000) for a in actors for action in actions)
        def server(value):
            stack.enter_context(value);thread=Thread(target=value.serve_forever,daemon=True);thread.start()
            def stop():value.shutdown();thread.join(5)
            stack.callback(stop)
            return f"https://127.0.0.1:{value.server_port}"
        service_trust=TrustPolicy("https://service.synthetic.invalid","lfc-staff-api","service")
        service_issuer=SyntheticAuthority(Config(profile="test"),service_trust,clock=clock)
        reference=EventReferenceProvider(sr,service_trust,service_issuer,ServiceDirectory(service_trust.issuer,service_subject,service_actor),(Grant(service_actor,"service",org,event,"staff.event.reference","allow",now+500),),profile="test",clock=clock)
        service_token=SecretValue(service_issuer.issue(service_subject,"staff.event.reference").access.encode())
        staff_client=StaffEventClient(server(ReferenceServer(reference,tls,profile="test")),lambda:service_token,client_tls,profile="test")
        at=TrustPolicy("https://attendee.synthetic.invalid","lfc-reg-api","attendee")
        ai=SyntheticAuthority(Config(profile="test"),at,clock=clock)
        class AttendeeProof:
            def inspect(self,token):
                claims=ai.inspect(token);claims["lfc_account_verified"]=True;return claims
        signing=Ed25519PrivateKey.generate()
        credential=BadgeCredential(SecretValue(signing.private_bytes_raw()),signing.public_key().public_bytes_raw(),profile="test")
        with LocalStore(StoreConfig(rr,"LFC-Reg-System","test")) as rs:
            reg_migrate(rs);repo=RegRepository(rs);repo.refresh_event(regscope,staff_client,"2027-01-15T00:00:00.000Z")
            catalog=CatalogAdmin(rs,rt,ri,CatalogStaffDirectory(rt.issuer,subjects[0],actors[0]),(Grant(actors[0],"staff",org,event,"reg.catalog.manage","allow",now+1000),),clock=clock)
            pool,tier,hold,cart,order=(new_id() for _ in range(5));catalog.pool(rtokens[0].reveal_text(),regscope,pool,"Synthetic pool",2)
            catalog.tier(rtokens[0].reveal_text(),regscope,tier,pool,"Synthetic tier",0,"2027-01-01T00:00:00.000Z","2027-04-01T00:00:00.000Z","verified-attendee")
            catalog.fee_policy(rtokens[0].reveal_text(),regscope,1,0,0)
            buyer=AttendeeAuthority(rs,at,AttendeeProof(),clock=clock);token=ai.issue(new_id(),"reg.attendee.read-self reg.order.read-self").access
            actor=buyer.onboard(token);session=buyer.open_session(token,"website-attendee")
            repo.create_profile(regscope,new_id(),actor,"Synthetic attendee","2027-12-01T00:00:00.000Z","2027-01-01T00:00:00.000Z")
            sales=CatalogSales(rs,buyer,staff_client,clock=clock);orders=Orders(rs,buyer,staff_client,clock=clock)
            assert sales.reserve(session.secret,token,session.client,regscope,hold,tier,1)["status"]=="held"
            assert orders.create_cart(session.secret,token,session.client,regscope,cart)=="created"
            assert orders.add(session.secret,token,session.client,regscope,cart,hold)=="added"

            assert orders.checkout(session.secret,token,session.client,regscope,cart,order)["state"]=="confirmed"
            badge_staff=BadgeStaff(rt,ri,Directory(),grants,clock=clock,profile="test")
            badges=Badges(rs,buyer,badge_staff,staff_client,credential,clock=clock)
            issued=badges.issue(session.secret,token,session.client,regscope,order,hold,1)
            assert issued is not None
        dp=DeskProvider(rr,rt,ri,Directory(),grants,staff_client,credential,None,None,profile="test",clock=clock)
        relay_client=RegDeskClient(server(DeskServer(dp,tls,profile="test")),client_tls,profile="test",api_version="1.2.0")
        gateway=ConsoleProvider(sr,st,si,profile="test",clock=clock,reg_trust=rt,reg_introspector=ri,reg_client=relay_client)
        origin=server(ConsoleServer(gateway,tls,profile="test"))
        # Proof and badge are private, disposable TEST inputs; only references
        # are passed as arguments. No credential is printed by the C++ client.
        staff_file,reg_file,badge_file=root/"staff-proof",root/"reg-proof",root/"badge"
        for path,value in ((staff_file,stokens[0].reveal_text()),(reg_file,rtokens[0].reveal_text()),(badge_file,issued["credential"])):
            path.write_text(value);path.chmod(0o600)
        scan,operation=new_id(),new_id()
        def receipt(expected,scan_id=scan,op=operation):
            args=[str(exe),str(ROOT/"config/staff-role-console-v1.json"),origin,str(cert),org,event,str(staff_file),str(reg_file),str(badge_file),scan_id,op,expected]
            done=subprocess.run(args,check=True,capture_output=True,text=True,timeout=15)
            assert "PASS Actual TLS exact admission receipt" in done.stdout
        def snapshot():
            with LocalStore(StoreConfig(rr,"LFC-Reg-System","test")) as rs:
                return tuple(rs.connection.execute("SELECT * FROM "+table+" ORDER BY 1").fetchall() for table in ("badges","badge_scans","lfc_audit_v1"))
        receipt("drop")
        before=snapshot()
        assert len(before[1])==1 and before[1][0][-1]=="confirmed"
        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as ss:
            assert StaffRepository(ss).transition(scope,1,"closed")=="updated"
        receipt("confirmed")
        assert snapshot()==before
        print("PASS genuinely discarded actual HTTPS reply recovered after convention closure with same scan and operation")
        receipt("unavailable",new_id(),new_id())
        assert snapshot()==before
        print("PASS new closed-event scan held without admission, scan or audit changes")
        with LocalStore(StoreConfig(sr,"LFC-Staff-System","test")) as ss:
            row=ss.connection.execute("SELECT state,resource_id FROM staff_desk_receipts WHERE id=?",(operation,)).fetchone()
            assert row==("responded",scan)
    print("Verified exact Staff/Reg source blobs:",*counts)


if __name__=="__main__":main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
