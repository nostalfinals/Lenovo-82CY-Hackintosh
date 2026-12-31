DefinitionBlock ("", "SSDT", 2, "YOGA", "Y13REC", 0)
{
 External (\_SB.PCI0.LPC0, DeviceObj)
 Scope (\_SB.PCI0.LPC0) {
  Device (EC) {
   Name (_HID, "ACID0001")
   Method (_STA, 0, NotSerialized) { If (_OSI ("Darwin")) { Return (0x0F) } Return (Zero) }
  }
 }
 Scope (\_SB) {
  Device (USBX) {
   Name (_ADR, Zero)
   Method (_STA, 0, NotSerialized) { If (_OSI ("Darwin")) { Return (0x0F) } Return (Zero) }
   Method (_DSM, 4, NotSerialized) {
    If (!Arg2) { Return (Buffer () { 0x03 }) }
    Return (Package () { "kUSBSleepPowerSupply", 0x13EC, "kUSBSleepPortCurrentLimit", 0x0834, "kUSBWakePowerSupply", 0x13EC, "kUSBWakePortCurrentLimit", 0x0834 })
   }
  }
  Processor (P000, 0x00, 0, 0) {}
  Processor (P001, 0x01, 0, 0) {}
  Processor (P002, 0x02, 0, 0) {}
  Processor (P003, 0x03, 0, 0) {}
  Processor (P004, 0x04, 0, 0) {}
  Processor (P005, 0x05, 0, 0) {}
  Processor (P006, 0x06, 0, 0) {}
  Processor (P007, 0x07, 0, 0) {}
  Processor (P008, 0x08, 0, 0) {}
  Processor (P009, 0x09, 0, 0) {}
  Processor (P00A, 0x0A, 0, 0) {}
  Processor (P00B, 0x0B, 0, 0) {}
 }
}
