# AM5 restart hang · Patriot DDR5-5200 · SY5888 · Ryzen 5 7500F

[Redacted Russian conversation](conversation/README.md) · [477 messages in JSONL](conversation/messages.jsonl)

[Download the SQLite evidence database](https://github.com/Desmont0/am5-ddr5-sy5888/releases/tag/evidence-v2) · 504 indexed files, 92 outcome records, 23,808 register positions including skipped reads. [Query examples](evidence/README.md).

**For AI agents and offline analysis** · [Start here](AGENTS.md) · [33-stage evidence ledger](history/stages.tsv) · [Claims and limits](evidence/claims.jsonl) · [JSONL and SQLite](evidence/README.md) · [Detailed case history in Russian](history/CASE.ru.md)

[Итоги на русском](README.ru.md) · [Experiment index](INDEX.md) · [v31 results](logs/v31.csv) · [BIOS comparison](outputs/raphael/compare-RU.md)

**Closed investigation. Root cause unresolved.** A restart from Windows 11 or Linux often left the system running with a black screen and no apparent POST. Holding the power button, waiting several seconds and powering on usually restored operation. The same PC reportedly restarted normally with borrowed ADATA XPG DDR5-5600. There is no validated firmware fix in this repository.

The most useful negative result is the last experiment. **Calling UEFI ResetSystem immediately after ExitBootServices did not reproduce the long recovery seen after OS restarts.** All eight intervals to the next utility launch were 12–13 seconds. Seven were automatic observations and one was explicitly confirmed. The utility cannot log to the USB filesystem after a successful exit. Its last line before reset records intent. No early POST trace or electrical measurements were available.

## Case and controls

- ASUS PRIME B650M-R, BIOS 4016, Ryzen 5 7500F. The owner also saw the fault on BIOS 3067 and reported similar behaviour with another 7500F on MSI PRO B650M-P with the DRAM LED on.
- Two 16 GB Patriot UDIMMs, DDR5-5200 CL42 1.1 V, SPD part string `5200 Series`, DRAM marking `PT056`, PMIC marked `SY5888`. Multiple modules from a lot of 50 reportedly behaved alike, including single-DIMM tests. The archived measurements cover the installed pair. The DRAM die manufacturer was not independently verified.
- Restart failures also occurred in firmware. Reports of unexpected crashes during use are a separate symptom. Memory tests reportedly completed without errors. No quantified failure rate for Windows, no independent replication, no claim about every Patriot DIMM.
- The owner saw no lasting improvement from SVM changes, Forced CCM, training settings or temporary shutdown timing changes. Some training settings made booting worse. This is a case record, not a settings guide.

## Evidence at a glance

| Series | Observation | Interpretation limits |
|---|---|---|
| [v16](logs/uefi/P16_005.TXT), [v29](logs/uefi/P29_014.TXT) | After POST the R08/R0A pair changed from 08/02 to 00/00 following R10=08 and, on another occasion, R14=01. | Same bus address 4A. DIMMs were swapped in [v21](logs/uefi/P21_004.TXT). Neither test proves a POST fix. |
| [Linux](logs/linux) | Owner reported 0/5 successful resets in v1 and 0 or 1 of 6 in v2. V2 test 5 explicitly records power recovery. | Other v2 outcomes were UNKNOWN. V1 test 1 had 00/00 on both addresses before the reported failure. |
| [v30](logs/comparison.csv) | Seven direct returns in eight. The only power recovery followed a one-second wait without polling. Both 30-second trials without polling returned directly. | Two trials per condition. No status sample during the failed trial. |
| [v31](logs/v31.csv) | Warm and cold resets, each before and after the UEFI handoff, two trials per cell. No marked power recovery. | No OS kernel, no driver shutdown. No proof that firmware implements cold and warm differently. |
| [Firmware models](b380/README-RU.md) | 16 images, 21 distinct memory modules. An exception for descriptor word B380 appeared in Phoenix code. Raphael did not take it. | Patriot SPD contains 8C8A. Simulated status inputs cannot identify the failed instruction on the real PC. |

## Start with the saved data

Run `python summarize.py` from the repository with Python 3.9+ and assertions enabled. It only reads local evidence and regenerates [logs/v31.csv](logs/v31.csv). See [INDEX.md](INDEX.md) for all series, source locations, offline reproduction and limitations. The historical notes are mostly in Russian. Some earlier working hypotheses were subsequently revised.

**Do not boot these experiments on a production machine.** Historical C and shell sources include privileged hardware access, temporary register writes and automatic resets. They are provided for review. There are no bootable binaries, vendor BIOS images, ready-to-flash SPD images or patched firmware releases. Some versions read status while also writing to controllers, selecting SPD pages or resetting the platform. This repository does not attempt to support new hardware.

The original SPD serials were replaced with synthetic identifiers and derived CRC32 values were updated. The two published SPD captures are archival samples. Local paths, unrelated host logs, private conversations and third-party software packages are excluded. The original PmicTest MIT notice is preserved in [uefi/LICENSE.txt](uefi/LICENSE.txt). No blanket license is asserted for third-party material.
