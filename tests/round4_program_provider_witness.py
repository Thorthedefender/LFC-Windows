"""Render exact current Staff TEST program/vendor projections through the portable Windows workspace."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="10d198f0f175a1ee17524de11f745d9742daa649"

def main(staff,foundation,executable):
    assert subprocess.check_output(["git","-C",str(staff),"rev-parse","HEAD^{tree}"],text=True).strip()==STAFF_TREE
    assert not subprocess.check_output(["git","-C",str(staff),"status","--porcelain"],text=True)
    sys.path[:0]=[str(staff/"src"),str(staff/"tests")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from round4_program_queue_order import ProgramQueueOrder,START
        from round4_vendor_queue_order import VendorQueueOrder
        program=ProgramQueueOrder();vendors=VendorQueueOrder()
        try:
            program.setUp();vendors.setUp()
            program.item(1,"cancelled",START);program.item(2,"published",START)
            first=program.app(20000,"approved");second=program.app(20001,"approved")
            program.app(20002,"pending");program.app(20003,"approved",program.other)
            p=program.view()
            assert [r["id"] for r in p["applications"][1:3]]==[first,second] and not p["truncated"]
            vendors.application(1,"rejected")
            pending=vendors.application(2,"pending")
            allocated=vendors.application(3,"approved","allocated")
            vendors.application(4,"pending",scope=vendors.other)
            v=vendors.view()
            assert [r["id"] for r in v["applications"][:2]]==[pending,allocated] and not v["truncated"]
            paths=[Path(tmp)/"program.json",Path(tmp)/"vendors.json"]
            for path,data in zip(paths,(p,v)):path.write_text(json.dumps(data))
            subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),*(str(p) for p in paths)],check=True,timeout=10)
        finally:
            vendors.doCleanups();program.doCleanups()

if __name__=="__main__":main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
