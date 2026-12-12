"""
Roaster Controller — Rev A schematic source.

Run:  python3 roaster_design.py   (writes ../roaster-controller/*.kicad_sch)
After the first generation the KiCad files are the source of truth; this
script is kept to document intent and to allow a clean re-generation.
"""
import os
import sys
from schgen import Design, Part

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "roaster-controller")

# ------------------------------------------------------------------ footprints
R0603 = "Resistor_SMD:R_0603_1608Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
C1206 = "Capacitor_SMD:C_1206_3216Metric"
LED0603 = "LED_SMD:LED_0603_1608Metric"
SOD123 = "Diode_SMD:D_SOD-123"
SMA = "Diode_SMD:D_SMA"
SOT23 = "Package_TO_SOT_SMD:SOT-23"
TB2_508 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal"
TB3_508 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-3-5.08_1x03_P5.08mm_Horizontal"
TB2_35 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_PT-1,5-2-3.5-H_1x02_P3.50mm_Horizontal"
XH2 = "Connector_JST:JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical"


def R(ref, val, a, b, fp=R0603, **k):
    return Part(ref, "Device:R", val, fp, {"1": a, "2": b}, **k)


def C(ref, val, a, b, fp=C0603, **k):
    return Part(ref, "Device:C", val, fp, {"1": a, "2": b}, **k)


def CP(ref, val, plus, minus, fp, **k):
    return Part(ref, "Device:C_Polarized", val, fp, {"1": plus, "2": minus}, **k)


def LED(ref, val, anode, cathode, **k):
    return Part(ref, "Device:LED", val, LED0603, {"A": anode, "K": cathode}, **k)


def NFET(ref, gate, drain, source="GND"):
    return Part(ref, "Transistor_FET:AO3400A", "AO3400A", SOT23, {"G": gate, "D": drain, "S": source},
                mpn="AO3400A", mfr="Alpha & Omega")


def TP(ref, net):
    return Part(ref, "Connector:TestPoint", net, "TestPoint:TestPoint_Pad_D1.5mm", {"1": net})


def FLAG(ref, net):
    return Part(ref, "power:PWR_FLAG", "PWR_FLAG", "", {"1": net})


d = Design("Coffee Roaster Controller", "A", "2026-12-12", "Hottop KN-8828 retrofit")

# =====================================================================================
# SHEET: POWER
# =====================================================================================
pw = d.sheet("Power", "power.kicad_sch", "Mains input, 12 V PSU, 5 V buck, 3.3 V LDO", paper="A3")

pw.block("Mains input (120 VAC) — HAZARDOUS VOLTAGE", [
    Part("J1", "Connector:Screw_Terminal_01x03", "MAINS IN", TB3_508,
         {"1": "AC_L_IN", "2": "AC_N", "3": "PE"}, mpn="1715734", mfr="Phoenix Contact",
         desc="Mains input: L, N, PE"),
    Part("F1", "Device:Fuse", "T2A 250V 5x20", "Fuse:Fuseholder_Clip-5x20mm_Keystone_3517_Inline_P23.11x6.76mm_D1.70mm_Horizontal",
         {"1": "AC_L_IN", "2": "AC_L"}, mpn="3517 (clips) + 0218002.MXP", mfr="Keystone / Littelfuse",
         desc="Board fuse: PSU + relay-switched motor/solenoid loads. Heater current does NOT pass through the PCB."),
    Part("RV1", "Device:Varistor", "150VRMS MOV", "Varistor:RV_Disc_D15.5mm_W5mm_P7.5mm",
         {"1": "AC_L", "2": "AC_N"}, mpn="V14E150P", mfr="Littelfuse",
         desc="Surge clamp. 120 VAC: 150 VRMS MOV. For 230 VAC use a 275 VRMS part (V14E275P)."),
    Part("H1", "Mechanical:MountingHole_Pad", "M3 PE bond", "MountingHole:MountingHole_3.2mm_M3_Pad_Via",
         {"1": "PE"}, desc="Bonds PE to chassis at this standoff"),
    FLAG("#FLG01", "AC_L"), FLAG("#FLG02", "AC_N"), FLAG("#FLG03", "PE"),
], note="Keep >= 6.4 mm creepage (reinforced) between any mains net and SELV.\n"
        "Mill a slot under PS1 primary/secondary gap. Heater mains is wired off-board through the SSR.")

