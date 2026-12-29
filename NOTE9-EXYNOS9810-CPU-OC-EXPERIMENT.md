# Note9 Exynos9810 CPU OC experiment

- **Branch:** `note9-oc-2886-2002-experimental`
- **Baseline commit:** `8c433bc8dcbe8f08e58eac70b55a1bbcb8fdc029`
- **Backup branch:** `note9-oc-pre-oc-20261229`

## Target CPU ceilings

| Cluster | CPUs | Maximum ceiling |
|---|---|---:|
| Little | 0-3 | 2,002,000 kHz (2.002 GHz) |
| Big | 4-7 | 2,886,000 kHz (2.886 GHz, commonly rounded to 2.9 GHz) |

These are upper ceilings, not fixed-frequency locks. Actual frequencies remain controlled by scheduler demand, active-core-count limits, OCP and thermal cooling.

## What changed

- Set the ACME/ECT maximum for the little cluster to 2,002,000 kHz.
- Set the ACME/ECT maximum for the big cluster to 2,886,000 kHz.
- Updated the CPUFREQ UFC cross-cluster min/max tables to the same 2.002/2.886 GHz envelope used by the ZeusKernel reference.
- Added the 2.002 GHz little-cluster row and matching MIF performance requirement to the little-cluster DVFS Manager table.
- Raised the big-cluster Device Tree `max-freq` and `policy-max` ceiling to 2.886 GHz.
- Applied the DTS changes to both N960F and N960N CrownLTE Device Trees.

## Protections intentionally preserved

- No CPU voltage values were raised, guessed or hard-coded. ACME continues to obtain voltage data from the device-specific CAL/ASV/FVMAP tables.
- Exynos OCP is not disabled or weakened. The existing `max-freq-wo-ocp = 0x1b5fd0` (1.794 GHz) remains unchanged.
- Thermal trip points and CPU cooling maps are unchanged.
- The existing active-big-core ceilings remain unchanged: dual = 2.295 GHz; triple/quad = 2.106 GHz. Therefore, 2.886 GHz is not a promise of sustained all-big-core frequency.
- No CPU cores are forced online.

## Recovery preparation

The original `note9-oc` branch was not modified. The backup branch points to the exact pre-OC baseline commit.

Before testing the OC image, build and keep a known-good boot image/flashable ZIP from `note9-oc-pre-oc-20261229`. Keep it on storage accessible from recovery, and make sure the device's recovery/Download Mode restoration path is available. If the OC image does not boot, restore the known-good baseline image/ZIP. The source backup branch is not itself a bootable recovery image.

## Validation status

The edited source files have been read back and checked for the target ceilings, preserved OCP and active-core caps, and accidental duplicate DTS terminators. The CI workflow has source-level preflight checks.

**No full kernel build, DTB build, first boot or hardware stability test has been completed here.** Source-level edits cannot guarantee that a particular Exynos9810 sample will boot or remain stable at these frequency ceilings. Treat this branch as experimental until the build completes and it is tested on the actual device.
