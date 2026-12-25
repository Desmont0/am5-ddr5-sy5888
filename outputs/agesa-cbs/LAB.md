# DDR5 PMIC restart lab for ASUS PRIME B650M-R 4016

This is an offline reproduction for firmware engineers. No flashable image is produced. No motherboard, SPD or power controller is accessed. Results describe control flow with simulated inputs. No failed POST has been captured on a bus analyzer.

## Reproduction

Use Python 3 with unicorn 2.1.4 and capstone 5. From the archive root place a user-supplied, extracted ASUS 4016 CAP in `work/bios17/fresh/test.cap`. The scripts check SHA-256 of the CAP itself. Run the two scripts below from the root with assertions enabled.

    python outputs/agesa-cbs/retry_lab.py
    python outputs/agesa-cbs/ack_lab.py

In this published edition the supplied SPD fixtures have bytes 517–520 replaced with synthetic identifiers for privacy. They are simulation inputs only. They are never to be programmed. The scripts reuse the trial function of the included emulate.py. In the full harness, a single DIMM is modeled at a time. Delays, device access and services are stubbed. Error dispatch returns artificially. A zero enable column means the tested code did not request R32=80 in this pass. It says nothing about actual rail state or subsequent POST.

## Findings

* retry_loops.csv compares 525 response sequences at each of four Thumb loops in part 19h. Offsets refer to decompressed code. The comparison covers all constant bytes, 08 followed by every byte, delayed transitions and selected bit 7 combinations. The trial adds exact 08 to the existing bit 7 wait condition, with ten retries maximum. No status is cleared by this loop. No constant input changes the final status. A single observed zero can end the wait, so an intermittent fault can be missed. Transport failures are not modeled here.
* retry_agesa.csv tests the surrounding sequence at offset 0x1C6120 only. Its applicability to Raphael is inferred. The other three loops were tested in isolation. No MSI firmware was analyzed. Neither a runtime target nor a patch location can be selected by board name alone.
* ack_lab.csv tests an independent Python intervention before the status check at 0x55A4. This is a specification model, not an implementation in the firmware. A synthetic eligibility gate represents prior hardware qualification, confirmed shutdown, valid input, an isolated 08/02, good communications and no other faults. One simulated selective acknowledgment is followed by two simulated status samples. Error scenarios reject recovery. Parameters are supplied by the test, not learned from hardware. The underlying error path may still issue its own clear commands after reporting failure.
* In fault_only_after_enable the model permits R32=80 and subsequently reports F0EC0644 and F0EC0763. Two clean samples with the output off cannot rule out a real fault. A production implementation must validate the bus responses, actual startup, power good, rail settling and all status after enable, before training. Stop safely on failure. No unconditional clear, no masked error and no retry loop after a failed enable.

## Hardware validation requested

Compare a good and a failed warm restart with equivalent settings. Capture VIN, SWB/VDDQ, power good and timestamped PMIC transactions from before shutdown through training. Include R08 before R32=00, the first R08 after shutdown, R32=80 and acknowledgment, later status and ABL events. If R32=80 is sent and the rails settle normally on a failed boot, investigate training instead. Only consider targeted acknowledgment after the source of the event is established. Treat spontaneous crashes during load as a separate unresolved issue.

The v24 register samples agree across both addresses and both reads. Per JESD301-2 tables 149–150 and 167–168, 89 D9 00 enables C then adds A and B. D1 D9 00 disables A and B then adds C. Repeated bits are cumulative. The low bits of the first step add 1 ms after the relevant soft ramp. These readbacks do not establish that the entire MTP has been dumped or that it can be rewritten. See also tables 96 and 104 and the status latch discussion in JESD301-2 rev 1.0.3.
