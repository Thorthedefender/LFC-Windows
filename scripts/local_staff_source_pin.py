"""Independent reviewed native Staff account host contract pin."""
from pathlib import Path
import json

EXPECTED = {
    'schema_version': 1,
    'profile': 'synthetic-test',
    'foundation_host_commit': 'e43742e063360dc45482af28379d110452851fca',
    'foundation_gateway_source': 'scripts/native_bench/local_staff_gateway.py',
    'foundation_gateway_sha256': '3ab01201f45a3a6da94810a738d04c2abf66c050821496636f0dc71ac48c3466',
    'staff_version': '0.1.0-dev.37',
    'staff_commit': 'b24f32d2ed02b8134d584cc846327905ced3fa1f',
    'staff_sha256': 'c603aeecd4aa15263044a796564a23b0b38d6178b24e0a851d27d2f3f2f8d267',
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
