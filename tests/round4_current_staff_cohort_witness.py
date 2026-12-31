"""One exact Staff source input for the portable Windows HR and program checks.

Existing historical witnesses remain pinned to their original inputs. This
successor check uses disposable TEST stores only. Pass the three portable
executables freshly compiled from this Windows source; no native app, network
deployment, CI dispatch, signing or actual provider command is performed.
Program/vendor authority is the existing fixture interface; this is not a
production authorization, HTTPS or actual Windows execution witness.
"""
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
STAFF_COMMIT = "91fc81a74c587f8726c7320c909e89c9ad6a1834"
STAFF_TREE = "43ebd31b4a672c40e414101e8d350352d2ef5ab2"

def main(staff, foundation, executables):
    tree = subprocess.check_output(
        ["git", "-C", str(staff), "rev-parse", "HEAD^{tree}"], text=True
    ).strip()
    if tree != STAFF_TREE or subprocess.check_output(
        ["git", "-C", str(staff), "status", "--porcelain"], text=True
    ):
        raise RuntimeError("Exact clean Staff successor source required")
    contract = ROOT / "config/staff-role-console-v1.json"
    hr = executables / "round4_hr_review_queue"
    directory = executables / "round4_program_directory"
    confirmation = executables / "round4_program_confirmation"
    # The current personnel witness covers both complete and limited rosters.
    subprocess.run([sys.executable, "-B", str(ROOT / "tests/round4_personnel_provider_witness.py"),
                    str(staff), str(foundation), str(hr)], check=True, timeout=30)
    sys.path[:0] = [str(staff / "src"), str(staff / "tests")]
    from staff_system.bootstrap import verified_foundation
    with verified_foundation(foundation), TemporaryDirectory() as tmp:
        from round4_program_queue_order import ProgramQueueOrder, START
        from round4_vendor_queue_order import VendorQueueOrder
        from round4_volunteer_review_queue import VolunteerReviewQueue
        from staff_system.console.views import program_admin
        import sqlite3
        roster, program, vendors = VolunteerReviewQueue(), ProgramQueueOrder(), VendorQueueOrder()
        try:
            roster.setUp(); program.setUp(); vendors.setUp()
            roster.request(1, member=0)
            late = roster.request(2, hour=12)
            early = roster.request(3, hour=8)
            roster.request(4, member=3, scope=roster.other)
            hr_view = roster.read()
            assert [r["request_id"] for r in hr_view["pending"]] == [early, late]

            old_item = program.item(1, "cancelled", START)
            live_item = program.item(2, "published", START)
            first = program.app(20000, "approved")
            second = program.app(20001, "approved")
            panel = program.app(20002, "pending")
            program.app(20003, "approved", program.other)
            before = program.view()
            assert [r["id"] for r in before["applications"][1:3]] == [first, second]

            vendors.application(1, "rejected")
            pending = vendors.application(2, "pending")
            allocated = vendors.application(3, "approved", "allocated")
            vendors.application(4, "pending", scope=vendors.other)
            vendor_before = vendors.view()
            assert [r["id"] for r in vendor_before["applications"][:2]] == [pending, allocated]

            def emit(name, value):
                path = Path(tmp) / (name + ".json")
                path.write_text(json.dumps(value), encoding="utf-8")
                return str(path)

            subprocess.run([str(hr), str(contract), emit("roster", hr_view)], check=True, timeout=10)
            p0 = emit("program-before", before)
            v0 = emit("vendor-before", vendor_before)
            subprocess.run([str(directory), str(contract), p0, v0], check=True, timeout=10)

            # Deliberate interleaving from a second disposable SQLite connection.
            # A panel-duration edit cannot appear in the middle of one owning
            # review. After the read completes the actual new view must be
            # rejected by the freshly confirming Windows workspace.
            attempts = []
            with sqlite3.connect(program.store.path, timeout=0, isolation_level=None) as writer:
                def change():
                    writer.execute("BEGIN IMMEDIATE")
                    try:
                        writer.execute("UPDATE panel_applications SET minutes=90 WHERE id=?", (panel,))
                        writer.commit()
                    except BaseException:
                        writer.rollback()
                        raise
                def interleave(sql):
                    if "FROM panel_applications a" not in sql or attempts:
                        return
                    try:
                        change()
                    except sqlite3.OperationalError as exc:
                        if "locked" not in str(exc):
                            raise
                        attempts.append("blocked")
                    else:
                        attempts.append("committed")
                program.store.connection.set_trace_callback(interleave)
                try:
                    actual = program_admin(program.authority, "fixture", program.scope)
                finally:
                    program.store.connection.set_trace_callback(None)
                assert attempts == ["blocked"] and actual == before
                change()
            after = program.view()
            assert next(r for r in after["applications"] if r["id"] == panel)["minutes"] == 90
            assert {r["id"] for r in after["items"]} == {old_item, live_item}
            # Existing fixture takes the first vendor row as the chosen target;
            # use fresh scoped actual views of the allocated vendor only by
            # choosing the setup with no pending/rejected rows.
            review_vendors = VendorQueueOrder()
            try:
                review_vendors.setUp()
                target = review_vendors.application(1, "approved", "allocated")
                with review_vendors.store.transaction() as db:
                    db.execute("UPDATE vendor_allocations SET fee_minor=2500 WHERE application_id=?", (target,))
                vb = review_vendors.view()
                with review_vendors.store.transaction() as db:
                    db.execute("UPDATE vendor_allocations SET fee_minor=5000 WHERE application_id=?", (target,))
                va = review_vendors.view()
                subprocess.run([str(confirmation), str(contract), panel, p0,
                                emit("program-after", after), emit("vendor-review-before", vb),
                                emit("vendor-review-after", va)], check=True, timeout=10)
            finally:
                review_vendors.doCleanups()
            print("PASS current Staff owning program observation remains coherent during concurrent edit")
        finally:
            vendors.doCleanups(); program.doCleanups(); roster.doCleanups()
    print(json.dumps({"staff_commit": STAFF_COMMIT, "staff_tree": tree,
                      "portable_executable_sha256": {p.name: sha256(p.read_bytes()).hexdigest()
                      for p in (hr, directory, confirmation)}, "cases": 7,
                      "actual_windows_app": False, "actual_host": False}, sort_keys=True))

if __name__ == "__main__":
    main(*(Path(p).resolve(strict=True) for p in sys.argv[1:]))
