"""
Roaster Controller LITE — low-cost, low-voltage-only controller board.

No mains on this board. It takes 12 V from an external supply and drives:
- a ready-made 4-channel 12 V relay module (drum, cooling motor, eject, spare),
- a 30 A 12 V heater master relay module,
- 1-2 external DC-input SSRs (heater 1, optional heater 2),
- 12 V fans / light directly (low-side PWM).

Built for JLCPCB economic assembly: SMD parts on the top side only (LCSC part
numbers in the "LCSC" field); through-hole parts are hand-soldered.

Run:  python3 lite_design.py   (writes ../roaster-lite/*.kicad_sch)
"""
import os
from schgen import Design, Part

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "roaster-lite")

R0603 = "Resistor_SMD:R_0603_1608Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"
C1206 = "Capacitor_SMD:C_1206_3216Metric"
LED0603 = "LED_SMD:LED_0603_1608Metric"
SOD123 = "Diode_SMD:D_SOD-123"
SMA = "Diode_SMD:D_SMA"
SOT23 = "Package_TO_SOT_SMD:SOT-23"
XH2 = "Connector_JST:JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical"
TB2_35 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_PT-1,5-2-3.5-H_1x02_P3.50mm_Horizontal"
TB3_35 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_PT-1,5-3-3.5-H_1x03_P3.50mm_Horizontal"
TB2_508 = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal"
HDR = "Connector_PinHeader_2.54mm:PinHeader_1x{:02d}_P2.54mm_Vertical"

# JLCPCB / LCSC part numbers (checked against the JLCPCB parts API, 2026-12-12).
# "basic" parts have no per-order loading fee; "extended" parts cost ~$3 per unique part.
LCSC_R = {"0R": "C21189", "10R": "C22859", "33R": "C23140", "100R": "C22775", "330R": "C23138",
          "1k": "C21190", "2.2k": "C4190", "4.7k": "C23162", "5.1k": "C23186", "10k": "C25804",
          "100k": "C25803", "1M": "C22935"}
LCSC_C = {("100nF", C0603): "C14663", ("10nF", C0603): "C57112", ("1uF", C0603): "C15849",
          ("4.7uF", C0603): "C19666", ("10uF", C0805): "C15850", ("22uF", C0805): "C45783",
          ("10uF 50V", C1206): "C13585"}


def R(ref, val, a, b, fp=R0603, **k):
    return Part(ref, "Device:R", val, fp, {"1": a, "2": b}, LCSC=LCSC_R[val.split()[0]], **k)


def C(ref, val, a, b, fp=C0603, **k):
    lc = LCSC_C.get((val, fp), "")
    if lc:
        k["LCSC"] = lc
    return Part(ref, "Device:C", val, fp, {"1": a, "2": b}, **k)


def LED(ref, anode, cathode, **k):
    return Part(ref, "Device:LED", "RED", LED0603, {"A": anode, "K": cathode}, mpn="KT-0603R", LCSC="C2286", **k)


def NFET(ref, gate, drain, source="GND"):
    return Part(ref, "Transistor_FET:AO3400A", "AO3400A", SOT23, {"G": gate, "D": drain, "S": source},
                mpn="AO3400A", mfr="Alpha & Omega", LCSC="C20917")


def SS34(ref, a, k, **kw):
    return Part(ref, "Diode:SS34", "SS34", SMA, {"A": a, "K": k}, mpn="SS34", LCSC="C8678", **kw)


def D4148(ref, a, k):
    return Part(ref, "Diode:1N4148W", "1N4148W", SOD123, {"A": a, "K": k}, mpn="1N4148W", LCSC="C81598")


def TP(ref, net):
    return Part(ref, "Connector:TestPoint", net, "TestPoint:TestPoint_Pad_D1.5mm", {"1": net})


def FLAG(ref, net):
    return Part(ref, "power:PWR_FLAG", "PWR_FLAG", "", {"1": net})


def hdr(ref, value, pins, **k):
    n = len(pins)
    return Part(ref, f"Connector:Conn_01x{n:02d}_Pin", value, HDR.format(n),
                {str(i + 1): net for i, net in enumerate(pins)}, **k)


