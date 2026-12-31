DefinitionBlock ("", "SSDT", 2, "YOGA", "CPUR", 0)
{
    Scope (\_SB)
    {
        // Expose all twelve logical CPUs as legacy Processor objects for macOS.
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
