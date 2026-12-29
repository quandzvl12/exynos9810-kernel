#!/usr/bin/env bash
# Apply the Exynos9810 Linux 4.9 SELinux compatibility logic used by
# Duhan's KernelSU-Next legacy integration. Safe to run more than once.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
RULES="$ROOT_DIR/KernelSU-Next/kernel/selinux/rules.c"

if [[ ! -f "$RULES" ]]; then
    echo "[KSU compat] KernelSU-Next SELinux rules not present; skipping."
    exit 0
fi

python3 - "$RULES" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
source = path.read_text()

old = """static void reset_avc_cache()
{
\tu32 seqno = selinux_state.ss ? ++selinux_state.ss->latest_granting : 1;
"""

new = """static void reset_avc_cache()
{
#if defined(KSU_COMPAT_USE_SELINUX_STATE)
\tu32 seqno = selinux_state.ss ? ++selinux_state.ss->latest_granting : 1;
#else
\t/* 4.9: no selinux_state; use a monotonic local seqno for AVC/policyload notifications */
\tstatic u32 ksu_avc_seqno = 1;
\tu32 seqno = ++ksu_avc_seqno;
#endif
"""

if new in source:
    print("[KSU compat] Duhan-style Linux 4.9 AVC sequence fix already applied.")
elif old in source:
    path.write_text(source.replace(old, new, 1))
    print("[KSU compat] Applied Duhan-style Linux 4.9 AVC sequence fix.")
else:
    raise SystemExit(
        "[KSU compat] Unexpected rules.c layout; refusing an unsafe edit."
    )

check = path.read_text()
if new not in check:
    raise SystemExit("[KSU compat] Post-patch verification failed.")
PY