d = Design("Coffee Roaster Controller LITE", "L3", "2026-12-12", "Hottop KN-8828 retrofit",
           project="roaster-lite")

# =====================================================================================
pw = d.sheet("Power", "power.kicad_sch", "12 V input (external supply), 5 V buck, 3.3 V LDO")

pw.block("12 V input (external 12 V, >= 2.5 A supply)", [
    Part("J1", "Connector:Screw_Terminal_01x02", "12V IN", TB2_508, {"1": "+12V_IN", "2": "GND"},
         desc="12 V supply: 1 = +12 V, 2 = GND. Hand-solder."),
    Part("J2", "Connector:Barrel_Jack", "12V JACK", "Connector_BarrelJack:BarrelJack_Horizontal",
         {"1": "+12V_IN", "2": "GND"}, desc="Optional 5.5x2.1 mm jack, center +. Use J1 or J2. Hand-solder."),
    SS34("D1", "+12V_IN", "+12V", desc="Reverse-polarity protection"),
    Part("C1", "Device:C_Polarized", "220uF 25V", "Capacitor_THT:CP_Radial_D8.0mm_P3.50mm",
         {"1": "+12V", "2": "GND"}, desc="Bulk cap for fan PWM. Hand-solder."),
    C("C2", "10uF 50V", "+12V", "GND", C1206),
    FLAG("#FLG01", "+12V"), FLAG("#FLG02", "GND"),
])

pw.block("5 V buck (2 A)", [
    Part("U1", "Regulator_Switching:AP63205WU", "AP63205WU", "",
         {"IN": "+12V", "EN": "+12V", "GND": "GND", "SW": "BUCK_SW", "BST": "BUCK_BST", "FB": "+5V_BUCK"},
         mpn="AP63205WU-7", mfr="Diodes Inc", LCSC="C2071056"),
    C("C3", "10uF 50V", "+12V", "GND", C1206), C("C4", "100nF", "BUCK_BST", "BUCK_SW"),
    Part("L1", "Device:L", "4.7uH", "Inductor_SMD:L_Sunlord_SWPA4030S", {"1": "BUCK_SW", "2": "+5V_BUCK"},
         mpn="SWPA4030S4R7MT", mfr="Sunlord", LCSC="C57269"),
    C("C5", "22uF", "+5V_BUCK", "GND", C0805), C("C6", "22uF", "+5V_BUCK", "GND", C0805),
])

pw.block("5 V OR-ing (12 V supply or USB) + 3.3 V LDO", [
    SS34("D2", "+5V_BUCK", "+5V"),
    SS34("D3", "VBUS", "+5V", desc="USB can power the logic for programming"),
    C("C7", "22uF", "+5V", "GND", C0805),
    Part("U2", "Regulator_Linear:AMS1117-3.3", "AMS1117-3.3", "Package_TO_SOT_SMD:SOT-223-3_TabPin2",
         {"VI": "+5V", "VO": "+3V3", "GND": "GND"}, mpn="AMS1117-3.3", LCSC="C6186"),
    C("C8", "10uF", "+5V", "GND", C0805), C("C9", "22uF", "+3V3", "GND", C0805), C("C10", "100nF", "+3V3", "GND"),
    R("R1", "1k", "+3V3", "LED_PWR"), LED("D4", "LED_PWR", "GND"),
    FLAG("#FLG03", "+5V"),
])

pw.block("Test points + mounting", [
    TP("TP1", "+12V"), TP("TP2", "+5V"), TP("TP3", "+3V3"), TP("TP4", "GND"),
    *[Part(f"H{i}", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {}) for i in range(1, 5)],
])

# =====================================================================================
mcu = d.sheet("MCU", "mcu.kicad_sch", "ESP32-S3 module, USB-C, reset/boot, UART")

