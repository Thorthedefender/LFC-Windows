"""Exact unsigned successor dependency review; historical signed admission pins stay unchanged."""
from hashlib import sha256
import json
from pathlib import Path
import sys
from zipfile import ZipFile
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from consume_pin import parse_pin,verify_pin
from update_source_pin import verify_update_sources
from bench_source_pin import verify_bench_sources
from local_staff_source_pin import verify_local_staff_pin
from local_staff_recovery_pin import verify_local_staff_recovery_pin

def digest(raw):return sha256(raw).hexdigest()

def verify(legacy,foundation,staff,reg,website):
    config=ROOT/"config"
    desktop=parse_pin((config/"foundation-pin.json").read_bytes(),"LFC-Windows")
    assert desktop["version"]=="0.1.0-dev.18"
    verify_pin(legacy,desktop)
    core=foundation/"lfc-foundation-0.1.0-dev.67.pyz"
    shared=foundation/"lfc-foundation-0.1.0-dev.67-shared.zip"
    for p,want in (
      (core,"967a9e3f124624b5443c53bf340d78466d84ddbe54ef5f1ab305d8401a449182"),
      (shared,"3c66093bbc6309ba718c45244a0329d6dedfd8f950f4e986644c0e727864b0bf"),
      (staff,"0e4cfb314d310ad5e6e52b0e04557eda8ccbe1b15f429c9d4304c8c968d3f46d"),
      (reg,"d0095ec4c7f4df51ca08b091d5d7ef7d62978a9d4a54127f5c5da9557a105137"),
      (website,"10f51910ffdd23e88b61317bc8de37735267268269072a32d3766ccb2d9b6ad9")):
        assert p.is_file() and not p.is_symlink() and digest(p.read_bytes())==want
    verify_update_sources(ROOT);verify_bench_sources(ROOT);verify_local_staff_pin(ROOT);verify_local_staff_recovery_pin(ROOT)
    gateway=json.loads((config/"account-gateway-pin.json").read_bytes())
    role=json.loads((config/"staff-role-console-pin.json").read_bytes())
    assert all(gateway["staff"][key]==role[key] for key in ("version","source_commit","artifact_sha256"))
    with ZipFile(core) as z:
        for name,expected in gateway["source_sha256"].items():assert digest(z.read(name[4:]))==expected
    with ZipFile(shared) as z,ZipFile(legacy/desktop["artifacts"][1]["name"]) as old:
        assert z.read("native/windows/presentation.hpp")==old.read("native/windows/presentation.hpp")
        assert json.loads(z.read("registry/consumer-compatibility.json"))["provider_version"]=="0.1.0-dev.67"
        for name in ("local-staff-account-pin.json","local-staff-recovery-pin.json"):
            p=json.loads((config/name).read_bytes());assert digest(z.read(p["foundation_gateway_source"]))==p["foundation_gateway_sha256"]
    with ZipFile(staff) as st,ZipFile(reg) as rg,ZipFile(website) as web:
        current=st.read("staff_system/console/console-v1.json")
        assert current==(config/"staff-role-console-v1.json").read_bytes() and digest(current)==role["contract_sha256"]
        owning=json.loads(current)
        for base in ("staff-console","staff-department-console","staff-hr-console"):
            raw=(config/(base+"-v1.json")).read_bytes()
            assert digest(raw)==json.loads((config/(base+"-pin.json")).read_bytes())["contract_sha256"]
            subset=json.loads(raw)
            assert owning["version"]=="1.6.0" and subset["version"]=={"staff-console":"1.1.0","staff-department-console":"1.5.0","staff-hr-console":"1.4.0"}[base]
            assert all(owning.get(k)==v for k,v in subset.items() if k not in ("commands","version"))
            assert all(owning["commands"].get(k)==v for k,v in subset["commands"].items())
        assert st.read("staff_system/offline/gateway-v1.json")== (config/"staff-offline-v1.json").read_bytes()
        assert digest(st.read("staff_system/identity/local-credentials-v1.json"))==json.loads((config/"local-staff-account-pin.json").read_bytes())["credential_contract_sha256"]
        assert digest(st.read("staff_system/identity/local-recovery-v1.json"))==json.loads((config/"local-staff-recovery-pin.json").read_bytes())["contract_sha256"]
        reference=st.read("staff_system/integration/event-reference-v1.json")
        assert reference==rg.read("reg_system/integration/event-reference-v1.json")
        assert rg.read("reg_system/identity/local-credentials-v1.json")==web.read("website/integration/reg-local-credentials-v1.json")
    print("Exact Foundation67 connector source, legacy desktop presentation, Staff40 console/offline/account contracts, Reg36 and Website42 runtime artifacts verified.")

if __name__=="__main__":
    verify(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
