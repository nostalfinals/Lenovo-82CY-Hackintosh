DefinitionBlock ("", "SSDT", 2, "YOGA", "PNLF", 0)
{
    External (\_SB.PCI0.GP17.VGA, DeviceObj)

    Scope (\_SB.PCI0.GP17.VGA)
    {
        Device (PNLF)
        {
            Name (_HID, EisaId ("APP0002"))
            Name (_CID, "backlight")
            Name (_UID, 0x13)

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin")) { Return (0x0B) }
                Return (Zero)
            }
        }
    }
}
