"""Current Staff owning roster to portable native Windows review display."""
from pathlib import Path
import json
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="43ebd31b4a672c40e414101e8d350352d2ef5ab2"

def main(staff,foundation,executable):
    assert subprocess.check_output(["git","-C",str(staff),"rev-parse","HEAD^{tree}"],text=True).strip()==STAFF_TREE
    assert not subprocess.check_output(["git","-C",str(staff),"status","--porcelain"],text=True)
    sys.path[:0]=[str(staff/"src"),str(staff/"tests")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from round4_volunteer_review_queue import VolunteerReviewQueue
        for overflow in (False,True):
            f=VolunteerReviewQueue()
            try:
                f.setUp()
                for n in range(101 if overflow else 2):
                    f.add_personnel(n,"offboarded",f"A Former {n:03}")
                f.add_personnel(200,"pending","A Pending")
                selected=f.add_personnel(201,"active","Z Active")
                excluded=f.add_personnel(202,"active","A Other event",f.other)
                f.request(1,hour=8)
                result=f.read()
                assert result["limited"] is overflow
                ids=[row["membership_id"] for row in result["personnel"]]
                assert selected in ids and excluded not in ids
                assert [row["state"] for row in result["personnel"][:4]]==["active"]*4
                output=Path(tmp)/"roster.json"
                output.write_text(json.dumps(result))
                subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),str(output),"personnel"],check=True,timeout=10)
            finally:
                f.doCleanups()

if __name__=="__main__":
    main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
