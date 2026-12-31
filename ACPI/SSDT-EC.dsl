DefinitionBlock ("", "SSDT", 2, "YOGA", "EC", 0)
{
    External (\_SB.PCI0.LPC0, DeviceObj)

    Scope (\_SB.PCI0.LPC0)
    {
        // Leave the firmware's EC0 intact for battery and sensor access.
        Device (EC)
        {
            Name (_HID, "ACID0001")

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin")) { Return (0x0F) }
                Return (Zero)
            }
        }
    }
}
