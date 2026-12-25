[Historical working draft. No vendor reply or completed repair recorded. IDs replaced.]

# Patriot Signature DDR5-5200 16 GB UDIMM — warm restart failure on AM5

The label appears to match PSD516G520081. The SPD part number reads "5200 Series". Please confirm this component combination and the applicable SPD revision. The modules came from a batch of 50. The measurements below cover two units.

## Reproduction

- ASUS PRIME B650M-R, Ryzen 5 7500F, BIOS 4016. The same symptom occurred with BIOS 3067. At Auto, Windows reports 5200 MT/s and 1100 mV.
- A restart from either Windows or UEFI Setup can leave the fans running with no display. Holding the power button, waiting several seconds and powering on often restores boot. The exact point of failure during initialization is unknown.
- The owner reproduced this with each module individually. A borrowed ADATA XPG DDR5-5600 kit worked on the same PC. MemTest86 and TestMem5 reportedly found no errors. There have also been unexpected resets at low load. Their relationship to the restart issue is unknown.

The owner also reports the same restart symptom on an MSI B650M-P system using a Ryzen 5 7500F, where the DRAM diagnostic LED stays on. We have no register traces from that system. On the ASUS board the power LED remains steady and the keyboard does not respond during the black screen. The target is stable operation with two DIMMs at the specified DDR5-5200 speed.

## Additional boot observations

With both DDR Training Runtime Reduction and Memory Context Restore set to Disabled on the ASUS board, the owner observed a black screen on roughly nine out of ten starts. After clearing CMOS by removing the battery, Windows was reached on the third attempt. The duration of each attempt was not measured, so extended training during recovery cannot be excluded. After recovery Windows still reported both 16 GB modules at 5200 MT/s and 1100 mV. The current effective values of those two training options are unknown.

P21_009 and P21_010 are initial UEFI snapshots only. The RTC date on 010 is 2022-01-01, consistent with the reported reset. The only observed difference between their register dumps is R39 on address 0x48 (5A then 00). These records only cover boots that reached the EFI diagnostic program. They cannot establish the state during the unsuccessful starts.

## Component identification

| Component | IDs recorded in both SPD images | IDs read from devices |
|---|---|---|
| SPD hub | 86 32, Montage, offsets 194–195 | 0E D3, Ajiatek, MR3–4 |
| PMIC | 8A 8C, Richtek, offsets 198–199 | 8F 61, Shenzhen Think Future Semiconductor, R3C–3D |

Both 1024-byte images pass the base CRC16 check (A9C7). Only serial number bytes 519 and 520 differ. The PMIC marking in the owner's photo reads SY5888. The two DIMMs use serial numbers 00000001 and 00000002. Please confirm whether these SPD component IDs are expected for this production run and whether a validated replacement or a vendor service procedure is available.

## Observations

The initial failure predates diagnostic testing. During selected later UEFI tests, the software acknowledged a status event by sending 0x08 to R10 on affected PMICs. The paired register dumps before and after acknowledgment match in P17_014, P17_019 and P18_005, yet only the first two restarts succeeded. R08/R0A read 00/00 on both devices immediately before each restart. No SPD EEPROM or MTP programming was requested. Reading SPD involved temporary MR11 page selection with restoration.

P21_002, 004, 006 and 008 show the module swap. On three starts after button shutdown, R39 read 5A on 00000002, including after moving that DIMM. After mains power was removed both read 00. All four boots reached UEFI. The address pairing was inferred from the slot IDs. Please clarify the meaning of this readback on SY5888.

## Reference material

- [Patriot Signature Line](https://www.patriotmemory.com/products/signature-line-ddr5)
- [DDR5 SPD field map](https://github.com/illumos/illumos-gate/blob/master/usr/src/lib/libjedec/common/spd_ddr5.h)
- [JEDEC manufacturer IDs in libjedec](https://github.com/illumos/illumos-gate/blob/master/usr/src/lib/libjedec/common/libjedec.c)
- [SY5888](https://www.tkplusemi.com/en/product14/273.html)