mcu.block("ESP32-S3-WROOM-1-N16R8", [
    Part("U3", "RF_Module:ESP32-S3-WROOM-1", "ESP32-S3-WROOM-1-N16R8", "", {
        "3V3": "+3V3", "GND": "GND", "EN": "ESP_EN",
        "IO0": "BOOT", "IO1": "I2C_SDA", "IO2": "I2C_SCL", "IO3": "HEAT_ISENSE",
        "IO4": "HEAT1_CMD", "IO5": "DRUM_CMD", "IO6": "COOLM_CMD", "IO7": "EJECT_CMD",
        "IO8": "CTP_INT", "IO9": "TFT_DC", "IO10": "TFT_CS", "IO11": "SPI_MOSI",
        "IO12": "SPI_SCK", "IO13": "SPI_MISO", "IO14": "TFT_RST",
        "IO15": "FAN_EXH_PWM", "IO16": "FAN_COOL_PWM", "IO17": "LIGHT_PWM", "IO18": "ENC_A",
        "USB_D-": "USB_DN", "USB_D+": "USB_DP", "IO21": "TFT_BL",
        "IO35": "NC", "IO36": "NC", "IO37": "NC",
        "IO38": "ENC_B", "IO39": "HEAT2_CMD", "IO40": "MASTER_CMD", "IO41": "TC_CS", "IO42": "CONV_PWM",
        "RXD0": "I2S_BCLK", "TXD0": "I2S_DIN", "IO45": "I2S_LRCLK", "IO46": "STIR_PWM", "IO47": "IOX_INT", "IO48": "DRUMDC_PWM",
    }, mpn="ESP32-S3-WROOM-1-N16R8", mfr="Espressif", LCSC="C2913202",
        desc="16 MB flash, 8 MB octal PSRAM (IO35-37 used internally)"),
    C("C11", "22uF", "+3V3", "GND", C0805), C("C12", "100nF", "+3V3", "GND"),
], note="Antenna at the board edge, no copper under it.\n"
        "Straps: IO0 pull-up (boot button), IO45 pulled low by R95, IO46 by its MOSFET gate resistor.\n"
        "IO43/IO44 (UART0) carry I2S audio; the console runs over USB.")

mcu.block("Reset + boot", [
    R("R2", "10k", "+3V3", "ESP_EN"), C("C13", "1uF", "ESP_EN", "GND"),
    Part("SW1", "Switch:SW_Push", "RESET", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
         {"1": "ESP_EN", "2": "GND"}, mpn="TS-1187A-B-A-B", LCSC="C318884"),
    R("R3", "10k", "+3V3", "BOOT"),
    Part("SW2", "Switch:SW_Push", "BOOT", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
         {"1": "BOOT", "2": "GND"}, mpn="TS-1187A-B-A-B", LCSC="C318884"),
])

mcu.block("USB-C (power + native USB)", [
    Part("J3", "Connector:USB_C_Receptacle_USB2.0_16P", "USB-C",
         "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12",
         {"VBUS": "VBUS", "GND": "GND", "SHIELD": "GND", "CC1": "USB_CC1", "CC2": "USB_CC2",
          "D+": "USB_DP", "D-": "USB_DN", "SBU1": "NC", "SBU2": "NC"},
         mpn="TYPE-C-31-M-12", mfr="HRO", LCSC="C165948"),
    R("R4", "5.1k", "USB_CC1", "GND"), R("R5", "5.1k", "USB_CC2", "GND"),
    C("C14", "4.7uF", "VBUS", "GND"),
    FLAG("#FLG04", "VBUS"),
])

# =====================================================================================
sn = d.sheet("Sensors", "sensors.kicad_sch", "Thermocouples (ADS1118 + MCP9600), heater current (CT), expansion")

