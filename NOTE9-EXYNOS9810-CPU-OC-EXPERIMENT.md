# Note9 Exynos9810 CPU OC experiment

- **Branch:** `note9-oc-2886-2002-experimental`
- **Baseline commit:** `8c433bc8dcbe8f08e58eac70b55a1bbcb8fdc029`
- **Backup branch:** `note9-oc-pre-oc-20261229`

## Target CPU ceilings

| Cluster | CPUs | Maximum ceiling |
|---|---|---:|
| Little | 0-3 | 2,002,000 kHz (2.002 GHz) |
| Big | 4-7 | 2,886,000 kHz (2.886 GHz, commonly rounded to 2.9 GHz) |

These are requested upper ceilings, not fixed-frequency locks or guaranteed OPPs. ACME now clamps each requested ceiling to the lower of the device's CAL/ECT maximum and any Device Tree `max-freq` ceiling. The effective value is logged at boot. Actual frequencies still depend on the OPP table, scheduler demand, active-core-count limits, OCP and thermal cooling.

## Runtime evidence from the target N960N

The Termux sysfs output supplied for this device shows:

- Little policy0 (CPUs 0-3): available CAL/ECT OPP list includes **2,002,000 kHz**, and `cpuinfo_max_freq` is **2,002,000 kHz**.
- Big policy4 (CPUs 4-7): available OPP list includes **2,886,000 kHz**, and `cpuinfo_max_freq` is **2,886,000 kHz**.
- The reported `scaling_max_freq` values (Little 1,456,000 kHz; Big 1,261,000 kHz) were explicitly set by the device owner and are not treated as kernel ceiling failures.

This confirms the running firmware exposes the requested top OPPs in the CPUFreq table. It does not establish that the device can sustain those frequencies under load. The current shell also reports no `su` program, so it cannot write privileged CPUFreq controls until a working root-capable kernel is installed.

## KernelSU-Next integration

The experimental branch now follows the Duhan DS-ACK `duhan-(4.9.337)` integration:

- KernelSU-Next submodule is pinned to `b933b1f728116a456fbebf27b6a8772a640cdf23`.
- The exact `patches/kernelsu-next-v3.4.2-exynos9810.patch` from Duhan is vendored and applied by both the workflow preflight and `apollo.sh`.
- The patch ports legacy Linux 4.9 SELinux / sepolicy interfaces and reports UAPI 5 for the released v3.4.2 Manager.
- Removed the stale legacy `ksu_handle_devpts` call from `drivers/tty/pty.c`; the Duhan 4.9.337 source has no such hook, and KernelSU-Next v3.4.2 does not export that symbol. The workflow now checks this condition before compiling.
- `KSU_VERSION_TAG_OVERRIDE=v3.4.2`, `KSU_VERSION_OVERRIDE=33355`, and manual hooks are kept in sync with Duhan's build setup.

This replaces the earlier narrow local SELinux shim; it is not an independent or partial rewrite of Duhan's patch.

## What changed

- Set the ACME/ECT maximum for the little cluster to 2,002,000 kHz.
- Set the ACME/ECT maximum for the big cluster to 2,886,000 kHz.
- Updated the CPUFREQ UFC cross-cluster min/max tables to the same 2.002/2.886 GHz envelope used by the ZeusKernel reference.
- Added the matching MIF-performance constraint entry for the requested 2.002 GHz little-cluster envelope. This is **not** a fabricated CPU OPP: the CPU frequency/voltage table remains sourced from the device's runtime CAL/ECT and ASV data.
- Raised the big-cluster Device Tree `max-freq` and `policy-max` ceiling to 2.886 GHz.
- Applied the DTS changes to both N960F and N960N CrownLTE Device Trees.

## Protections intentionally preserved

- No CPU voltage values were raised, guessed or hard-coded. ACME continues to obtain voltage data from the device-specific CAL/ASV/FVMAP tables. The requested 2.002 GHz little ceiling will only be exposed if the N960N firmware's CAL/ECT table contains a matching supported OPP; otherwise ACME clamps the effective ceiling to the highest real OPP.
- Exynos OCP is not disabled or weakened. The existing `max-freq-wo-ocp = 0x1b5fd0` (1.794 GHz) remains unchanged.
- Thermal trip points and CPU cooling maps are unchanged.
- The existing active-big-core ceilings remain unchanged: dual = 2.295 GHz; triple/quad = 2.106 GHz. Therefore, 2.886 GHz is not a promise of sustained all-big-core frequency.
- No CPU cores are forced online.

