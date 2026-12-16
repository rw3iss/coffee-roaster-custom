"""
Front panel board (layout E2) for the LITE controller: 4 rotary encoders, 3 buttons, 2 LEDs, 2x10 IDC to LITE J16.
Bare board, hand-soldered: through-hole parts on the front, 1206 passives and the IDC header on the back.

Run:  python3 panel_design.py   (writes ../roaster-panel/*.kicad_sch)
"""
import os
from schgen import Design, Part

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "roaster-panel")

ENC = "Rotary_Encoder:RotaryEncoder_Alps_EC11E-Switch_Vertical_H20mm"
SW12 = "Button_Switch_THT:SW_PUSH-12mm"
LED5 = "LED_THT:LED_D5.0mm"
R1206 = "Resistor_SMD:R_1206_3216Metric"
C1206 = "Capacitor_SMD:C_1206_3216Metric"

d = Design("Roaster Front Panel (E2)", "P1", "2026-12-12", "Hottop KN-8828 retrofit", project="roaster-panel")
s = d.sheet("Panel", "panel.kicad_sch", "Knobs, buttons, LEDs, connector to the LITE board (J16)")

pnl = [f"PNL{i}" for i in range(14)]
s.block("Connector to the LITE board J16 (2x10 IDC ribbon, same pin numbers)", [
    Part("J1", "Connector_Generic:Conn_02x10_Odd_Even", "TO LITE J16", "Connector_IDC:IDC-Header_2x10_P2.54mm_Vertical", {
        "1": "+3V3", "2": "GND", "3": "ENC_A", "4": "ENC_B", "5": "ENC_SW",
        **{str(6 + i): pnl[i] for i in range(14)}, "20": "GND"},
        desc="Back side. 2x10 IDC ribbon, pin 1 to pin 1. Pull-ups are on the LITE board."),
    Part("#FLG01", "power:PWR_FLAG", "PWR_FLAG", "", {"1": "+3V3"}),
    Part("#FLG02", "power:PWR_FLAG", "PWR_FLAG", "", {"1": "GND"}),
])

knobs = [("ENC1", "HEAT", "ENC_A", "ENC_B", "ENC_SW"), ("ENC2", "AIR", "PNL0", "PNL1", "PNL2"),
         ("ENC3", "DRUM", "PNL3", "PNL4", "PNL5"), ("ENC4", "MORE", "PNL6", "PNL7", "PNL8")]
enc_parts = []
for ref, label, a, b, sw in knobs:
    enc_parts.append(Part(ref, "Device:RotaryEncoder_Switch", label, ENC,
                          {"A": a, "B": b, "C": "GND", "S1": sw, "S2": "GND"},
                          mpn="EC11E18244A5", mfr="Alps (or any EC11 with push switch, 20 mm shaft)",
                          desc=f"Knob {label}. Front side."))
s.block("Knobs (EC11 with push switch): 1 HEAT, 2 AIR, 3 DRUM, 4 MORE", enc_parts,
        note="Knob 1 is read by ESP32 GPIOs (filtered on the LITE board). Knobs 2-4 go to the TCA9555 lines.")

caps = []
for i, n in enumerate(["PNL0", "PNL1", "PNL3", "PNL4", "PNL6", "PNL7"]):
    caps.append(Part(f"C{i + 1}", "Device:C", "10nF", C1206, {"1": n, "2": "GND"}, desc="Knob A/B filter. Back side."))
s.block("Knob 2-4 A/B filters", caps)

s.block("Buttons (12 mm tactile, round caps)", [
    Part("SW1", "Switch:SW_Push", "START", SW12, {"1": "PNL9", "2": "GND"}, desc="Green cap. Front side."),
    Part("SW2", "Switch:SW_Push", "MARK", SW12, {"1": "PNL10", "2": "GND"}, desc="Blue cap. Front side."),
    Part("SW3", "Switch:SW_Push", "STOP", SW12, {"1": "PNL11", "2": "GND"}, desc="Red cap (largest). Front side."),
])

s.block("LEDs (5 mm), sunk by the TCA9555 (line low = on)", [
    Part("R1", "Device:R", "330R", R1206, {"1": "+3V3", "2": "LED_HEAT_A"}, desc="Back side."),
    Part("D1", "Device:LED", "HEAT (orange)", LED5, {"A": "LED_HEAT_A", "K": "PNL12"}, desc="Front side."),
    Part("R2", "Device:R", "330R", R1206, {"1": "+3V3", "2": "LED_ALARM_A"}, desc="Back side."),
    Part("D2", "Device:LED", "ALARM (red)", LED5, {"A": "LED_ALARM_A", "K": "PNL13"}, desc="Front side."),
    Part("C7", "Device:C", "100nF", C1206, {"1": "+3V3", "2": "GND"}, desc="Back side."),
])

s.block("Mounting", [Part(f"H{i}", "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {})
                     for i in range(1, 5)])

d.root_notes += [
    (20.32, 100, "FRONT PANEL E2", 2.5),
    (20.32, 106,
     "Sits behind the roaster's faceplate. The display module (LCDwiki MSP4031, 108 x 60.9 mm) sits in the board's window\n"
     "and keeps its own 14-wire cable to LITE J15. USB-C: a panel-mount USB-C extension through the slot, to LITE J3.\n"
     "J1 (back) -> 2x10 ribbon -> LITE J16. All parts hand-soldered; no assembly needed.\n"
     "Faceplate cut-outs: roaster-panel/faceplate-template.svg (1:1).", 1.27),
]

if __name__ == "__main__":
    d.write(OUT)
    print("written to", os.path.abspath(OUT))
