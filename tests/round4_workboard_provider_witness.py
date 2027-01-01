"""Actual current Staff fixture dashboard -> portable Windows workboard.
No actual device, authorization proof, network, or provider mutation from client.
Historical witnesses retain their original pins.
"""
from hashlib import sha1
from pathlib import Path
import json,subprocess,sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="dcab55190d6c7e561bb97ebafcccb03666cdd82c"

def verify_source(root,tree):
    if subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD^{tree}"],text=True).strip()!=tree:
        raise ValueError("Exact reviewed source tree required")
    if subprocess.check_output(["git","-C",str(root),"status","--porcelain"],text=True):
        raise ValueError("Clean reviewed source required")
    raw=subprocess.check_output(["git","-C",str(root),"ls-tree","-rz","HEAD","src"])
    expected=set()
    for entry in filter(None,raw.split(b"\0")):
        meta,name=entry.split(b"\t",1);mode,kind,digest=meta.decode().split()
        name=name.decode();path=root/name
        if mode!="100644" or kind!="blob" or path.is_symlink() or not path.is_file():
            raise ValueError("Unexpected source entry")
        data=path.read_bytes()
        if sha1(b"blob "+str(len(data)).encode()+b"\0"+data).hexdigest()!=digest:
            raise ValueError("Source blob differs")
        expected.add(name)
    actual={str(p.relative_to(root)) for p in (root/"src").rglob("*") if not p.is_dir() or p.is_symlink()}
    if not expected or expected!=actual:raise ValueError("Source inventory differs")
    return len(expected)

def main(staff,foundation,executable):
    count=verify_source(staff,STAFF_TREE)
    sys.path[:0]=[str(staff/"src"),str(staff/"tests")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from round4_workboard_priority import WorkboardPriority
        from lfc_foundation.values import new_id
        f=WorkboardPriority()
        try:
            f.setUp()
            f.manager=True
            original=f.dashboard.authority.decision
            from types import SimpleNamespace
            f.dashboard.authority.decision=lambda p,s,action,*args: SimpleNamespace(allowed=action=="staff.inventory.manage") if action=="staff.inventory.manage" else original(p,s,action,*args)
            t1=f.task(1,"assigned");t2=f.task(2,"assigned")
            f.task(3,"assigned",scope=f.other)
            notice_ids=[new_id(),new_id()]
            stock_ids=[new_id(),new_id()]
            scope=f.scope
            with f.store.transaction() as db:
                db.execute("UPDATE logistics_tasks SET title='Radio duty' WHERE id IN (?,?)",(t1,t2))
                for n in notice_ids:
                    db.execute("INSERT INTO logistics_announcements VALUES(?,?,?,?,?,?,?,?)",(n,scope.org_id,scope.edition_id,"Radio notice","Internal fixture",f.actor,"published",1000))
                for n in stock_ids:
                    db.execute("INSERT INTO logistics_items VALUES(?,?,?,?,?,?)",(n,scope.org_id,scope.edition_id,f.depts[scope.edition_id],"Radio",2))
            before=f.view()
            assert [r["id"] for r in before["tasks"]]==[t1,t2]
            assert {r["id"] for r in before["announcements"]}==set(notice_ids)
            assert {r["id"] for r in before["inventory"]}==set(stock_ids)
            with f.store.transaction() as db:
                db.execute("UPDATE logistics_tasks SET state='in-progress',revision=1 WHERE id=?",(t2,))
            after=f.view()
            for i in range(100,201):f.task(i,"completed")
            limited=f.view()
            assert limited["truncated"] and len(limited["tasks"])==100
            paths=[]
            for label,value in (("before",before),("after",after),("limited",limited)):
                p=Path(tmp)/f"{label}.json";p.write_text(json.dumps(value));paths.append(str(p))
            subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),scope.org_id,scope.edition_id,*paths],check=True,timeout=10)
        finally:f.doCleanups()
    print("Verified exact Staff source blobs:",count)

if __name__=="__main__":
    main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
