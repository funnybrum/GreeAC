#include "PowerMonitor.h"

const char CONFIG_PAGE[] PROGMEM = R"=====(
<HTML>
	<HEAD>
      <TITLE>%s power monitor</TITLE>
	</HEAD>
  <BODY>
    <form action="/settings" method="get">
      %s<br><br>
      %s<br><br>
      %s<br><br>
      <br><br>
      <input type="submit" value="Save" style='width: 150px;'>
      &nbsp;&nbsp;&nbsp;
      <a href="/reboot">
        <button type="button" style='width: 150px;'>Restart</button>
      </a>
    </form>
  </BODY>
</HTML>
)=====";

const char GET_JSON[] PROGMEM = R"=====({
  "voltage":%.1f,
  "current":%.2f,
  "power":%.1f,
  "power_factor": %.2f,
  "energy": %.0f,
  "board_temperature": %.1f,
  "load": "%s",
  "ac": {
    "power": %s,
    "mode": %s,
    "setpoint": %s,
    "fan": %s,
    "horizontal_vane": %s,
    "vertical_vane": %s
  }
})=====";

const char HELP_TEXT[] PROGMEM = R"=====(GET /set?power=on&mode=cool&setpoint=22
Send any one setting or join several with &.

power           on, off
mode            auto, cool, dry, fan, heat
setpoint        8-30 (whole degrees Celsius)
fan             auto, low, medium-low, medium, medium-high, high
horizontal_vane default, full-swing, left, center-left, center, center-right, right
vertical_vane   default, full-swing, top, upper, middle, lower, bottom, top-swing, upper-swing, middle-swing, lower-swing, bottom-swing
)=====";
