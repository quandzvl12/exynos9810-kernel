#!/usr/bin/env bash
# Apply the small KernelSU-Next SELinux compatibility fix needed by this
# Exynos9810 Linux 4.9 tree. Safe to run more than once.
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
#if defined(KSU_COMPAT_USE_SELINUX_STATE) && \\
    LINUX_VERSION_CODE < KERNEL_VERSION(5, 10, 0)
\tu32 seqno = selinux_state.ss ? ++selinux_state.ss->latest_granting : 1;
#else
\t/* Linux 4.9 has no selinux_state; use the legacy AVC reset sequence. */
\tu32 seqno = 0;
#endif
"""

if new in source:
    print("[KSU compat] Linux 4.9 SELinux compatibility already applied.")
elif old in source:
    path.write_text(source.replace(old, new, 1))
    print("[KSU compat] Patched KernelSU-Next reset_avc_cache() for Linux 4.9.")
else:
    raise SystemExit(
        "[KSU compat] Unexpected rules.c layout; refusing an unsafe edit."
    )

check = path.read_text()
if new not in check:
    raise SystemExit("[KSU compat] Post-patch verification failed.")
PY