## Recovery preparation

The original `note9-oc` branch was not modified. The backup branch points to the exact pre-OC baseline commit.

Before testing the OC image, build and keep a known-good boot image/flashable ZIP from `note9-oc-pre-oc-20261229`. Keep it on storage accessible from recovery, and make sure the device's recovery/Download Mode restoration path is available. If the OC image does not boot, restore the known-good baseline image/ZIP. The source backup branch is not itself a bootable recovery image.

## Reference comparison

The Duhan DS-ACK V1.9 release notes document a 1.950 GHz Little-cluster OC and 1.924/2.002 GHz Big-cluster ceilings. That is evidence for a 1.950 GHz Little target in that release, not proof that 2.002 GHz is present in every N960N firmware CAL/ECT table. This branch therefore does not invent a 2.002 GHz CPU OPP or voltage.

## Validation status

The edited source files have been read back and checked for the CAL/ECT ceiling clamp, policy-max clamp, requested ceilings, one `Q-Kernel` local-version source, preserved OCP and active-core caps, and accidental duplicate DTS terminators. The CI workflow has source-level preflight checks. A baseline build on commit `aea4ae99438bc220209126db1b07f9a1840d4c02` completed successfully, including Note9 ZIP and boot image packaging. The later Duhan V2.0 feature-port commits are undergoing their own CI build; they have not yet been validated by a successful build or device boot.

**No full kernel build, DTB build, first boot or hardware stability test has been completed here.** Source-level edits cannot guarantee that a particular Exynos9810 sample will boot or remain stable at these frequency ceilings. Treat this branch as experimental until the build completes and it is tested on the actual device.
- Ported Duhan Tulpar V2.0's Note9 sec_ts AOT/DT2W support to both sec_ts and y771 variants; AOT is advertised to the ROM but remains opt-in through the touchscreen command.
- Added the Note9 Force Touch haptic compatibility guards and initialized MAX77705 force-touch intensity to MAX_INTENSITY.
- Ported Duhan V2.0's wireless charger ADC guard, read-only battery LRP sysfs node, S Pen garage position DT property, and Note9 DisplayPort CC orientation handling.
- Backported Duhan's Linux 4.9 ELF loader fix for zero-filesz PT_LOAD segments and per-segment BSS mapping, plus post-flush exec failure logging under `CONFIG_SEC_DEBUG`.
- Disabled the nonessential Exynos snapshot SMC-call logger in the active Note9 config fragment, matching Duhan V2.0's low-noise default.
- Disabled SDFAT debug message/statistics options to match Duhan V2.0's lower-noise configuration.
- The N960N config generator appends `crownlte_defconfig` after the base `exynos9810_defconfig`, and `crownlte_defconfig` sets `CONFIG_SUPPORT_DSU=y`. The DPU includes `S3CFB_WIN_CONFIG_NODSU` compatibility for legacy non-DSU HWC layouts; the effective generated `.config` and real HWC behavior still require build/device validation.
- Backported Duhan's EROFS EOF fixes: preserve 64-bit offsets when clamping reads and mark unmapped post-EOF tail pages as split/non-inplace, preventing wraparound loops and compressed data from replacing zero tails.
- Added EROFS chunk-based uncompressed file mapping for block maps and chunk-index maps, including sparse zero chunks and invalid device-id rejection. Extended inode decoding now validates chunk-format bits and widens `xattr_isize` to prevent 16-bit overflow.
- Added EROFS compressed extent full decompressed-length lookahead for fiemap and a malformed legacy cluster-offset guard; retained Q's 4 KiB logical-cluster restriction and previous 64-bit/EOF fixes.
- Ported Duhan's EROFS LZ4 in-place aliasing fix: direct overlap is accepted only when every compressed input page matches its corresponding trailing output page; otherwise compressed bytes are copied to the bounce buffer. Q already uses the required `+65` in-place margin.
- The LZ4 1.11.1 codec replacement and BPF 5.15.178 migration remain separate compatibility projects. Q retains its existing LZ4 decoder and ARM64 assembly fast path rather than replacing the global codec without a separate build/benchmark review; the vibrator-tree reorganization is also not wholesale-copied.