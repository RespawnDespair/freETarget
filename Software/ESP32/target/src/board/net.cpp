#include "net.h"
#include "app.h"
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#ifdef HOME_WIFI
#include "../../wifi_test.h"
#endif

static Settings started;                // as it was when the network began

#ifndef HOME_WIFI
#define OWN_HOTSPOT_AFTER 15000         // ms without the leader
#define TRY_AGAIN 10000

static void hotspot(const Settings& s)
{
  IPAddress me(192, 168, 10, 9);
  WiFi.softAPConfig(me, me, IPAddress(255, 255, 255, 0));
  WiFi.softAP(("FET-" + s.name_text).c_str(), s.wifi_pwd.empty() ? NULL : s.wifi_pwd.c_str(), 6, 0, 8);
}

static void join_leader()
{
  WiFi.begin(("FET-" + started.link_to).c_str(), started.link_pwd.empty() ? NULL : started.link_pwd.c_str());
}
#endif

static void announce(const Settings& s)
{
  MDNS.addServiceTxt("http", "tcp", "name", s.name_text.c_str());
}

void net_begin(const Settings& s)
{
  started = s;
  WiFi.persistent(false);             // would write to flash while measuring
#ifdef HOME_WIFI
  static_assert(sizeof(TEST_WIFI_SSID) > 1, "fill in wifi_test.h");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(TEST_WIFI_SSID, TEST_WIFI_PASSWORD);
#else
  if ( s.link_to.empty() )
  {
    WiFi.mode(WIFI_AP);
    hotspot(s);
  }
  else
  {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);     // net_joined does that, and leaves a phone on our own hotspot in peace
    join_leader();
  }
#endif
  WiFi.setSleep(false);
  MDNS.begin(s.link_to.empty() ? "target" : "target2");
  MDNS.addService("http", "tcp", 80);
  announce(s);
}

void net_change(const Settings& s)
{
  if ( (s.link_to != started.link_to) || (s.link_pwd != started.link_pwd) )
  {
    Pause pause;                      // nothing is being saved now
    ESP.restart();
  }
  started = s;
#ifndef HOME_WIFI
  if ( WiFi.getMode() & WIFI_AP )
  {
    WiFi.softAPdisconnect(false);
    hotspot(s);
  }
#endif
  announce(s);
}

bool net_joined()
{
  bool joined = WiFi.status() == WL_CONNECTED;
#ifndef HOME_WIFI
  static uint32_t lost_at = millis(), tried_at = millis();
  if ( joined )
  {
    if ( WiFi.getMode() & WIFI_AP )   // both hotspots use the same address
    {
      WiFi.softAPdisconnect(true);
    }
    lost_at = tried_at = millis();
    return true;
  }
  if ( !(WiFi.getMode() & WIFI_AP) && (millis() - lost_at > OWN_HOTSPOT_AFTER) )
  {
    WiFi.mode(WIFI_AP_STA);
    hotspot(started);
  }
  bool visitor = (WiFi.getMode() & WIFI_AP) && (WiFi.softAPgetStationNum() > 0);       // looking for the leader would disturb it
  if ( !visitor && (millis() - tried_at > TRY_AGAIN) )
  {
    tried_at = millis();
    WiFi.disconnect();
    join_leader();
  }
#endif
  return joined;
}

static std::string known;

void net_leader_lost() { known.clear(); }

bool net_leader(std::string& address)
{
#ifndef HOME_WIFI
  address = WiFi.gatewayIP().toString().c_str();
  return true;
#else
  if ( known.empty() )
  {
    int n = MDNS.queryService("http", "tcp");
    for (int i = 0; i < n; i++)
    {
      if ( MDNS.hasTxt(i, "name") && (MDNS.txt(i, "name") == started.link_to.c_str()) )
      {
        known = MDNS.address(i).toString().c_str();
        known += (MDNS.port(i) == 80) ? "" : ":" + std::to_string(MDNS.port(i));
        break;
      }
    }
  }
  address = known;
  return !known.empty();
#endif
}
