---
plan: none
started: 2027-01-01
---

# Session progress

- Task (2027-01-01): ESP8266 on COM26 — write test firmware, flash it, test IOViewPro against it, fix anything found, commit+push everything.
- Firmware flashed & smoke 13/13 PASS; flash.ps1 plain build works; tst_SerialHw 9/9 PASS on COM26; Lua hw_check 16/16 PASS; CLI capture PASS; device healthy.
- Next: CHANGELOG entry + repo gates + code review, then commit/push tools/esp8266_test_firmware.
- Winget PR #504443: old failing check 150599825736 is commit 17ac348; current head 0a0ef98 has 01/02 success; waiting on reviewer/approval.
- CHANGELOG entry added (Unreleased Added).
- Gates PASS: build Release, ctest 15/15, deslop clean, PS51 parse OK, ASCII OK, bash -n OK.
- Review APPROVE; applying hardening nits (heartbeat clamp >=, flash.ps1 strict bin + esptool glob, hw_check buf clear, README clarifications).
- Retest PASS after hardening: flash hash ok, smoke 13/13, tst_SerialHw 9/9, Lua 16/16, capture ok, gates 15/15, deslop clean, PS51/ASCII ok.
- Re-review APPROVE (nits only). Ready to commit CHANGELOG + tools/esp8266_test_firmware.
- accepted=general/esp8266-commit-push-2027-01-01
