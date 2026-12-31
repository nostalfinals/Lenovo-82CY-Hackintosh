DefinitionBlock ("", "SSDT", 2, "YOGA", "USBX", 0)
{
    Scope (\_SB)
    {
        Device (USBX)
        {
            Name (_ADR, Zero)

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin")) { Return (0x0F) }
                Return (Zero)
            }

            Method (_DSM, 4, NotSerialized)
            {
                If (Arg2 == Zero) { Return (Buffer () { 0x03 }) }

                Return (Package ()
                {
                    "kUSBSleepPowerSupply",       0x13EC,
                    "kUSBSleepPortCurrentLimit",  0x0834,
                    "kUSBWakePowerSupply",        0x13EC,
                    "kUSBWakePortCurrentLimit",   0x0834
                })
            }
        }
    }
}
