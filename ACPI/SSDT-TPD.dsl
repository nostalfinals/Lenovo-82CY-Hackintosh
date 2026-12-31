DefinitionBlock ("", "SSDT", 2, "YOGA", "Y13TPD", 0) {
 External (\_SB.I2CA.TPD0, DeviceObj)
 External (\_SB.I2CA.TPD0.XSTA, MethodObj)
 External (\THPD, FieldUnitObj)
 Scope (\_SB.I2CA.TPD0) {
  Method (_STA, 0, NotSerialized) {
   If (_OSI ("Darwin")) { If (\THPD == 0x04) { Return (0x0F) } }
   Return (XSTA ())
  }
 }
}