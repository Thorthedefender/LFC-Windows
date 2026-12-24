"""Exact optional native Staff recovery relay pin."""
import json
EXPECTED = {'schema_version': 1, 'profile': 'synthetic-test', 'foundation_host_commit': 'e74d57941ab118f4a608d5bd2ed091ebfa7d02fc', 'foundation_gateway_source': 'scripts/native_bench/local_staff_recovery_gateway.py', 'foundation_gateway_sha256': '1c982799272167b86bf2044d1efb9c0646c888b83a091423a878e0d37478b5a7', 'staff_version': '0.1.0-dev.38', 'staff_sha256': '6d81f43d742adba5e2be0f1b81be92aefc3da5a3e93061abc143dfb9dbd8f098', 'contract_sha256': '973af2af24e53a80f518fb2d9186def4fde897fe1670a1acc8f2c9cd8bc472f0', 'client': 'windows-staff', 'prefix': '/connection/v1/windows-staff/local-recovery/', 'mfa_reset': False, 'production_authorized': False}

def verify_local_staff_recovery_pin(root):
    if json.loads((root/"config/local-staff-recovery-pin.json").read_text())!=EXPECTED:
        raise ValueError("Exact reviewed Staff recovery contract required")