tc_parts = [
    Part("U4", "Analog_ADC:ADS1118IDGS", "ADS1118IDGSR", "Package_SO:TSSOP-10_3x3mm_P0.5mm", {
        "SCLK": "SPI_SCK", "~{CS}": "TC_CS", "GND": "GND", "AIN0": "BT_P", "AIN1": "BT_N",
        "AIN2": "ET_P", "AIN3": "ET_N", "VDD": "+3V3", "DOUT/~{DRDY}": "SPI_MISO", "DIN": "SPI_MOSI"},
        mpn="ADS1118IDGSR", mfr="Texas Instruments", LCSC="C55347",
        desc="16-bit ADC, 2 differential inputs, internal temp sensor = cold junction"),
    C("C15", "100nF", "+3V3", "GND"),
    R("R6", "10k", "+3V3", "TC_CS", desc="Keeps the ADC deselected during reset"),
]
for i, (tag, j, p, n) in enumerate((("BT", "J5", "BT_P", "BT_N"), ("ET", "J6", "ET_P", "ET_N"))):
    b = 7 + i * 4
    tc_parts += [
        Part(j, "Connector:Screw_Terminal_01x02", f"TC_{tag}", TB2_35, {"1": f"{tag}_PI", "2": f"{tag}_NI"},
             desc=f"{tag} probe: 1 = K+ (yellow, US), 2 = K- (red, US). Hand-solder."),
        R(f"R{b}", "100R", f"{tag}_PI", p), R(f"R{b + 1}", "100R", f"{tag}_NI", n),
        C(f"C{16 + i}", "10nF", p, n, desc="Differential filter"),
        R(f"R{b + 2}", "1M", "+3V3", p, desc="Open-probe detect + common-mode bias"),
        R(f"R{b + 3}", "1M", n, "GND"),
    ]
sn.block("Thermocouples BT (bean) + ET (air), K-type, ungrounded probes", tc_parts,
         note="AIN0/1 = BT, AIN2/3 = ET, PGA +-0.256 V. Cold junction: ADS1118 internal sensor (place next to J5/J6).\n"
              "Open probe -> input goes to full scale. Firmware converts with the NIST K-type table.")

sn.block("Bean probe 2 — MCP9600 thermocouple-to-I2C (0x60), optional", [
    Part("U6", "Sensor_Temperature:MCP96xx01x-x-MX", "MCP9600-E/MX", "", {
        "V_{IN}+": "B2_P", "V_{IN}-": "B2_N", "V_{DD}": "+3V3", "GND": "GND", "ADDR": "GND",
        "SCL": "I2C_SCL", "SDA": "I2C_SDA", "V_{SENSE}": "NC", "SC_Alert": "NC", "OC_Alert": "NC",
        "Alert_1": "NC", "Alert_2": "NC", "Alert_3": "NC", "Alert_4": "NC"},
        mpn="MCP9600-E/MX", mfr="Microchip", LCSC="C220851",
        desc="Thermocouple EMF to C, own cold-junction sensor. Firmware detects it at boot. DNP to save ~$9."),
    C("C24", "100nF", "+3V3", "GND"),
    Part("J18", "Connector:Screw_Terminal_01x02", "TC_B2", TB2_35, {"1": "B2_PI", "2": "B2_NI"},
         desc="Bean probe 2: 1 = K+ (yellow, US), 2 = K- (red, US). Hand-solder."),
    R("R91", "100R", "B2_PI", "B2_P"), R("R92", "100R", "B2_NI", "B2_N"),
    C("C25", "100nF", "B2_P", "B2_N", desc="Differential filter (datasheet fig. 6-9)"),
    R("R93", "1M", "+3V3", "B2_P", desc="Open-probe detect"), R("R94", "1M", "B2_N", "GND"),
], note="Second bean probe for averaging or side-by-side display. Place U6 next to J18 (cold junction).")

sn.block("Heater current sense — external clip-on CT", [
    Part("J8", "Connector:Conn_01x02_Pin", "CT IN", XH2, {"1": "CT_SIG", "2": "CT_BIAS"},
         desc="Clip-on CT around ONE heater wire, e.g. YHDC SCT-013-020 (20 A : 1 V). Hand-solder."),
    R("R15", "100R", "CT_SIG", "CT_BIAS", dnp=True, desc="Burden: fit only for a current-output CT"),
    R("R16", "10k", "+3V3", "CT_BIAS"), R("R17", "10k", "CT_BIAS", "GND"),
    C("C18", "10uF", "CT_BIAS", "GND", C0805),
    R("R18", "1k", "CT_SIG", "HEAT_ISENSE"), C("C19", "10nF", "HEAT_ISENSE", "GND"),
], note="Biased at 1.65 V, read by IO3 (ADC1). Firmware: sample >= 2 kHz, compute RMS.")

