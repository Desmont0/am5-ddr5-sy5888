# Machine-readable evidence

All paths use the repository root. Read JSONL as UTF-8 with one object per nonempty line. Text line numbers start at 1. Numeric register names, addresses and byte strings are hex. RTC is a motherboard clock with whole-second precision. Timestamps from Linux and Windows may use different time bases. Only combine captures when there is explicit evidence of continuity.

| File | Meaning |
|---|---|
| [claims.jsonl](claims.jsonl) | Manually curated hypotheses and facts, each with sources, limits and a class. A claim is an interpretation, not a sensor sample. |
| [stages.jsonl](stages.jsonl) | Expanded from [stages.tsv](../history/stages.tsv). Each stage has its source, question, protocol, observation, limitation, anchor and raw file list. v01 has photo transcription only. |
| [uefi_files.jsonl](uefi_files.jsonl) | One row per UEFI TXT. Header, first RTC where available, SHA-256 of decoded public text after newline normalization and candidate group. Groups use first RTC for selected cumulative versions or adjacent pairs for v10–14. They are hints only. Null means no group inferred. |
| [outcomes.jsonl](outcomes.jsonl) | v10 owner order, historical v11–18 review, v23 follow-up fields, v27/v28/v30/v31 follow-ups and Linux result slots. Not a complete or independent trial cohort. File references the target capture. If source is a CSV or TSV the line refers to that table. Otherwise line refers to the target text. v27 owner_followup supplements the raw label. Each v23 response was appended to the file named in FOLLOWUP. The first is UNKNOWN despite the later recollection of six successes. |
| [register_banks.jsonl](register_banks.jsonl) | Explicitly addressed R00–R3F banks. Line points at the header above four rows. xx = skipped, -- = failed read. Multiple banks per address and repeated data across checkpoints are expected. Extended fields in v24 have separate [hex captures](../outputs/sy5888). |
| [status_lines.jsonl](status_lines.jsonl) | Explicit pairs from matching UEFI text lines only. pair48 and pair4A are [R08, R0A]. Labels retain surrounding context. This includes repeated checkpoints. Extended tuples such as R39/R3A/R08/R0A and R22/R26 are excluded. Use raw logs for those. |
| [counterexample.jsonl](counterexample.jsonl) | SHA-256 of JSON-encoded, sorted-key, four-bank sequences. Address order 48, 4A, 48, 4A. Equality covers visible values and skip markers. This is not a hash of the whole log or proof that all physical variables matched. |

## Offline retrieval

From a Git clone, use Python 3.9+ with assertions enabled. No device I/O, network, compilation or vendor images needed.

```sh
python summarize.py
python build_evidence.py
python evidence_db.py
python evidence_db.py case.sqlite
```

The first two commands regenerate selected derived files. The third validates a disposable in-memory index. The last creates a new SQLite file and refuses to overwrite an existing one. Git supplies the tracked path list. Run on a clean checkout. For a ZIP without Git metadata use the JSONL files directly. The database is local and is not included in the repository.

```sql
SELECT file, reported FROM (
  SELECT file, json_extract(obj,'$.reported') AS reported
  FROM records WHERE kind='counterexample'
);
SELECT r.file, r.line, r.addr, r.reg, r.value, l.raw
FROM registers AS r JOIN lines AS l ON l.path=r.file AND l.line=r.line
WHERE r.stage IN ('v17','v18') AND r.reg='R08' AND r.value='08';
SELECT id,path,limits_text FROM claim_sources WHERE id='ebs';
SELECT path,line,raw FROM lines WHERE path LIKE 'logs/uefi/%' AND raw LIKE '%POWER RECOVERY%';
```

The registers table is at individual byte granularity. Records stores one JSON object per line of each JSONL file. The stage column is the claim ID for claim records. The lines table contains all tracked text, including derived files. Filter by path to avoid double counting. Tables_csv uses the most frequent of comma, semicolon and tab on the first line. Record starts at 1 after the header. Check the original file if columns look unexpected.

## Version and identity cautions

Two DIMM serials in original SPD bytes 517–520 were replaced by 00000001 and 00000002, consistently in the slot map and mock fixtures. Original differences at 519 and 520 became one difference at 520 in the published files. CRC16 does not cover this field. CRC32 and SHA-256 in the extracted SPD report refer to the public fixtures. Historical operator notes and support drafts may describe the original difference count. No submitted tickets or vendor replies are implied.

The photographic and parts-database observations are transcriptions. Unrelated machine identifiers, private conversations, unfiltered OS logs, credentials, the original photograph, raw third-party archives, boot binaries and firmware images are outside this dataset. Source scripts under linux/build-history are archival snapshots. They depend on the author's external build layout. The selected kernel lines do not represent full dmesg logs. Mocks are synthetic. They do not add physical trials.
