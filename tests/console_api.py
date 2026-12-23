"""Actual compiled C++ Staff console across separately pinned Staff/Reg TLS."""
from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile
import json,sys,tempfile,subprocess,os,unittest
from threading import Thread
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from consume_pin import parse_pin,verify_pin
from qr_decode import decode_pgm


def run(candidate,staff_package,reg_package,*,reg_check=None):
    pin=json.loads((ROOT/"config/staff-console-pin.json").read_text())
    assert sha256(staff_package.read_bytes()).hexdigest()==pin["artifact_sha256"]
    with ZipFile(staff_package) as archive:
        raw=archive.read("staff_system/console/console-v1.json")
        assert sha256(raw).hexdigest()==pin["contract_sha256"] and raw==(ROOT/"config/staff-console-v1.json").read_bytes()
        reg_pin=json.loads(archive.read("staff_system/integration/reg-privacy-pin.json"))
        if reg_check is None:assert sha256(reg_package.read_bytes()).hexdigest()==reg_pin["artifact_sha256"]
        else:reg_check(staff_package,reg_package,reg_pin)
    foundation=parse_pin((ROOT/"config/foundation-pin.json").read_bytes(),"LFC-Windows")
    artifacts=verify_pin(candidate.absolute(),foundation)
    with tempfile.TemporaryDirectory() as artifact_root:
        path=Path(artifact_root)/"foundation.pyz";path.write_bytes(artifacts[foundation["artifacts"][0]["name"]])
        sys.path.insert(0,str(path));sys.path.insert(0,str(staff_package));sys.path.insert(0,str(reg_package))
        from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
        from lfc_foundation.config import Config
        from lfc_foundation.data import LocalStore,StoreConfig
        from lfc_foundation.identity import TrustPolicy,SyntheticAuthority,SubjectBinding
        from lfc_foundation.permissions import Grant
        from lfc_foundation.security import SecretValue,TlsClientPolicy,TlsServerPolicy
        from lfc_foundation.values import new_id
        from staff_system.domain import EventScope,StaffRepository,DomainError,migrate
        from staff_system.identity import StaffAuthority,seed_test_operator,Invitations
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.integration import EventReferenceProvider,ServiceDirectory,ReferenceServer
        from staff_system.integration.desk_client import RegDeskClient
        from staff_system.console import ConsoleProvider,ConsoleServer
        from staff_system.logistics.provider import LogisticsProvider
        from staff_system.logistics.server import LogisticsServer
        from reg_system.domain import EventScope as RegScope,RegRepository,migrate as reg_migrate
        from reg_system.integration import StaffEventClient
        from reg_system.catalog import CatalogAdmin,CatalogStaffDirectory,CatalogSales
        from reg_system.identity import AttendeeAuthority
        from reg_system.orders import Orders
        from reg_system.payments import SyntheticRail,Settlement,Checkout
        from reg_system.badges import Badges
        from reg_system.badges.credential import BadgeCredential
        from reg_system.desk import DeskProvider,DeskServer
        from reg_system.portal.domain import Portal

        class NativeConsoleIntegration(unittest.TestCase):
            def test_native_compiled_console(self):
                with tempfile.TemporaryDirectory() as d:
                    root=Path(d);staff_root=root/"staff";reg_root=root/"reg";now=1800000000
                    org,con,venue,e1,e2,service_subject,service_actor=[new_id() for _ in range(7)]
                    scope=EventScope(org,e1);regscope=RegScope(org,e1)
                    staff_trust=TrustPolicy("https://staff.synthetic.invalid","lfc-staff-api","staff",staff_acr="urn:lfc:test:mfa")
                    reg_trust=TrustPolicy(staff_trust.issuer,"lfc-reg-api","staff",staff_acr=staff_trust.staff_acr)
                    staff_issuer=SyntheticAuthority(Config(profile="test"),staff_trust,clock=lambda:now)
                    reg_issuer=SyntheticAuthority(Config(profile="test"),reg_trust,clock=lambda:now)
                    service_trust=TrustPolicy("https://service.synthetic.invalid","lfc-staff-api","service")
                    service_issuer=SyntheticAuthority(Config(profile="test"),service_trust,clock=lambda:now)
                    cert,key=root/"ca.pem",root/"key.pem"
                    subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-sha256","-nodes","-keyout",str(key),"-out",str(cert),"-days","1","-subj","/CN=synthetic-desk","-addext","subjectAltName=IP:127.0.0.1","-addext","basicConstraints=critical,CA:TRUE"],check=True,capture_output=True,timeout=20)
                    tls=TlsClientPolicy(ca_file=cert)
                    with LocalStore(StoreConfig(staff_root,"LFC-Staff-System","test")) as staff:
                        migrate(staff);r=StaffRepository(staff);r.create_organization(org,"Synthetic org")
                        r.create_convention(org,con,"Synthetic convention");r.create_venue(org,venue,"Synthetic venue")
                        for event in (e1,e2):
                            r.create_edition(EventScope(org,event),con,venue,"Synthetic event","2027-01-15T00:00:00.000Z","2027-01-16T00:00:00.000Z")
                            r.transition(EventScope(org,event),0,"published")
                        department=new_id();r.create_department(scope,department,"Synthetic department")
                        subjects=[new_id(),new_id()];actors=[new_id(),new_id()]
                        members=[seed_test_operator(staff,staff_trust,scope,subject,actor,now+1000) for subject,actor in zip(subjects,actors,strict=True)]
                        authority=StaffAuthority(staff,staff_trust,staff_issuer,clock=lambda:now)
                        reg_actions=("reg.catalog.manage","reg.attendee.lookup","reg.registration.manage","reg.badge.checkin","reg.badge.reprint","reg.finance.read","reg.refund.request","reg.refund.execute","reg.export.private")
                        staff_tokens=[SecretValue(staff_issuer.issue(s," ".join(ADMIN_ACTIONS)).access.encode()) for s in subjects]
                        reg_tokens=[SecretValue(reg_issuer.issue(s," ".join(reg_actions)).access.encode()) for s in subjects]
                        invites=Invitations(authority);safety_subject=new_id()
                        req=invites.request(staff_tokens[0].reveal_text(),scope,safety_subject,"safety-handler",now+400)
                        self.assertEqual(invites.approve(staff_tokens[1].reveal_text(),scope,req),"approved")
                        gift=invites.issue(staff_tokens[0].reveal_text(),scope,req)
                        safety_token=staff_issuer.issue(safety_subject,"staff.incident.read staff.incident.manage").access
                        self.assertEqual(invites.accept(gift.secret,safety_token),"accepted")
                        mapping=dict(zip(subjects,actors,strict=True))
                        class Directory:
                            def resolve(self,issuer,subject):return SubjectBinding(mapping[subject],"staff",True) if issuer==reg_trust.issuer and subject in mapping else None
                        grants=tuple(Grant(a,"staff",org,e1,action,"allow",now+1000) for a in actors for action in reg_actions)
                        reference=EventReferenceProvider(staff_root,service_trust,service_issuer,ServiceDirectory(service_trust.issuer,service_subject,service_actor),(Grant(service_actor,"service",org,e1,"staff.event.reference","allow",now+500),),profile="test",clock=lambda:now)
                        service_token=SecretValue(service_issuer.issue(service_subject,"staff.event.reference").access.encode())
                        with ReferenceServer(reference,TlsServerPolicy(cert,key),profile="test") as ref:
                            ref_thread=Thread(target=ref.serve_forever,daemon=True);ref_thread.start()
                            try:
                                staff_client=StaffEventClient(f"https://127.0.0.1:{ref.server_port}",lambda:service_token,tls,profile="test")
                                buyer_trust=TrustPolicy("https://attendee.synthetic.invalid","lfc-reg-api","attendee")
                                buyer_issuer=SyntheticAuthority(Config(profile="test"),buyer_trust,clock=lambda:now)
                                class BuyerProof:
                                    def inspect(self,token):
                                        claims=buyer_issuer.inspect(token);claims["lfc_account_verified"]=True;return claims
                                sign=Ed25519PrivateKey.generate()
                                rail=SyntheticRail(root/"rail",SecretValue(sign.private_bytes_raw()),profile="test")
                                badge_key=Ed25519PrivateKey.generate()
                                credential=BadgeCredential(SecretValue(badge_key.private_bytes_raw()),badge_key.public_key().public_bytes_raw(),profile="test")
                                with LocalStore(StoreConfig(reg_root,"LFC-Reg-System","test")) as rs:
                                    reg_migrate(rs);reg_repo=RegRepository(rs)
                                    reg_repo.refresh_event(regscope,staff_client,"2027-01-15T00:00:00.000Z")
                                    catalog=CatalogAdmin(rs,reg_trust,reg_issuer,CatalogStaffDirectory(reg_trust.issuer,subjects[0],actors[0]),(Grant(actors[0],"staff",org,e1,"reg.catalog.manage","allow",now+1000),),clock=lambda:now)
                                    pool,tier=new_id(),new_id()
                                    catalog.pool(reg_tokens[0].reveal_text(),regscope,pool,"Synthetic pool",2)
                                    catalog.tier(reg_tokens[0].reveal_text(),regscope,tier,pool,"Synthetic tier",1000,"2027-01-01T00:00:00.000Z","2027-02-01T00:00:00.000Z","verified-attendee")
                                    catalog.fee_policy(reg_tokens[0].reveal_text(),regscope,1,0,0)
                                    buyer=AttendeeAuthority(rs,buyer_trust,BuyerProof(),clock=lambda:now)
                                    token=buyer_issuer.issue(new_id(),"reg.attendee.read-self reg.order.read-self").access
                                    buyer_actor=buyer.onboard(token);session=buyer.open_session(token,"website-attendee")
                                    attendee=new_id();reg_repo.create_profile(regscope,attendee,buyer_actor,"Synthetic attendee","2027-12-01T00:00:00.000Z","2027-01-01T00:00:00.000Z")
                                    sales=CatalogSales(rs,buyer,staff_client,clock=lambda:now)
                                    hold,cart,order,payment=[new_id() for _ in range(4)]
                                    self.assertEqual(sales.reserve(session.secret,token,session.client,regscope,hold,tier,1)["status"],"held")
                                    orders=Orders(rs,buyer,staff_client,clock=lambda:now)
                                    orders.create_cart(session.secret,token,session.client,regscope,cart);orders.add(session.secret,token,session.client,regscope,cart,hold)
                                    self.assertEqual(orders.checkout(session.secret,token,session.client,regscope,cart,order)["state"],"pending")
                                    checkout=Checkout(rs,buyer,Settlement(rs,sign.public_key().public_bytes_raw(),profile="test"),rail,staff_client,clock=lambda:now)
                                    self.assertEqual(checkout.pay(session.secret,token,session.client,regscope,order,payment)["state"],"captured")
                                    badge=Badges(rs,buyer,None,staff_client,credential,clock=lambda:now).issue(session.secret,token,session.client,regscope,order,hold,1)
                                    privacy_request=new_id()
                                    self.assertEqual(Portal(buyer,clock=lambda:now).privacy(session.secret,token,session.client,regscope,attendee,privacy_request,"delete-review")["status"],"pending")


                                provider=DeskProvider(reg_root,reg_trust,reg_issuer,Directory(),grants,staff_client,credential,rail,sign.public_key().public_bytes_raw(),profile="test",clock=lambda:now)
                                with DeskServer(provider,TlsServerPolicy(cert,key),profile="test") as desk_server:
                                    thread=Thread(target=desk_server.serve_forever,daemon=True);thread.start()
                                    try:
                                        rd=RegDeskClient(f"https://127.0.0.1:{desk_server.server_port}",tls,profile="test",api_version="1.2.0")
                                        console=ConsoleProvider(staff_root,staff_trust,staff_issuer,profile="test",clock=lambda:now,reg_trust=reg_trust,reg_introspector=reg_issuer,reg_client=rd,incident_keys={(org,e1):SecretValue(os.urandom(32))})
                                        logistics=LogisticsProvider(staff_root,staff_trust,staff_issuer,profile="test",clock=lambda:now)
                                        with ConsoleServer(console,TlsServerPolicy(cert,key),profile="test") as server, LogisticsServer(logistics,TlsServerPolicy(cert,key),profile="test") as ls:
                                            st=Thread(target=server.serve_forever,daemon=True);st.start()
                                            lt=Thread(target=ls.serve_forever,daemon=True);lt.start()
                                            try:
                                                token_files=[]
                                                for i,secret in enumerate((staff_tokens[0],reg_tokens[0],reg_tokens[1],SecretValue(badge["credential"].encode()),staff_tokens[1],SecretValue(safety_token.encode()))):
                                                    file=root/("synthetic-proof-"+str(i));fd=os.open(file,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
                                                    with os.fdopen(fd,"wb") as f:f.write(secret.reveal_bytes())
                                                    token_files.append(str(file))
                                                (root/"desk-state").mkdir(mode=0o700)
                                                binary=root/"native-console-test"
                                                sources=[str(ROOT/"src/api"/f) for f in ("json.cpp","transport_common.cpp","curl_transport.cpp","session.cpp","console.cpp","operations.cpp","desk.cpp","desk_workspace.cpp","program.cpp","program_workspace.cpp","workboard_workspace.cpp","shift_workspace.cpp","hr_workspace.cpp","hr_identity_workspace.cpp","attendance_workspace.cpp","department_workspace.cpp","role_workspace.cpp","finance.cpp","safety.cpp","workspace_actions.cpp")]
                                                subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-I",str(ROOT/"src"),str(ROOT/"tests/console_test.cpp"),*sources,str(ROOT/"src/hardware/badge.cpp"),str(ROOT/"third_party/nayuki/qrcodegen.cpp"),str(ROOT/"src/offline/file_storage.cpp"),str(ROOT/"src/offline/openssl_crypto.cpp"),"-lcurl","-lcrypto","-o",str(binary)],check=True,timeout=90)
                                                subprocess.run([str(binary),f"https://127.0.0.1:{server.server_port}",org,e1,str(cert),str(ROOT/"config/staff-console-v1.json"),*token_files[:3],attendee,f"https://127.0.0.1:{ls.server_port}",department,members[0],e2,token_files[3],str(root/"synthetic-qr.pgm"),str(root/"synthetic-qr.token"),token_files[4],payment,token_files[5],str(root/"desk-state")],check=True,timeout=30)
                                                self.assertEqual(decode_pgm(root/"synthetic-qr.pgm"),(root/"synthetic-qr.token").read_bytes())
                                            finally:server.shutdown();st.join(3);ls.shutdown();lt.join(3)
                                    finally:desk_server.shutdown();thread.join(3)
                            finally:ref.shutdown();ref_thread.join(3)
        result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(NativeConsoleIntegration))
        return 0 if result.wasSuccessful() else 1


if __name__=="__main__":raise SystemExit(run(Path(sys.argv[1]).absolute(),Path(sys.argv[2]).absolute(),Path(sys.argv[3]).absolute()))