sn.block("I2C pull-ups + expansion", [
    R("R19", "4.7k", "+3V3", "I2C_SDA"), R("R20", "4.7k", "+3V3", "I2C_SCL"),
    hdr("J7", "I2C EXP", ["+5V", "+3V3", "GND", "I2C_SDA", "I2C_SCL", "GND"],
        desc="I2C expansion (e.g. a third MCP9600 breakout at 0x61-0x67). Optional."),
])

# =====================================================================================
ot = d.sheet("Outputs", "outputs.kicad_sch", "Open-drain outputs to relay modules and SSRs")

relay_parts = []
chans = [("DRUM", "DRUM_CMD"), ("COOLM", "COOLM_CMD"), ("EJECT", "EJECT_CMD"), ("AUXAC", "AUXAC_CMD"),
         ("MASTER", "MASTER_CMD")]
q, r, dd = 1, 21, 5
for tag, cmd in chans:
    relay_parts += [R(f"R{r}", "100R", cmd, f"{tag}_G"), R(f"R{r + 1}", "100k", f"{tag}_G", "GND"),
                    NFET(f"Q{q}", f"{tag}_G", f"{tag}_OUT"), D4148(f"D{dd}", f"{tag}_OUT", "+12V")]
    q, r, dd = q + 1, r + 2, dd + 1
relay_parts += [
    hdr("J9", "RELAY 4CH", ["RELAY_VCC", "GND", "DRUM_OUT", "COOLM_OUT", "EJECT_OUT", "AUXAC_OUT"],
        desc="To a 4-channel LOW-LEVEL-trigger relay module (5 V by default, 12 V with JP1): VCC, GND, IN1..IN4. Hand-solder."),
    Part("JP1", "Jumper:SolderJumper_3_Bridged12", "RELAY VCC 5V|12V",
         "Jumper:SolderJumper-3_P1.3mm_Bridged12_RoundedPad1.0x1.5mm", {"1": "+5V", "2": "RELAY_VCC", "3": "+12V"},
         desc="Relay-module supply on J9 pin 1. Default 1-2 = +5 V (5 V module). For a 12 V module: cut 1-2, bridge 2-3."),
    hdr("J10", "MASTER RLY", ["+12V", "GND", "MASTER_OUT"],
        desc="To a 12 V 30 A relay module (low-level trigger): DC+, DC-, IN. Hand-solder."),
]
ot.block("Relay-module drivers (open drain, active = pulled low)", relay_parts,
         note="Outputs sink to GND when on; off = open, so the module's own pull-up keeps the relay off.\n"
              "All gates are pulled low at reset. Diodes allow a bare 12 V relay coil instead of a module.\n"
              "J9 power: JP1 selects 5 V (default, 5 V module, ~300 mA for 4 coils) or 12 V (12 V module).\n"
              "AUXAC is driven by TCA9555 P17. MASTER cuts the heater supply (in series with the SSRs).")

heat = []
q0, r0 = q, r
for n, cmd in ((1, "HEAT1_CMD"), (2, "HEAT2_CMD")):
    heat += [R(f"R{r}", "100R", cmd, f"HEAT{n}_G"), R(f"R{r + 1}", "100k", f"HEAT{n}_G", "GND"),
             NFET(f"Q{q}", f"HEAT{n}_G", f"HEAT{n}_OUT", "HEAT_ILK"),
             D4148(f"D{dd}", f"HEAT{n}_OUT", "+12V"),
             R(f"R{r + 2}", "2.2k", "+12V", f"HEAT{n}_LED"), LED(f"D{dd + 1}", f"HEAT{n}_LED", f"HEAT{n}_OUT")]
    q, r, dd = q + 1, r + 3, dd + 2
