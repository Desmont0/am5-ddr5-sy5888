# Data and source guide

[Agent handoff](AGENTS.md) · [Detailed case](history/CASE.ru.md) · [Per-stage source and evidence](evidence/stages.jsonl) · [Schemas and SQL queries](evidence/README.md) · [Historical mock sources](mocks)

The version numbers identify experiments, not compatible firmware releases. Source in [uefi](uefi) and [linux](linux) is historical. Each tool had its own safety checks and trial labels. **A/B/C/D have different meanings in different versions.** Do not run these tools to inspect the logs.

| Stage | Files in [logs/uefi](logs/uefi) | Purpose |
|---|---|---|
| 1–4 | PMIC*, SPD in [spd-audit](outputs/spd-audit) | First screen-only probe, later register dumps and SPD reads |
| 5–9 | HUBS*, TEST*, BUS*, AMD*, CLR* | Hub protection, SMBus discovery and status experiments |
| 10–13 | AB10*, TMP*, SEQ*, MON* | Controls, temperature, timing, prediction |
| 14–17 | P14 through P17 | Polling, event clearing and reset observations |
| 18–21 | P18 through P21 | CCM, R39, power sequencing and slot swap |
| 22–26 | P22 through P26 | ADC, status recurrence, extended registers and temporary timing tests |
| 27–28 | P27 and P28 | UEFI resets, ACPI and chipset reset paths. D required power recovery at least once in each series. |
| Linux v1/v2 | [PMIC and boot arguments](logs/linux) | Kernel modes, readouts, outcome records and [combined CSV](logs/linux/comparison-v1-v2.csv) |
| 29 | [29 runs](logs/runs.csv), P29 | One R14 trial. Files 012–014 are cumulative snapshots of one boot. |
| 30 | [8 trials](logs/comparison.csv), P30 | Wait time vs PMIC reads. Zero reads means no observation. |
| 31 | [8 trials](logs/v31.csv), P31 | Warm/cold requests on each side of ExitBootServices |

## Reading the evidence

- Hexadecimal register names and 7-bit bus addresses. In PMIC status pairs the order is R08/R0A unless the header specifies a longer sequence. `xx` marks skipped reads in the early tools. A raw file count is not a reboot count. Recorded times reflect host clocks, not a calibrated common time base.
- SPD A and B have stable pseudonyms 00000001 and 00000002. Bytes 517–520 were replaced, and matching serial and CRC32 literals were changed in v21 text and source. These images are **not for programming**. Slot 50/48 and 52/4A mappings changed. [Before](logs/uefi/P21_002.TXT) · [after](logs/uefi/P21_004.TXT).
- The Linux folders include selected PMIC records and command lines. Empty I2C error files are retained. The Linux scripts and GRUB configurations are references, not complete live images. Kernel dumps, Windows event exports, original photos, device identifiers, unrelated files and bootable packages are excluded.
- Run `python summarize.py` offline to check the SPD CRCs, deduplicate v29, tabulate Linux samples and parse v30/v31. No extra packages required.
- [v29](uefi/v29-RU.md), [v30](uefi/v30-RU.md) and [v31](uefi/v31-RU.md) are historical operator notes. Paths to binaries and backups there describe the original USB drive. Source used EDK II MdePkg headers and Zig 0.13 for the last utilities. Files test29.c through test31.c use mock services. The archived experiments do not constitute a validated repair or universal diagnostic.

## Offline firmware analysis

- [Raphael](outputs/raphael), [CBS and APCB](outputs/agesa-cbs), [SPD fields](outputs/spd-audit/AGESA-4016.md), [SY5888](outputs/sy5888), [reset analysis](outputs/v27-analysis/README.md), [Windows](outputs/v28-analysis/Windows-reset.md). These are working notes, with observations and hypotheses at different stages. Refer to the final summaries for qualifications.
- [B380 study](b380/README-RU.md) · [CPU mapping](b380/families.csv) · [91 scenarios](b380/model.csv) · [52 boundary runs](b380/v29/boundary.csv). Pre/post responses are imposed by the emulator. Two copies of the same code do not represent independent physical observations.
- For the B380 analysis install Python packages unicorn==2.1.4 and capstone==5.0.7. Supply the original vendor ZIPs named in [versions.csv](b380/versions.csv). See [vendor links](outputs/raphael/compare-RU.md). From b380 run `python study.py /absolute/path/to/archives`, then from b380/v29 run `python audit4016.py /absolute/path/to/archives`. Keep assertions enabled. These commands regenerate CSVs. Firmware archives are not included.
- Earlier exploratory scripts may expect a local work/bios17/fresh/test.cap, its UEFIExtract tree test.cap.dump or work/agesaCompare under the repository root. Consult individual scripts before use. Some were written for Windows. No signing material, BIOS binaries or patched images are distributed.

