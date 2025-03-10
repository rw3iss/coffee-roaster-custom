# Design:
-function which takes a Thermo and a Heater/PIN.
-pings for temp every second.
-keeps track of target temp

every tick:
if profile is running:
- get target temp (this frame)
- ping TempManager()

TempManager(thermo, heater);
TempManager.setTemp(temp);
TempManager.ping() {
    // get temp in X frames
    // get temp
    // get target temp
    // compare temp to lerp curve for this thermistor T...
    // if T is off (temp decreasing):
        -if target temp is higher

}