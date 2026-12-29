#include "link_task.h"
#include "app.h"
#include "measure.h"
#include "net.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>

#define EVERY_MS 250
#define PATIENCE_MS 1500
#define SEARCH_AFTER 8                  // failures in a row

static void link_task(void*)
{
  NetworkClient client;
  HTTPClient    http;
  std::string   leader, report;
  int           failed = 0;
  http.setReuse(true);
  http.setConnectTimeout(PATIENCE_MS);
  http.setTimeout(PATIENCE_MS);

  while ( true )
  {
    delay(EVERY_MS);
    if ( !net_joined() || !net_leader(leader) )
    {
      continue;
    }
    int64_t sent = uptime_ms();
    {
      Lock lock;
      report = target->link.ask(target->settings.name_text, WiFi.localIP().toString().c_str());
    }
    int code = -1;
    if ( http.begin(client, ("http://" + leader + "/api/link").c_str()) )
    {
      http.addHeader("Content-Type", "application/json");
      code = http.POST((uint8_t*)report.data(), report.size());
    }
    if ( code == 200 )
    {
      std::string answer = http.getString().c_str();
      Lock        lock;
      target->link_answer(answer, leader, sent, uptime_ms());
      measure_tag(target->session.tag());
    }
    http.end();
    failed = (code == 200) ? 0 : failed + 1;
    if ( failed == SEARCH_AFTER )
    {
      failed = 0;
      net_leader_lost();
    }
  }
}

void link_begin()
{
  if ( target->link.follows() )
  {
    xTaskCreatePinnedToCore(link_task, "link", 8192, NULL, 2, NULL, 0);
  }
}