heat += [R(f"R{r}", "100R", "DRUM_CMD", "ILK_G"), R(f"R{r + 1}", "100k", "ILK_G", "GND"),
         NFET(f"Q{q}", "ILK_G", "HEAT_ILK", "GND"),
         Part("J11", "Connector:Screw_Terminal_01x03", "SSR", TB3_35,
              {"1": "+12V", "2": "HEAT1_OUT", "3": "HEAT2_OUT"},
              desc="SSR inputs: both SSR (+) to pin 1; SSR1 (-) to pin 2; SSR2 (-) to pin 3. Hand-solder.")]
r, q = r + 2, q + 1
ot.block("Heater SSR drivers — interlocked with the drum", heat,
         note="HEAT1/HEAT2 sink through Q(ILK), which only conducts while DRUM_CMD is high:\n"
              "no heat unless the drum is commanded on. Use DC-input (3-32 V) zero-cross SSRs, e.g. SSR-40DA.")

dc = []
for n, (tag, pwm, j) in enumerate((("EXH", "FAN_EXH_PWM", "J12"), ("COOL", "FAN_COOL_PWM", "J13"),
                                   ("LIGHT", "LIGHT_PWM", "J14"))):
    dc += [R(f"R{r}", "100R", pwm, f"{tag}_G"), R(f"R{r + 1}", "100k", f"{tag}_G", "GND"),
           NFET(f"Q{q}", f"{tag}_G", f"{tag}_N"), SS34(f"D{dd}", f"{tag}_N", "+12V"),
           Part(j, "Connector:Conn_01x02_Pin", tag, XH2, {"1": "+12V", "2": f"{tag}_N"}, desc="Hand-solder.")]
    r, q, dd = r + 2, q + 1, dd + 1
dcs = d.sheet("DC Outputs", "outputs_dc.kicad_sch", "12 V PWM outputs (fans, light, motors) and speaker")
dcs.block("12 V PWM outputs: exhaust fan, cooling fan, light", dc)

ext = []
for tag, pwm, j, label in (("CONV", "CONV_PWM", "J19", "CONV FAN"), ("DRUMDC", "DRUMDC_PWM", "J20", "DRUM DC"),
                           ("STIR", "STIR_PWM", "J21", "STIR DC")):
    ext += [R(f"R{r}", "100R", pwm, f"{tag}_G"), R(f"R{r + 1}", "100k", f"{tag}_G", "GND"),
            NFET(f"Q{q}", f"{tag}_G", f"{tag}_N"), SS34(f"D{dd}", f"{tag}_N", "+12V"),
            Part(j, "Connector:Conn_01x02_Pin", label, XH2, {"1": "+12V", "2": f"{tag}_N"}, desc="Hand-solder.")]
    r, q, dd = r + 2, q + 1, dd + 1
dcs.block("Optional 12 V PWM outputs: convection fan, DC drum motor, DC cooling-tray stirrer", ext,
          note="For 12 V DC motors / fans up to ~2 A each (check the 12 V supply budget).\n"
               "Firmware runs DRUM_CMD with DRUMDC so the heater interlock still works with a DC drum motor.")

dcs.block("Speaker: I2S class-D amplifier (MAX98357A), 8 ohm 3 W speaker", [
    Part("U7", "Audio:MAX98357A", "MAX98357AETE+T", "Package_DFN_QFN:TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm", {
        "DIN": "I2S_DIN", "BCLK": "I2S_BCLK", "LRCLK": "I2S_LRCLK", "GAIN_SLOT": "GND", "~{SD_MODE}": "AMP_SD",
        "VDD": "+5V", "GND": "GND", "PAD": "GND", "OUTP": "SPK_P", "OUTN": "SPK_N", "NC": "NC"},
        mpn="MAX98357AETE+T", mfr="Analog Devices", LCSC="C910544",
        desc="I2S in, filterless class D, ~1.8 W into 8 ohm at 5 V. Gain 12 dB (GAIN to GND)."),
    R("R96", "1M", "+5V", "AMP_SD", desc="SD_MODE: (L+R)/2 mono mix with the internal 100k"),
    C("C26", "10uF", "+5V", "GND", C0805), C("C27", "100nF", "+5V", "GND"),
    R("R95", "100k", "I2S_LRCLK", "GND", desc="Holds the IO45 strap low at reset"),
    Part("J22", "Connector:Conn_01x02_Pin", "SPEAKER", XH2, {"1": "SPK_P", "2": "SPK_N"},
         desc="8 ohm speaker, 3 W. Both wires float (bridge-tied load): never connect either to GND. Hand-solder."),
], note="Replaces the L2 buzzer. Beeps, alarms and short sounds come from the firmware over I2S.\n"
        "Speaker leads < 30 cm; twist them.")
