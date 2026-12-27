// Speaker amplifier TFA9878 of the Galaxy M52 5G for Windows. Compiled to acpitabl.dat, see README.md
DefinitionBlock ("", "SSDT", 2, "M52WIN", "M52AMP", 1)
{
    External (\_SB.I2C2, DeviceObj)
    Scope (\_SB)
    {
        Device (AMP0)
        {
            Name (_HID, "M52A9878")
            Name (_UID, Zero)
            Name (_DEP, Package () { \_SB.I2C2 })
            Name (_CRS, ResourceTemplate ()
            {
                I2cSerialBusV2 (0x0034, ControllerInitiated, 400000, AddressingMode7Bit, "\\_SB.I2C2", 0, ResourceConsumer, , Exclusive)
            })
            Method (_STA) { Return (0x0F) }
        }
    }
}
