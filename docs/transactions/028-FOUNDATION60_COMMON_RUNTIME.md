# 028 — ordinary staff exact Foundation60 account cohort
Windows dev.28 keeps the previous staff-only HR/attendance interface and exact reviewed console 1.4, while updating the independent current account gateway pins to Foundation60, Staff29, Reg25 and Website26. Historical Foundation18 portable presentation and native bench/update pins remain unchanged. No Master device, promotion, wake, or attendee route is added. Development validation only; physical Windows acceptance, official signing and production deployment remain separate.

Current local validation commands (Foundation60 candidate is separate from the historically pinned Foundation18 native presentation bundle):

```sh
python tests/hr_console_api.py FOUNDATION60_CANDIDATE STAFF29.pyz
python tests/attendance_console_api.py FOUNDATION60_CANDIDATE STAFF29.pyz
python scripts/check_account_gateway.py --foundation FOUNDATION60_SOURCE --staff STAFF29.pyz --reg REG25.pyz --website WEBSITE26.pyz --foundation-candidate FOUNDATION60_CANDIDATE
```

Native build commands remain those in the README, with Foundation18 and the previously pinned static Schannel toolchain.

Local verification passed: current actual staff-only HR and attendance owning TLS, full independent current account-gateway pairing, desk/finance/offline replay and logout, HR attendance/invitation/offboard scope and stale denial, and the shared-event Website and onsite tiles fixtures. Portable C++ smoke produced byte-identical builds, staff-only diagnostic output, and tamper denial.

- Portable dev.28 SHA-256: `92c187838fa3914c288475865bfebc733b23a701213d23b087f671f4cb0e8b5f`.
- Native unsigned x64 PE32+ dev.28 SHA-256: `b0132f045f5d58dfff9b6ca8941be2928922a061f7999fcddf7bf5dd84191a7a`. Actual LLVM-MinGW/Schannel static link and Windows OS-only imports verified.

No GitHub Actions or physical execution performed.
