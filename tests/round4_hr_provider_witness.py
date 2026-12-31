"""Read an exact Staff synthetic roster and exercise the compiled native HR view."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT=Path(__file__).resolve().parents[1]
STAFF_TREE="da63edb75da22dac8b0083fe6afae96cfd5340b3"

def main(staff,foundation,executable):
    assert subprocess.check_output(["git","-C",str(staff),"rev-parse","HEAD^{tree}"],text=True).strip()==STAFF_TREE
    assert not subprocess.check_output(["git","-C",str(staff),"status","--porcelain"],text=True)
    sys.path[:0]=[str(staff/"src"),str(staff/"tests")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation),TemporaryDirectory() as tmp:
        from round4_volunteer_review_queue import VolunteerReviewQueue
        f=VolunteerReviewQueue()
        try:
            f.setUp()
            f.request(1,member=0)
            late=f.request(2,hour=12)
            early=f.request(3,hour=8)
            other=f.request(4,member=3,scope=f.other)
            result=f.read()
            assert [r["request_id"] for r in result["pending"]]==[early,late]
            assert other not in [r["request_id"] for r in result["pending"]]
            output=Path(tmp)/"roster.json"
            output.write_text(json.dumps(result))
            subprocess.run([str(executable),str(ROOT/"config/staff-role-console-v1.json"),str(output)],check=True,timeout=10)
        finally:
            f.doCleanups()

if __name__=="__main__":
    main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