pw.block("12 V isolated supply", [
    Part("PS1", "Converter_ACDC:IRM-20-12", "IRM-20-12", "",
         {"AC/L": "AC_L", "AC/N": "AC_N", "+Vo": "+12V", "-Vo": "GND"}, mpn="IRM-20-12", mfr="MEAN WELL",
         desc="20 W 12 V 1.67 A, reinforced isolation"),
    CP("C1", "470uF 25V", "+12V", "GND", "Capacitor_THT:CP_Radial_D8.0mm_P3.50mm",
       mpn="EEU-FR1E471", mfr="Panasonic"),
    Part("D1", "Diode:SMAJ15CA", "SMAJ15CA", SMA, {"1": "+12V", "2": "GND"}, mpn="SMAJ15CA", mfr="Littelfuse",
         desc="12 V rail TVS"),
    R("R1", "4.7k", "+12V", "LED_12V"),
    LED("D2", "GRN", "LED_12V", "GND", mpn="150060GS75000", mfr="Wurth"),
])

pw.block("5 V buck (2 A)", [
    Part("U1", "Regulator_Switching:AP63205WU", "AP63205WU", "",
         {"IN": "+12V", "EN": "+12V", "GND": "GND", "SW": "BUCK_SW", "BST": "BUCK_BST", "FB": "+5V_BUCK"},
         mpn="AP63205WU-7", mfr="Diodes Inc", desc="12 V -> 5 V, 2 A sync buck, fixed output"),
    C("C2", "10uF 25V", "+12V", "GND", C1206), C("C3", "10uF 25V", "+12V", "GND", C1206),
    C("C4", "100nF", "+12V", "GND"),
    C("C5", "100nF", "BUCK_BST", "BUCK_SW"),
    Part("L1", "Device:L", "4.7uH 3A", "Inductor_SMD:L_Bourns_SRN6045TA", {"1": "BUCK_SW", "2": "+5V_BUCK"},
         mpn="SRN6045TA-4R7M", mfr="Bourns"),
    C("C6", "22uF 10V", "+5V_BUCK", "GND", C1206), C("C7", "22uF 10V", "+5V_BUCK", "GND", C1206),
])

pw.block("5 V rail OR-ing (PSU or USB)", [
    Part("D3", "Diode:SS34", "SS34", SMA, {"A": "+5V_BUCK", "K": "+5V"}, mpn="SS34", mfr="onsemi"),
    Part("D4", "Diode:SS34", "SS34", SMA, {"A": "VBUS", "K": "+5V"}, mpn="SS34", mfr="onsemi",
         desc="Lets the logic run from USB for programming without mains; blocks back-feed"),
    C("C8", "22uF 10V", "+5V", "GND", C1206),
    FLAG("#FLG06", "+5V"),
])

pw.block("3.3 V LDO (1 A)", [
    Part("U2", "Regulator_Linear:AP7361C-33E", "AP7361C-33E", "",
         {"VI": "+5V", "VO": "+3V3", "GND": "GND"}, mpn="AP7361C-33E-13", mfr="Diodes Inc",
         desc="1 A LDO, 360 mV dropout"),
    C("C9", "10uF 10V", "+5V", "GND", C0805), C("C10", "22uF 10V", "+3V3", "GND", C1206),
    C("C11", "100nF", "+3V3", "GND"),
    R("R2", "1k", "+3V3", "LED_3V3"),
    LED("D5", "GRN", "LED_3V3", "GND", mpn="150060GS75000", mfr="Wurth"),
])

pw.block("Test points + mounting", [
    TP("TP1", "+12V"), TP("TP2", "+5V"), TP("TP3", "+3V3"), TP("TP4", "GND"),
    Part("H2", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {}),
    Part("H3", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {}),
    Part("H4", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {}),
])

# =====================================================================================
# SHEET: MCU
# =====================================================================================
mcu = d.sheet("MCU", "mcu.kicad_sch", "ESP32-S3 module, USB-C, reset/boot, hardware watchdog", paper="A3")

mcu.block("ESP32-S3-WROOM-1-N16R8", [
    Part("U3", "RF_Module:ESP32-S3-WROOM-1", "ESP32-S3-WROOM-1-N16R8", "", {
        "3V3": "+3V3", "GND": "GND", "EN": "ESP_EN",
        "IO0": "BOOT", "IO1": "I2C_SDA", "IO2": "I2C_SCL", "IO3": "HEAT_ISENSE",
        "IO4": "HEAT_CMD", "IO5": "DRUM_CMD", "IO6": "COOLM_CMD", "IO7": "EJECT_CMD",
        "IO8": "CTP_INT", "IO9": "TFT_DC", "IO10": "TFT_CS", "IO11": "TFT_MOSI",
        "IO12": "TFT_SCK", "IO13": "TFT_MISO", "IO14": "TFT_RST",
        "IO15": "FAN_EXH_PWM", "IO16": "FAN_COOL_PWM", "IO17": "AUX_PWM", "IO18": "ENC_A",
        "USB_D-": "USB_DN", "USB_D+": "USB_DP", "IO21": "TFT_BL",
        "IO35": "NC", "IO36": "NC", "IO37": "NC",
        "IO38": "ENC_B", "IO39": "TC_SCK", "IO40": "TC_MISO", "IO41": "TC_CS_BT", "IO42": "TC_CS_ET",
        "RXD0": "U0RXD", "TXD0": "U0TXD", "IO45": "BUZZER", "IO46": "WDI", "IO47": "IOX_INT", "IO48": "EXP_IO48",
    }, mpn="ESP32-S3-WROOM-1-N16R8", mfr="Espressif",
        desc="IO35-37 are used by octal PSRAM; do not connect"),
    C("C12", "22uF 10V", "+3V3", "GND", C1206), C("C13", "10uF", "+3V3", "GND", C0805),
    C("C14", "100nF", "+3V3", "GND"),
], note="Keep-out: no copper under the antenna; module antenna at board edge.\n"
        "Strapping: IO0 boot (pull-up), IO45/IO46 must be LOW at reset (pull-downs on BUZZER/WDI).")

