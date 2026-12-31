"""Exact Staff source read projections, synthetic Windows confirmation transport."""
from pathlib import Path
import json
import subprocess
import sys
from tempfile import TemporaryDirectory
ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE='10d198f0f175a1ee17524de11f745d9742daa649'

def main(staff,foundation,executable):
    assert subprocess.check_output(['git','-C',str(staff),'rev-parse','HEAD^{tree}'],text=True).strip()==STAFF_TREE
    assert not subprocess.check_output(['git','-C',str(staff),'status','--porcelain'],text=True)
    sys.path[:0]=[str(staff/'src'),str(staff/'tests')]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from round4_program_queue_order import ProgramQueueOrder
        from round4_vendor_queue_order import VendorQueueOrder
        p=ProgramQueueOrder();v=VendorQueueOrder()
        try:
            p.setUp();v.setUp()
            app=p.app(1,'pending');p.app(2,'pending',p.other);pb=p.view()
            with p.store.transaction() as db:db.execute('UPDATE panel_applications SET minutes=? WHERE id=?',(90,app))
            pa=p.view();vendor=v.application(1,'approved','allocated');v.application(2,'pending',scope=v.other)
            with v.store.transaction() as db:db.execute('UPDATE vendor_allocations SET fee_minor=? WHERE application_id=?',(2500,vendor))
            vb=v.view()
            with v.store.transaction() as db:db.execute('UPDATE vendor_allocations SET fee_minor=? WHERE application_id=?',(5000,vendor))
            va=v.view();paths=[]
            for i,row in enumerate((pb,pa,vb,va)):
                path=Path(tmp)/f'{i}.json';path.write_text(json.dumps(row));paths.append(str(path))
            subprocess.run([str(executable),str(ROOT/'config/staff-role-console-v1.json'),app,*paths],check=True,timeout=15)
        finally:v.doCleanups();p.doCleanups()

if __name__=='__main__':main(*(Path(x).resolve(strict=True) for x in sys.argv[1:]))