r, q, dd = r + 2, q + 1, dd + 1

# =====================================================================================
ui = d.sheet("User Interface", "ui.kicad_sch", "Display, front panel (TCA9555), encoder, chaff switch")

ui.block("Display — 4.0\" ST7796S SPI TFT + FT6336U capacitive touch (LCDwiki MSP4031; MSP3521 3.5\" also fits)", [
    R(f"R{r}", "33R", "SPI_SCK", "TFT_SCK"), R(f"R{r + 1}", "33R", "SPI_MOSI", "TFT_MOSI"),
    Part("J15", "Connector:Conn_01x14_Pin", "DISPLAY", HDR.format(14), {
        "1": "+5V", "2": "GND", "3": "TFT_CS", "4": "TFT_RST", "5": "TFT_DC", "6": "TFT_MOSI",
        "7": "TFT_SCK", "8": "TFT_BL", "9": "NC", "10": "I2C_SCL", "11": "TFT_RST",
        "12": "I2C_SDA", "13": "CTP_INT", "14": "NC"},
        desc="MSP4031 / MSP3521 header order: VCC GND CS RST DC SDI SCK LED SDO CTP_SCL CTP_RST CTP_SDA CTP_INT SD_CS. SDO and SD_CS not used. Hand-solder."),
    C(f"C20", "10uF", "+5V", "GND", C0805),
    R(f"R{r + 2}", "10k", "+3V3", "CTP_INT"),
])
r += 3

pnl = [f"PNL{i}" for i in range(14)]
ui.block("I2C IO expander (0x20): 14 front-panel lines, chaff switch, AUX relay", [
    Part("U5", "Interface_Expansion:TCA9555PWR", "TCA9555PWR", "", {
        "VCC": "+3V3", "GND": "GND", "SDA": "I2C_SDA", "SCL": "I2C_SCL", "~{INT}": "IOX_INT",
        "A0": "GND", "A1": "GND", "A2": "GND",
        **{f"P0{i}": pnl[i] for i in range(7)}, "P07": "CHAFF_SW",
        **{f"P1{i}": pnl[7 + i] for i in range(7)}, "P17": "AUXAC_CMD"},
        mpn="TCA9555PWR", mfr="Texas Instruments", LCSC="C465732"),
    C("C21", "100nF", "+3V3", "GND"),
    R(f"R{r}", "10k", "+3V3", "IOX_INT"),
], note="PNL0..PNL13 are general panel lines: inputs (buttons, encoder A/B/push to GND) or LED sinks\n"
        "(LED + resistor on the panel, anode to +3V3). The firmware maps them per panel layout.")
r += 1
ui.block("Panel line + chaff pull-ups", [R(f"R{r + i}", "10k", "+3V3", n) for i, n in enumerate(pnl + ["CHAFF_SW"])])
r += len(pnl) + 1
ui.block("Knob 1 (direct GPIO): A/B filter, push switch on IO0", [
    R(f"R{r}", "10k", "+3V3", "ENC_A"), C("C22", "10nF", "ENC_A", "GND"),
    R(f"R{r + 1}", "10k", "+3V3", "ENC_B"), C("C23", "10nF", "ENC_B", "GND"),
    R(f"R{r + 2}", "100R", "ENC_SW", "BOOT", desc="Knob 1 push shares IO0 (BOOT): held at power-on = download mode"),
])
r += 3
ui.block("Front panel (2x10 IDC) + chaff switch", [
    Part("J16", "Connector_Generic:Conn_02x10_Odd_Even", "FRONT PANEL", "Connector_IDC:IDC-Header_2x10_P2.54mm_Vertical", {
        "1": "+3V3", "2": "GND", "3": "ENC_A", "4": "ENC_B", "5": "ENC_SW",
        **{str(6 + i): pnl[i] for i in range(14)}, "20": "GND"},
        desc="Panel bus: 3V3, GND, knob 1 A/B/push, PNL0-13, GND. Layout E2: see roaster-lite/README.md. Hand-solder."),
    Part("J17", "Connector:Conn_01x02_Pin", "CHAFF SW", XH2, {"1": "CHAFF_SW", "2": "GND"},
         desc="Hottop chaff-tray microswitch. Hand-solder."),
], note="Layout E2: knob 1 HEAT = ENC_A/B/SW; knob 2 AIR = PNL0/1/2; knob 3 DRUM = PNL3/4/5; knob 4 MORE = PNL6/7/8;\n"
        "START = PNL9, MARK = PNL10, STOP = PNL11; LED HEAT = PNL12, LED ALARM = PNL13 (sink).")