mcu.block("Reset, boot, watchdog", [
    R("R3", "10k", "+3V3", "ESP_EN"), C("C15", "1uF", "ESP_EN", "GND"),
    Part("SW1", "Switch:SW_Push", "RESET", "Button_Switch_SMD:SW_SPST_TL3342", {"1": "ESP_EN", "2": "GND"},
         mpn="TL3342F160QG", mfr="E-Switch"),
    R("R4", "10k", "+3V3", "BOOT"),
    Part("SW2", "Switch:SW_Push", "BOOT", "Button_Switch_SMD:SW_SPST_TL3342", {"1": "BOOT", "2": "GND"},
         mpn="TL3342F160QG", mfr="E-Switch"),
    Part("U4", "Power_Supervisor:TPS3823-xxDBV", "TPS3823-33", "",
         {"~{RESET}": "WDT_RST", "GND": "GND", "~{MR}": "+3V3", "WDI": "WDI", "V_{DD}": "+3V3"},
         mpn="TPS3823-33DBVR", mfr="Texas Instruments",
         desc="Supervisor + 1.6 s watchdog. Firmware must toggle WDI."),
    C("C16", "100nF", "+3V3", "GND"),
    R("R5", "10k", "WDI", "GND", desc="Holds IO46 low at reset (strap)"),
    Part("JP1", "Jumper:SolderJumper_2_Open", "WDT_EN", "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         {"A": "WDT_RST", "B": "WDT_RST_J"}, desc="Close once firmware feeds the watchdog"),
    R("R6", "1k", "WDT_RST_J", "ESP_EN", desc="Limits current if RESET button is pressed while supervisor drives high"),
])

mcu.block("USB-C (power + native USB / JTAG)", [
    Part("J2", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C",
         "Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal",
         {"VBUS": "VBUS", "GND": "GND", "SHIELD": "GND", "CC1": "USB_CC1", "CC2": "USB_CC2",
          "D+": "USB_DP", "D-": "USB_DN", "SBU1": "NC", "SBU2": "NC"},
         mpn="USB4105-GF-A", mfr="GCT"),
    R("R7", "5.1k", "USB_CC1", "GND"), R("R8", "5.1k", "USB_CC2", "GND"),
    Part("U5", "Power_Protection:USBLC6-2SC6", "USBLC6-2SC6", "",
         {"1": "USB_DP", "6": "USB_DP", "3": "USB_DN", "4": "USB_DN", "VBUS": "VBUS", "GND": "GND"},
         mpn="USBLC6-2SC6", mfr="STMicroelectronics"),
    C("C17", "4.7uF", "VBUS", "GND", C0805),
    FLAG("#FLG07", "VBUS"),
])

mcu.block("Debug UART", [
    Part("J3", "Connector:Conn_01x04_Pin", "UART0", "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
         {"1": "GND", "2": "U0TXD", "3": "U0RXD", "4": "+3V3"}, desc="GND, TX, RX, 3V3"),
])

# =====================================================================================
# SHEET: SENSORS
# =====================================================================================
sn = d.sheet("Sensors", "sensors.kicad_sch", "Thermocouples (BT/ET), I2C + expansion", paper="A3")

for i, (tag, cs) in enumerate((("BT", "TC_CS_BT"), ("ET", "TC_CS_ET"))):
    u, j = f"U{6 + i}", f"J{4 + i}"
    full = "Bean temperature" if tag == "BT" else "Environment (air) temperature"
    sn.block(f"Thermocouple {tag} — {full} (K-type)", [
        Part(j, "Connector:Screw_Terminal_01x02", f"TC_{tag}", TB2_35,
             {"1": f"TC_{tag}_P", "2": f"TC_{tag}_N"}, mpn="1984617", mfr="Phoenix Contact",
             desc=f"{tag} probe: 1 = K+ (yellow, US), 2 = K- (red, US)"),
        Part(f"FB{1 + 2 * i}", "Device:FerriteBead", "600R@100MHz", "Inductor_SMD:L_0603_1608Metric",
             {"1": f"TC_{tag}_P", "2": f"TC_{tag}_PF"}, mpn="BLM18AG601SN1D", mfr="Murata"),
        Part(f"FB{2 + 2 * i}", "Device:FerriteBead", "600R@100MHz", "Inductor_SMD:L_0603_1608Metric",
             {"1": f"TC_{tag}_N", "2": f"TC_{tag}_NF"}, mpn="BLM18AG601SN1D", mfr="Murata"),
        C(f"C{18 + 3 * i}", "10nF", f"TC_{tag}_PF", f"TC_{tag}_NF", desc="Differential filter (MAX31855 datasheet)"),
        Part(u, "Sensor_Temperature:MAX31855KASA", "MAX31855KASA+", "",
             {"T+": f"TC_{tag}_PF", "T-": f"TC_{tag}_NF", "V_{CC}": "+3V3", "GND": "GND",
              "SCK": "TC_SCK", "SO": "TC_MISO", "~{CS}": cs},
             mpn="MAX31855KASA+T", mfr="Analog Devices", desc="K-type TC to digital, 0.25 C, fault detect"),
        C(f"C{19 + 3 * i}", "100nF", "+3V3", "GND"),
        R(f"R{9 + i}", "10k", "+3V3", cs, desc="Keeps chip deselected during reset"),
    ], note="Use UNGROUNDED (isolated-junction) probes. Do not tie T- to GND.\n"
            "Place the MAX31855 next to the terminal (cold-junction) and away from heat sources.")

sn.block("I2C bus + expansion", [
    R("R11", "4.7k", "+3V3", "I2C_SDA"), R("R12", "4.7k", "+3V3", "I2C_SCL"),
    Part("J6", "Connector:Conn_01x04_Pin", "QWIIC", "Connector_JST:JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal",
         {"1": "GND", "2": "+3V3", "3": "I2C_SDA", "4": "I2C_SCL"}, mpn="SM04B-SRSS-TB", mfr="JST",
         desc="Qwiic/STEMMA-QT: smoke/VOC, IR bean temp (MLX90614), etc."),
    Part("J7", "Connector:Conn_01x08_Pin", "EXPANSION", "Connector_PinHeader_2.54mm:PinHeader_1x08_P2.54mm_Vertical",
         {"1": "+5V", "2": "+3V3", "3": "GND", "4": "GND", "5": "EXP_IO48", "6": "I2C_SDA", "7": "I2C_SCL", "8": "GND"},
         desc="Spare IO48 + I2C. A first-crack mic can use I2S/PDM over IO48 + I2C board, or USB"),
])

# =====================================================================================
# SHEET: AC OUTPUTS
# =====================================================================================
ac = d.sheet("AC Outputs", "outputs_ac.kicad_sch", "Mains loads: drum motor, cooling motor, eject", paper="A3")

relays = [("K1", "DRUM", "DRUM_CMD", "Drum motor (120 VAC)"),
          ("K2", "COOLM", "COOLM_CMD", "Cooling-tray stir motor (120 VAC)"),
          ("K3", "EJECT", "EJECT_CMD", "Eject door solenoid (120 VAC)")]
for n, (k, tag, cmd, label) in enumerate(relays):
    b = 13 + n * 4
    q = f"Q{1 + n}"
    ac.block(f"{k} — {label}", [
        R(f"R{b}", "100R", cmd, f"{tag}_G"),
        R(f"R{b + 1}", "100k", f"{tag}_G", "GND"),
        NFET(q, f"{tag}_G", f"{tag}_COIL"),
        Part(f"D{6 + n * 2}", "Diode:1N4148W", "1N4148W", SOD123, {"K": "+12V", "A": f"{tag}_COIL"},
             mpn="1N4148W-7-F", mfr="Diodes Inc"),
        R(f"R{b + 2}", "2.2k", "+12V", f"{tag}_LED"),
        LED(f"D{7 + n * 2}", "YEL", f"{tag}_LED", f"{tag}_COIL", mpn="150060YS75000", mfr="Wurth"),
        Part(k, "Relay:G5LE-1", "G5LE-1 DC12", "", {"5": "+12V", "2": f"{tag}_COIL", "1": "AC_L",
                                                     "3": f"AC_{tag}", "4": "NC"},
             mpn="G5LE-1 DC12", mfr="Omron", desc="SPDT 10 A 250 VAC, 12 V coil; NO contact used"),
        Part(f"J{8 + n}", "Connector:Screw_Terminal_01x02", f"{tag} OUT", TB2_508,
             {"1": f"AC_{tag}", "2": "AC_N"}, mpn="1715721", mfr="Phoenix Contact"),
    ])

ac.block("K4 — Spare / auxiliary mains output (5 A max)", [
    R("R63", "100R", "AUXAC_CMD", "AUXAC_G"),
    R("R64", "100k", "AUXAC_G", "GND", desc="Relay off while the TCA9555 is in reset (inputs)"),
    NFET("Q11", "AUXAC_G", "AUXAC_COIL"),
    Part("D17", "Diode:1N4148W", "1N4148W", SOD123, {"K": "+12V", "A": "AUXAC_COIL"},
         mpn="1N4148W-7-F", mfr="Diodes Inc"),
    R("R65", "2.2k", "+12V", "AUXAC_LED"),
    LED("D18", "YEL", "AUXAC_LED", "AUXAC_COIL", mpn="150060YS75000", mfr="Wurth"),
    Part("K4", "Relay:G5NB", "G5NB-1A DC12", "", {"A1": "+12V", "A2": "AUXAC_COIL", "14": "AC_L", "13": "AC_AUX"},
         mpn="G5NB-1A-E DC12", mfr="Omron", desc="SPST-NO 5 A 250 VAC, 12 V coil, 10 mm coil-contact"),
    Part("J18", "Connector:Screw_Terminal_01x02", "AUX OUT", TB2_508, {"1": "AC_AUX", "2": "AC_N"},
         mpn="1715721", mfr="Phoenix Contact"),
], note="Driven by TCA9555 P17 (no ESP32 pin). Uses: smoke filter / afterburner fan, external exhaust, 120 V lamp.\n"
        "Shares F1 (T2A) with K1-K3: keep all four loads below 2 A total.")

ht = d.sheet("Heater", "heater.kicad_sch", "Heater: zero-cross triac, own fuse, drum interlock", paper="A3")

ht.block("Heater — on-board zero-cross triac, interlocked with drum — HAZARDOUS VOLTAGE", [
    R("R25", "100R", "HEAT_CMD", "HEAT_G"), R("R26", "100k", "HEAT_G", "GND"),
    NFET("Q4", "HEAT_G", "HEAT_DRV", "HEAT_ILK"),
    R("R27", "100R", "DRUM_CMD", "ILK_G"), R("R28", "100k", "ILK_G", "GND"),
    NFET("Q5", "ILK_G", "HEAT_ILK", "GND"),
    Part("JP2", "Jumper:SolderJumper_2_Open", "ILK_BYPASS", "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm",
         {"A": "HEAT_ILK", "B": "GND"}, desc="Leave OPEN: heater only runs while drum relay is commanded"),
    R("R29", "1k", "+12V", "OPTO_A", desc="~10 mA LED current (MOC3063 IFT max 5 mA)"),
    Part("U9", "Relay_SolidState:MOC3063M", "MOC3063M", "Package_DIP:DIP-6_W7.62mm",
         {"1": "OPTO_A", "2": "HEAT_DRV", "6": "OPTO_MT2", "4": "TRIAC_G"},
         mpn="MOC3063M", mfr="onsemi", desc="Zero-cross opto-triac, 5 kV isolation"),
    R("R61", "180R 0.5W", "HEAT_L_F", "OPTO_MT2", "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal",
      desc="Opto-triac current limit (120 VAC value; 360R for 230 VAC)"),
    R("R62", "330R", "TRIAC_G", "HEAT_OUT", "Resistor_SMD:R_1206_3216Metric", desc="Gate to A1"),
    Part("F5", "Device:Fuse", "F15A 250V 5x20", "Fuse:Fuseholder_Clip-5x20mm_Littelfuse_100_Inline_P20.50x4.60mm_D1.30mm_Horizontal",
         {"1": "HEAT_L_IN", "2": "HEAT_L_F"}, mpn="01000056Z (clips) + 0216015.MXP", mfr="Littelfuse",
         desc="Heater branch fuse, 15 A ceramic"),
    Part("Q10", "Triac_Thyristor:BTA16-600BW", "BTA24-600BWRG", "Package_TO_SOT_THT:TO-220-3_Vertical",
         {"A2": "HEAT_L_F", "A1": "HEAT_OUT", "G": "TRIAC_G"}, mpn="BTA24-600BWRG", mfr="STMicroelectronics",
         desc="25 A snubberless triac, insulated tab (TO-220AB), ~10 W at 11 A. At board edge: bolt tab to a <= 3.5 K/W heatsink/bracket"),
    Part("J11", "Connector:Screw_Terminal_01x02", "HEATER", TB2_508, {"1": "HEAT_OUT", "2": "HEAT_L_IN"},
         mpn="1715721", mfr="Phoenix Contact", desc="1 = to heater, 2 = L from thermal cut-off (17.5 A rated)"),
    R("R30", "2.2k", "+12V", "HEAT_LED"),
    LED("D12", "RED", "HEAT_LED", "HEAT_DRV", mpn="150060RS75000", mfr="Wurth"),
], note="Off-board heater wiring (14 AWG, 105 C):  MAINS L -> Hottop thermal cut-off -> J11.2 ... J11.1 -> heater -> MAINS N.\n"
        "Heater current (~11 A) flows only J11.2 -> F5 -> Q10 -> J11.1: 3 mm traces (mask opened, tin or add bus wire), >= 3 mm to SELV.\n"
        "Q10 sits on the board edge; bolt its insulated tab (thermal pad) to an aluminum bracket or the chassis, <= 3.5 K/W, bracket to PE.\n"
        "Resistive load: no snubber needed (BW type).\n"
        "Heater path is hardware-gated: Q4 (HEAT_CMD) in series with Q5 (DRUM_CMD); all gates pulled low at reset.")

ht.block("Heater current sense — external clip-on CT (isolated)", [
    Part("J19", "Connector:Conn_01x02_Pin", "CT IN", XH2, {"1": "CT_SIG", "2": "CT_BIAS"},
         mpn="B2B-XH-A(LF)(SN)", mfr="JST", desc="Clip-on CT around ONE heater wire, e.g. YHDC SCT-013-020 (20 A : 1 V)"),
    R("R66", "100R", "CT_SIG", "CT_BIAS", dnp=True, desc="Burden: fit only for a current-output CT (e.g. 1000:1 -> 100R = 1.1 V at 11 A)"),
    R("R67", "10k", "+3V3", "CT_BIAS"), R("R68", "10k", "CT_BIAS", "GND"),
    C("C34", "10uF", "CT_BIAS", "GND", C0805),
    R("R69", "1k", "CT_SIG", "HEAT_ISENSE"), C("C35", "10nF", "HEAT_ISENSE", "GND"),
    Part("D19", "Diode:BAT54S", "BAT54S", SOT23, {"A": "GND", "K": "+3V3", "COM": "HEAT_ISENSE"},
         mpn="BAT54S", mfr="Nexperia", desc="Clamps the ADC input"),
], note="CT output is biased at 1.65 V and read by IO3 (ADC1_CH2). Firmware: sample at >= 2 kHz, compute RMS.\n"
        "Alarm if current flows while HEAT_CMD is off (shorted triac) or no current while on (open element).")

# =====================================================================================
# SHEET: DC OUTPUTS
# =====================================================================================
dc = d.sheet("DC Outputs", "outputs_dc.kicad_sch", "12 V PWM outputs: exhaust fan, cooling fan, chamber light; buzzer", paper="A3")

dc_outs = [("EXH", "FAN_EXH_PWM", "Exhaust / main fan (12 V PWM)", "J12"),
           ("COOL", "FAN_COOL_PWM", "Cooling-tray fan (12 V PWM)", "J13"),
           ("AUX", "AUX_PWM", "Chamber light / aux (12 V PWM)", "J14")]
for n, (tag, pwm, label, j) in enumerate(dc_outs):
    b = 31 + n * 2
    dc.block(label, [
        Part(f"F{2 + n}", "Device:Polyfuse", "1.1A 33V", "Fuse:Fuse_1812_4532Metric",
             {"1": "+12V", "2": f"{tag}_P"}, mpn="1812L110/33DR", mfr="Littelfuse"),
        R(f"R{b}", "100R", pwm, f"{tag}_G"), R(f"R{b + 1}", "100k", f"{tag}_G", "GND"),
        NFET(f"Q{6 + n}", f"{tag}_G", f"{tag}_N"),
        Part(f"D{13 + n}", "Diode:SS34", "SS34", SMA, {"K": f"{tag}_P", "A": f"{tag}_N"}, mpn="SS34", mfr="onsemi"),
        Part(j, "Connector:Conn_01x02_Pin", tag, XH2, {"1": f"{tag}_P", "2": f"{tag}_N"},
             mpn="B2B-XH-A(LF)(SN)", mfr="JST"),
    ])

dc.block("Buzzer", [
    R("R37", "100R", "BUZZER", "BUZ_G"), R("R38", "100k", "BUZ_G", "GND", desc="Also holds IO45 low at reset (strap)"),
    NFET("Q9", "BUZ_G", "BUZ_N"),
    R("R39", "0R", "+5V", "BUZ_P", C0805.replace("Capacitor", "Resistor").replace("C_0805", "R_0805"), desc="Volume trim; CMT-8504 is rated 5 V"),
    Part("BZ1", "Device:Buzzer", "CMT-8504-100-SMT", "Buzzer_Beeper:MagneticBuzzer_CUI_CMT-8504-100-SMT",
         {"+": "BUZ_P", "-": "BUZ_N"}, mpn="CMT-8504-100-SMT-TR", mfr="CUI Devices", desc="Magnetic transducer, PWM ~4 kHz"),
    Part("D16", "Diode:1N4148W", "1N4148W", SOD123, {"K": "BUZ_P", "A": "BUZ_N"}, mpn="1N4148W-7-F", mfr="Diodes Inc"),
])

# =====================================================================================
# SHEET: USER INTERFACE
# =====================================================================================
ui = d.sheet("User Interface", "ui.kicad_sch", "TFT display, front-panel buttons/LEDs (I2C expander), encoder, chaff switch", paper="A3")

ui.block("Display — 3.5\" 480x320 SPI TFT (ST7796S) with capacitive touch (FT6336U)", [
    R("R40", "33R", "TFT_SCK", "TFT_SCK_J"), R("R41", "33R", "TFT_MOSI", "TFT_MOSI_J"),
    Part("J15", "Connector:Conn_01x14_Pin", "DISPLAY", "Connector_PinHeader_2.54mm:PinHeader_1x14_P2.54mm_Vertical", {
        "1": "+5V", "2": "GND", "3": "TFT_CS", "4": "TFT_RST", "5": "TFT_DC", "6": "TFT_MOSI_J",
        "7": "TFT_SCK_J", "8": "TFT_BL", "9": "TFT_MISO", "10": "I2C_SCL", "11": "TFT_RST",
        "12": "I2C_SDA", "13": "CTP_INT", "14": "NC"},
        desc="Matches LCDwiki MSP3521 header order; verify against the purchased module"),
    C("C30", "10uF", "+5V", "GND", C0805),
    R("R42", "10k", "+3V3", "CTP_INT"),
], note="Pin 1 VCC, 2 GND, 3 LCD_CS, 4 LCD_RST, 5 LCD_RS(DC), 6 SDI, 7 SCK, 8 LED(BL), 9 SDO,\n"
        "10 CTP_SCL, 11 CTP_RST, 12 CTP_SDA, 13 CTP_INT, 14 SD_CS (unused).")

btns = ["BTN_START", "BTN_HEAT", "BTN_DRUM", "BTN_FAN", "BTN_COOL", "BTN_EJECT", "ENC_SW", "CHAFF_SW"]
leds = ["LED_START", "LED_HEAT", "LED_DRUM", "LED_FAN", "LED_COOL", "LED_EJECT", "LED_ALARM"]
ui.block("I2C IO expander (addr 0x20): 8 inputs, 7 LED sinks, AUX relay", [
    Part("U8", "Interface_Expansion:TCA9555PWR", "TCA9555PWR", "", {
        "VCC": "+3V3", "GND": "GND", "SDA": "I2C_SDA", "SCL": "I2C_SCL", "~{INT}": "IOX_INT",
        "A0": "GND", "A1": "GND", "A2": "GND",
        **{f"P0{i}": n for i, n in enumerate(btns)},
        **{f"P1{i}": f"{n}_D" for i, n in enumerate(leds)}, "P17": "AUXAC_CMD"},
        mpn="TCA9555PWR", mfr="Texas Instruments"),
    C("C31", "100nF", "+3V3", "GND"),
    R("R43", "10k", "+3V3", "IOX_INT"),
])

ui.block("Input pull-ups", [R(f"R{44 + i}", "10k", "+3V3", n) for i, n in enumerate(btns)])
ui.block("Panel LED current limit (sink)", [R(f"R{52 + i}", "330R", f"{n}_D", f"{n}_K") for i, n in enumerate(leds)])

ui.block("Encoder A/B filter (to MCU)", [
    R("R59", "10k", "+3V3", "ENC_A"), C("C32", "10nF", "ENC_A", "GND"),
    R("R60", "10k", "+3V3", "ENC_B"), C("C33", "10nF", "ENC_B", "GND"),
])

ui.block("Front panel (2x10 IDC ribbon)", [
    Part("J16", "Connector_Generic:Conn_02x10_Odd_Even", "FRONT PANEL", "Connector_IDC:IDC-Header_2x10_P2.54mm_Vertical", {
        "1": "+3V3", "2": "GND", "3": "BTN_START", "4": "BTN_HEAT", "5": "BTN_DRUM", "6": "BTN_FAN",
        "7": "BTN_COOL", "8": "BTN_EJECT", "9": "ENC_A", "10": "ENC_B", "11": "ENC_SW", "12": "GND",
        "13": "LED_START_K", "14": "LED_HEAT_K", "15": "LED_DRUM_K", "16": "LED_FAN_K",
        "17": "LED_COOL_K", "18": "LED_EJECT_K", "19": "LED_ALARM_K", "20": "+3V3"},
        mpn="61202021621", mfr="Wurth",
        desc="Buttons/encoder switch to GND; panel LED anodes to +3V3"),
    Part("J17", "Connector:Conn_01x02_Pin", "CHAFF SW", XH2, {"1": "CHAFF_SW", "2": "GND"},
         mpn="B2B-XH-A(LF)(SN)", mfr="JST", desc="Hottop chaff-tray microswitch (closed = tray in)"),
], note="Panel board (separate): 6 tact buttons, EC11 encoder with push, 7 LEDs.\n"
        "Button/encoder common = GND. LED anodes = +3V3, cathodes = LED_x_K.")

# ------------------------------------------------------------------ root notes
d.root_notes += [
    (20.32, 100, "SYSTEM OVERVIEW", 2.5),
    (20.32, 106,
     "Controller for a Hottop KN-8828 drum roaster with the OEM board removed.\n"
     "MCU: ESP32-S3-WROOM-1-N16R8 (Wi-Fi + BLE for the web/BLE app, native USB, 16 MB flash, 8 MB PSRAM).\n"
     "Power: 120 VAC -> IRM-20-12 (12 V) -> AP63205 buck (5 V) -> AP7361C LDO (3.3 V). USB-C can power logic for programming.\n"
     "Mains loads: drum motor, cooling stir motor, eject solenoid via 3x G5LE relays + spare K4 (G5NB) output (fused T2A).\n"
     "Heater: on-board BTA24 triac + MOC3063 zero-cross opto, own F15A fuse; hardware-interlocked with DRUM_CMD; CT current sense.\n"
     "DC loads: exhaust fan, cooling fan, chamber light — 12 V low-side PWM with polyfuse and flyback per channel.\n"
     "Sensors: 2x MAX31855K (BT bean probe, ET air probe), Qwiic I2C, chaff-tray switch.\n"
     "UI: 3.5\" ST7796S SPI TFT + FT6336U capacitive touch; front panel via TCA9555 (6 buttons + encoder + 7 LEDs).\n"
     "Safety: TPS3823 hardware watchdog (JP1), every output gate pulled low at reset, heater/drum interlock, MOV + fuse,\n"
     "        Hottop thermal cut-off kept in series with the heater.", 1.27),
    (20.32, 140, "GPIO MAP (ESP32-S3)", 2.5),
    (20.32, 146,
     "IO0  BOOT button          IO12 TFT_SCK             IO39 TC_SCK (MAX31855)\n"
     "IO1  I2C_SDA             IO13 TFT_MISO            IO40 TC_MISO\n"
     "IO2  I2C_SCL             IO14 TFT_RST / CTP_RST   IO41 TC_CS_BT\n"
     "IO3  HEAT_ISENSE (CT)    IO15 FAN_EXH_PWM         IO42 TC_CS_ET\n"
     "IO4  HEAT_CMD (SSR)      IO16 FAN_COOL_PWM        IO43 U0TXD (debug)\n"
     "IO5  DRUM_CMD (K1)       IO17 AUX_PWM (light)     IO44 U0RXD (debug)\n"
     "IO6  COOLM_CMD (K2)      IO18 ENC_A               IO45 BUZZER (strap: low)\n"
     "IO7  EJECT_CMD (K3)      IO19 USB_D-              IO46 WDI (strap: low)\n"
     "IO8  CTP_INT             IO20 USB_D+              IO47 IOX_INT (TCA9555)\n"
     "IO9  TFT_DC              IO21 TFT_BL (PWM)        IO48 EXP_IO48 (spare)\n"
     "IO10 TFT_CS              IO35-37 reserved (PSRAM)\n"
     "IO11 TFT_MOSI            IO38 ENC_B\n"
     "I2C devices: TCA9555 0x20, FT6336U 0x38, Qwiic sensors.", 1.27),
    (230, 100, "TCA9555 MAP", 2.5),
    (230, 106,
     "P00 BTN_START   P10 LED_START\n"
     "P01 BTN_HEAT    P11 LED_HEAT\n"
     "P02 BTN_DRUM    P12 LED_DRUM\n"
     "P03 BTN_FAN     P13 LED_FAN\n"
     "P04 BTN_COOL    P14 LED_COOL\n"
     "P05 BTN_EJECT   P15 LED_EJECT\n"
     "P06 ENC_SW      P16 LED_ALARM\n"
     "P07 CHAFF_SW    P17 AUXAC_CMD (K4)", 1.27),
    (230, 140, "VERIFY BEFORE ORDERING", 2.5),
    (230, 146,
     "1. Hottop fan voltages (exhaust + cooling) are 12 VDC. If 24 V, change PS1 to IRM-20-24 and add a 12 V buck.\n"
     "2. Eject actuator is a 120 VAC solenoid (not DC).\n"
     "3. Display module header order matches J15, and its VCC accepts 5 V (MSP3521 does; else feed +3V3).\n"
     "4. Thermocouple probes are ungrounded (isolated junction).\n"
     "5. Drum motor + cooling motor + solenoid total < 2 A (F1).", 1.27),
]

if __name__ == "__main__":
    d.write(OUT)
    print("written to", os.path.abspath(OUT))
