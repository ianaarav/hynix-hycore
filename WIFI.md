# HyNIX Wi-Fi: Intel Wireless-AC 9462 (Stage A/B notes)

## What the card is

- PCI IDs (vendor 8086): 9DF0, A370, 02F0, 00A0, 00A4, 02A0, 02A4, 40A4, 42A4, 31DC. Subsystem 42A48086 on the Dell. The card can be a PCIe device (for example 02:00.0) or a CNVi function on the chipset (for example 00:14.3).
- Device family 9000 (same silicon family as AC 9560), 802.11ac 1x1.
- Firmware: Linux `iwlwifi` files, prefix `iwlwifi-Qu-b0-jf-b0`
  (or `Qu-c0-jf-b0`, `QuZ-a0-jf-b0`; old `9000-pu-b0-jf-b0`).
  The file used for testing is `iwlwifi-Qu-b0-jf-b0-77.ucode`
  (1,323,296 bytes, API 77). Place it on the USB root as
  `IWLWIFI.9462.UCODE`. Only the public firmware file is copied; no
  Intel or Microsoft binaries are in the project source.

## Commands

- `WIFI` / `WIFI STATUS` - show the last result.
- `WIFI SCAN` - list every PCI device on every root bridge, bus,
  device and function: address, vendor:device, subsystem, revision,
  class; `NETWORK` marks class 0x02, `[9462 ID]` marks a known ID.
- `WIFI PROBE` - find the card (any known 9462 ID), enable memory
  space and bus mastering, map BAR0, reset, power on, get PCI
  ownership, print registers, HW revision, MAC and RF-kill state.
- `WIFI FIRMWARE [file]` - try the given name, then the default names
  in the USB root, `\EFI\HyNIX` and `\EFI\BOOT` on every drive; print
  each path tried; check the "IWL" magic, the 88-byte header (release
  string, API) and the TLV sections from offset 88.

## Stage A: PCI and power on (implemented)

PCI config access uses the UEFI PCI Root Bridge I/O protocol
(`EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL.Pci.Read/Write`); ports
0xCF8/0xCFC are the fallback. BAR0 is mapped 1:1.
Sequence for the 9000 family, taken from the Linux iwlwifi driver:

1. PCI command: set memory space (bit 1) and bus master (bit 2).
2. BAR0 from config offset 0x10.
3. CSR_INT_MASK = 0, CSR_INT = 0xFFFFFFFF, clear GP1 rfkill bits.
4. Set GIO_CHICKEN_BITS L1A, DBG_HPET_MEM_REG, HW_IF_CONFIG HAP_WAKE,
   GIO_REG L0S disable, ANA_PLL_CFG (0x00880300).
5. GP_CNTRL |= INIT_DONE; wait for MAC_CLOCK_READY.
6. HW_IF_CONFIG |= PCI_OWN_SET; poll; retry with WAKE_ME.
   On success MBOX_SET_REG |= OS_ALIVE.
7. Read HW_REV (0x028), MAC address registers (0x380/0x384).

## Stage B: firmware load into the card (not implemented yet)

The file check part works. The load into the card is the next step:

1. Allocate DMA memory for the image and the TLV sections (EfiBootServicesData
   is identity mapped, so its physical address is the virtual address).
2. Load each CPU section into the card through the FH DMA:
   - program FH_TCSR_CHNL_TAB[FH_SRVC_CHNL] with the source address,
     destination address and size (16-byte TFD with the FH descriptor),
   - write FH_TCSR_CHNL_TX_CONFIG_REG(FH_SRVC_CHNL) to start,
   - wait for the FH_TX interrupt / TX status.
3. For family 8000+: write WFPM_GP2 = 0x01010101, release CPU reset
   (RELEASE_CPU_RESET), load the sec sections of CPU1 and CPU2
   (LMPM_SECURE_UCODE_LOAD_CPU2_HDR_ADDR for CPU2).
4. Start queues: RX queue with the command response buffer, TX command
   queue (TFD/TFH), then release CPU reset and wait for the ALIVE
   notification (the firmware sends an ALIVE command with the mailbox
   address, then the host answers with the "alive" command and the
   firmware becomes ready).
5. Initialise the PHY/MAC contexts (context info, PHY config with the
   board data from the NVM/OTP), then send SCAN requests and print the
   results.
6. Connect (WPA2-PSK) with the 4-way handshake and the firmware station
   commands. This is a large step; it needs the NVM/regulatory data and
   a full scan result path first.

Text for the next stage: keep each step behind a `WIFI` subcommand
(`WIFI LOAD`, `WIFI SCAN`) so the OS stays usable when a step fails.

## What is proven now

- Stage A code path: verified in QEMU only for the "card not found" case.
  The real-card path (register read, reset, power-on poll) is NOT tested
  on the Dell yet.
- Firmware file check: verified in QEMU with the real 9462 file
  (1,323,296 bytes, API 77, TLV sections parsed).
- Stage B load/ALIVE, Stage C scan and Stage D connect: NOT implemented.
