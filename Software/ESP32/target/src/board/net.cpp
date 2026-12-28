#include "net.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#ifdef HOME_WIFI
#include "../../wifi_test.h"
#endif

#ifndef HOME_WIFI
static void hotspot(const Settings& s)
{
  IPAddress me(192, 168, 10, 9);
  WiFi.softAPConfig(me, me, IPAddress(255, 255, 255, 0));
  WiFi.softAP(("FET-" + s.name_text).c_str(), s.wifi_pwd.empty() ? NULL : s.wifi_pwd.c_str(), 6, 0, 8);
}
#endif

void net_begin(const Settings& s)
{
  WiFi.persistent(false);             // would write to flash while measuring
#ifdef HOME_WIFI
  static_assert(sizeof(TEST_WIFI_SSID) > 1, "fill in wifi_test.h");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(TEST_WIFI_SSID, TEST_WIFI_PASSWORD);
  (void)s;
#else
  WiFi.mode(WIFI_AP);
  hotspot(s);
#endif
  WiFi.setSleep(false);
  MDNS.begin("target");
  MDNS.addService("http", "tcp", 80);
}

void net_change(const Settings& s)
{
#ifndef HOME_WIFI
  WiFi.softAPdisconnect(false);
  hotspot(s);
#else
  (void)s;
#endif
}