d.root_notes += [
    (20.32, 100, "SYSTEM OVERVIEW (LITE)", 2.5),
    (20.32, 106,
     "Low-cost controller for a Hottop KN-8828. NO MAINS ON THIS BOARD.\n"
     "Input: external 12 V >= 2.5 A supply (J1 terminal or J2 jack). AP63205 buck -> 5 V, AMS1117 -> 3.3 V. USB-C can power logic.\n"
     "Mains loads: off-board 5 V (default) or 12 V (JP1) 4-channel relay module (J9: drum, cooling motor, eject, spare)\n"
     "             + 30 A heater master relay module (J10) + 1-2 DC-input SSRs for the heater(s) (J11).\n"
     "Heater SSR drivers are interlocked in hardware with DRUM_CMD. CT clamp on J8 detects a stuck SSR / open element.\n"
     "Thermocouples: ADS1118 reads bean 1 + env (ungrounded K-type); optional MCP9600 (I2C) reads bean 2.\n"
     "DC loads: exhaust fan, cooling fan, light, + optional convection fan, DC drum, DC stirrer (12 V PWM).\n"
     "Sound: MAX98357A I2S amplifier -> 8 ohm 3 W speaker (J22).\n"
     "UI: 4.0\" ST7796S SPI TFT + FT6336U capacitive touch (J15); front panel bus J16 (knob 1 direct + 14 TCA9555 lines).", 1.27),
    (20.32, 135, "GPIO MAP (ESP32-S3)", 2.5),
    (20.32, 141,
     "IO0  BOOT / knob 1 push   IO12 SPI_SCK (TFT + ADC)   IO39 HEAT2_CMD\n"
     "IO1  I2C_SDA             IO13 SPI_MISO (ADC only)   IO40 MASTER_CMD\n"
     "IO2  I2C_SCL             IO14 TFT_RST / CTP_RST     IO41 TC_CS (ADS1118)\n"
     "IO3  HEAT_ISENSE (CT)    IO15 FAN_EXH_PWM           IO42 CONV_PWM        \n"
     "IO4  HEAT1_CMD           IO16 FAN_COOL_PWM          IO43 I2S_DIN  IO44 I2S_BCLK\n"
     "IO5  DRUM_CMD            IO17 LIGHT_PWM             IO45 I2S_LRCLK\n"
     "IO6  COOLM_CMD           IO18 ENC_A (knob 1)       IO46 STIR_PWM (strap)\n"
     "IO7  EJECT_CMD           IO19/20 USB D-/D+          IO47 IOX_INT\n"
     "IO8  CTP_INT             IO21 TFT_BL                IO48 DRUMDC_PWM      \n"
     "IO9  TFT_DC              IO38 ENC_B (knob 1)\n"
     "IO10 TFT_CS              IO35-37 reserved (PSRAM)\n"
     "IO11 SPI_MOSI            TCA9555: P00-06 + P10-16 = PNL0-13, P07 CHAFF, P17 AUXAC_CMD", 1.27),
]

if __name__ == "__main__":
    d.write(OUT)
    print("written to", os.path.abspath(OUT))
