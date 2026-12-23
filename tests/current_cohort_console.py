"""Actual current R14 Staff22/Reg20 TLS native C++ compatibility test.
The historical Reg16 pin/default test remains unchanged. Explicit exact current
artifact and shared legacy desk contract are validated before this local fixture.
"""
from pathlib import Path
from zipfile import ZipFile
from hashlib import sha256
import sys
from console_api import run
STAFF22="af23e8cd5dd9e45fb7daffb503c86e2bd55618427701b3b048e8988e3fe71abb"
REG20="6de9cac8d8c28f7bb42d3f1a2ea5f48f19fe0ddda49ebf0af91d0c1ad99ed08b"
def check_current(staff,reg,reg_pin):
    assert sha256(staff.read_bytes()).hexdigest()==STAFF22
    assert sha256(reg.read_bytes()).hexdigest()==REG20
    with ZipFile(reg) as archive:
        assert sha256(archive.read("reg_system/desk/desk-v1.json")).hexdigest()==reg_pin["contract_sha256"]
if __name__=="__main__":run(*(Path(p) for p in sys.argv[1:]),reg_check=check_current)
