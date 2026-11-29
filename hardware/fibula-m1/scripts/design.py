"""fibula M1 (wired) board: the one source of truth for parts and nets.

gen_sch.py and gen_pcb.py both read this file, so the schematic and the
board always carry the same connections.
"""

PROJECT = "fibula-m1"

# ref: (lib_id, value, footprint, LCSC part, MPN, description)
PARTS = {
    "U1": ("fibula:XIAO_RP2040", "XIAO RP2040", "fibula:XIAO_RP2040_DIP_SMD",
           "", "Seeed 102010428", "Seeed Studio XIAO RP2040 (hand-soldered, not assembled by JLCPCB)"),
    "J1": ("Connector:USB_C_Receptacle_USB2.0_16P", "USB-C (keyboard)",
           "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
           "C165948", "TYPE-C-31-M-12", "USB-C receptacle 16P, Korean Hroparts"),
    "R1": ("Device:R", "22", "Resistor_SMD:R_0805_2012Metric",
           "C17561", "0805W8F220JT5E", "22 ohm 1% 0805, D+ series"),
    "R2": ("Device:R", "22", "Resistor_SMD:R_0805_2012Metric",
           "C17561", "0805W8F220JT5E", "22 ohm 1% 0805, D- series"),
    "R3": ("Device:R", "15k", "Resistor_SMD:R_0805_2012Metric",
           "C17475", "0805W8F1502T5E", "15k 1% 0805, D+ host pull-down"),
    "R4": ("Device:R", "15k", "Resistor_SMD:R_0805_2012Metric",
           "C17475", "0805W8F1502T5E", "15k 1% 0805, D- host pull-down"),
    "R5": ("Device:R", "56k", "Resistor_SMD:R_0805_2012Metric",
           "C17756", "0805W8F5602T5E", "56k 1% 0805, CC1 Rp (source, default USB power)"),
    "R6": ("Device:R", "56k", "Resistor_SMD:R_0805_2012Metric",
           "C17756", "0805W8F5602T5E", "56k 1% 0805, CC2 Rp (source, default USB power)"),
    "F1": ("Device:Polyfuse", "500mA", "Fuse:Fuse_1206_3216Metric",
           "C163512", "1206L050YR", "PTC 6V 0.5A hold 1A trip, 1206"),
    "C1": ("Device:C_Polarized", "100uF 16V", "Capacitor_SMD:CP_Elec_6.3x5.4",
           "C99838", "RVE1C101M0605", "100uF 16V electrolytic, D6.3 x 5.4"),
}

# net: [(ref, pin), ...]
NETS = {
    "+5V":        [("U1", "14"), ("F1", "1")],
    "VBUS_KB":    [("F1", "2"), ("C1", "1"), ("J1", "A4"), ("J1", "A9"), ("J1", "B4"), ("J1", "B9"),
                   ("R5", "2"), ("R6", "2")],
    "GND":        [("U1", "13"), ("C1", "2"), ("J1", "A1"), ("J1", "A12"), ("J1", "B1"), ("J1", "B12"),
                   ("J1", "S1"), ("R3", "2"), ("R4", "2")],
    "CC1":        [("J1", "A5"), ("R5", "1")],
    "CC2":        [("J1", "B5"), ("R6", "1")],
    "USB_DP_MCU": [("U1", "8"), ("R1", "1")],
    "USB_DM_MCU": [("U1", "9"), ("R2", "1")],
    "USB_DP":     [("R1", "2"), ("R3", "1"), ("J1", "A6"), ("J1", "B6")],
    "USB_DM":     [("R2", "2"), ("R4", "1"), ("J1", "A7"), ("J1", "B7")],
}

NO_CONNECT = [("U1", p) for p in ("1", "2", "3", "4", "5", "6", "7", "10", "11", "12")] + \
             [("J1", "A8"), ("J1", "B8")]


def pin_net(ref, pin):
    for n, pins in NETS.items():
        if (ref, pin) in pins:
            return n
    return None
