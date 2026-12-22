"""Actual independently pinned Staff/Reg gateway and compiled C++ encrypted device queue."""
from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile
import json,sys,tempfile,subprocess,ssl,urllib.request,urllib.error
from threading import Thread
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from consume_pin import parse_pin,verify_pin


def run(candidate,staff_package,reg_package):
    pin=json.loads((ROOT/"config/staff-offline-pin.json").read_text())
    assert sha256(staff_package.read_bytes()).hexdigest()==pin["artifact_sha256"]
    with ZipFile(staff_package) as archive:
        assert sha256(archive.read("staff_system/offline/gateway-v1.json")).hexdigest()==pin["contract_sha256"]
        assert archive.read("staff_system/offline/gateway-v1.json")== (ROOT/"config/staff-offline-v1.json").read_bytes()
        reg_pin=json.loads(archive.read("staff_system/offline/reg-offline-pin.json"))
        assert sha256(reg_package.read_bytes()).hexdigest()==reg_pin["artifact_sha256"]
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
        from lfc_foundation.values import new_id,encode_canonical
        from staff_system.domain import EventScope,StaffRepository,DomainError,migrate
        from staff_system.identity import StaffAuthority,seed_test_operator
        from staff_system.identity.directory import ADMIN_ACTIONS
        from staff_system.integration import EventReferenceProvider,ServiceDirectory,ReferenceServer
        from staff_system.offline import RegOfflineClient
        from staff_system.offline.gateway import OfflineGateway
        from staff_system.offline.gateway_server import OfflineGatewayServer
        from reg_system.offline.transport import OfflineProvider,OfflineServer
        from lfc_foundation.offline import SyncUnavailable,OfflineError
        import os
        from staff_system.vendors import Vendors
        from staff_system.finance import StaffFinance
        from reg_system.domain import EventScope as RegScope,RegRepository,migrate as reg_migrate
        from reg_system.integration import StaffEventClient
        from reg_system.catalog import CatalogAdmin,CatalogStaffDirectory,CatalogSales
        from reg_system.identity import AttendeeAuthority
        from reg_system.orders import Orders
        from reg_system.payments import SyntheticRail,Settlement,Checkout
        from reg_system.badges import Badges
        from reg_system.badges.credential import BadgeCredential
        from reg_system.desk import DeskProvider,DeskServer

        class OfflineIntegration(unittest.TestCase):
            def test_actual_reg_offline_consumer(self):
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
                        subjects=[new_id(),new_id()];actors=[new_id(),new_id()]
                        for subject,actor in zip(subjects,actors,strict=True):
                            seed_test_operator(staff,staff_trust,scope,subject,actor,now+1000)
                        authority=StaffAuthority(staff,staff_trust,staff_issuer,clock=lambda:now)
                        reg_actions=("reg.catalog.manage","reg.attendee.lookup","reg.registration.manage","reg.badge.checkin","reg.badge.reprint","reg.finance.read","reg.refund.request","reg.refund.execute","reg.export.private")
                        staff_tokens=[SecretValue(staff_issuer.issue(s," ".join(ADMIN_ACTIONS)).access.encode()) for s in subjects]
                        reg_tokens=[SecretValue(reg_issuer.issue(s," ".join(reg_actions)).access.encode()) for s in subjects]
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

                                offline_key=Ed25519PrivateKey.generate()
                                provider=OfflineProvider(reg_root,reg_trust,reg_issuer,Directory(),grants,staff_client,credential,
                                    SecretValue(offline_key.private_bytes_raw()),profile="test",clock=lambda:now)
                                with OfflineServer(provider,TlsServerPolicy(cert,key),profile="test") as offline_server:
                                    thread=Thread(target=offline_server.serve_forever,daemon=True);thread.start()
                                    try:
                                        client=RegOfflineClient(f"https://127.0.0.1:{offline_server.server_port}",tls,profile="test")
                                        gateway=OfflineGateway(staff_root,staff_trust,staff_issuer,reg_trust,reg_issuer,client,offline_key.public_key().public_bytes_raw(),profile="test",clock=lambda:now)
                                        with OfflineGatewayServer(gateway,TlsServerPolicy(cert,key),profile="test") as server:
                                            gt=Thread(target=server.serve_forever,daemon=True);gt.start()
                                            try:
                                                paths=[]
                                                for i,secret in enumerate((staff_tokens[0],reg_tokens[0],reg_tokens[1],SecretValue(badge["credential"].encode()))):
                                                    f=root/f"proof-{i}";fd=os.open(f,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
                                                    with os.fdopen(fd,"wb") as out:out.write(secret.reveal_bytes())
                                                    paths.append(str(f))
                                                device=new_id();private=root/"device";private.mkdir(mode=0o700)
                                                binary=root/"offline-cpp-test"
                                                sources=[str(ROOT/"src/api"/f) for f in ("json.cpp","transport_common.cpp","curl_transport.cpp")]
                                                sources += [str(ROOT/"src/offline"/f) for f in ("gateway.cpp","queue.cpp","file_storage.cpp","openssl_crypto.cpp")]
                                                subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-I",str(ROOT/"src"),str(ROOT/"tests/offline_test.cpp"),*sources,"-lcurl","-lcrypto","-o",str(binary)],check=True,timeout=90)
                                                subprocess.run([str(binary),f"https://127.0.0.1:{server.server_port}",org,e1,actors[0],str(cert),device,*paths,str(private)],check=True,timeout=30)
                                                with LocalStore(StoreConfig(reg_root,"LFC-Reg-System","test")) as rs:
                                                    self.assertEqual(rs.connection.execute("SELECT count(*) FROM offline_sync_results").fetchone()[0],2)
                                                    self.assertEqual(rs.connection.execute("SELECT count(*) FROM offline_sync_results WHERE status='confirmed'").fetchone()[0],1)
                                            finally:server.shutdown();gt.join(3)
                                    finally:offline_server.shutdown();thread.join(3)
                            finally:ref.shutdown();ref_thread.join(3)
        result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(OfflineIntegration))
        return 0 if result.wasSuccessful() else 1


if __name__=="__main__":raise SystemExit(run(*(Path(p).absolute() for p in sys.argv[1:])))
