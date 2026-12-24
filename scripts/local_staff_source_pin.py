"""Independent reviewed native Staff account host contract pin."""
from pathlib import Path
import json

EXPECTED = {
    'schema_version': 1,
    'profile': 'synthetic-test',
    'foundation_host_commit': 'a270df3fe08ad6b8f7ec16d2b25fd8d75a31d249',
    'foundation_gateway_source': 'scripts/native_bench/local_staff_gateway.py',
    'foundation_gateway_sha256': '3ab01201f45a3a6da94810a738d04c2abf66c050821496636f0dc71ac48c3466',
    'staff_version': '0.1.0-dev.36',
    'staff_commit': 'daa0ac88bceeb80f63a0defde0839952d3f9e475',
    'staff_sha256': 'ceddd640162f17752171c68ce95f3a22144e5e0de970d3ea9ebc67448a005b30',
    'credential_contract_sha256': '22b9d0c1611a070c1aaaaaeddf06959dce7b155355ac72caeea8f46287a6b2ad',
    'client': 'windows-staff',
    'prefix': '/connection/v1/windows-staff/local-account/',
    'max_fixture_seconds': 900,
    'persistent_bearer': False,
    'production_authorized': False,
}


def verify_local_staff_pin(root):
    if json.loads((Path(root)/"config/local-staff-account-pin.json").read_text())!=EXPECTED:
        raise ValueError("Exact reviewed native Staff account gateway contract required")
