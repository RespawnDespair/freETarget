#include "fet_link.h"
#include "app.h"
#include "../core/fet_protocol.h"
#include <Arduino.h>
#include <WiFi.h>
#include <lwip/sockets.h>

static NetworkServer server(1090, 2);
static struct { NetworkClient client; Framer framer; } apps[2];
#ifndef PLAYBACK
static Framer serial_framer;
#endif

// An app that does not read must not hold up the target.
static void send_to(NetworkClient& c, const std::string& line)
{
  if ( c.connected() && (send(c.fd(), line.data(), line.size(), MSG_DONTWAIT) != (int)line.size()) )
  {
    c.stop();
  }
}

static std::string answer(const std::string& message)
{
  if ( !fet_only_reads(message) )       // writing to flash next to a measuring core 1 takes seconds
  {
    Pause pause;
    return target->fet(message);
  }
  Lock lock;
  return target->fet(message);
}

void fet_link_begin()
{
  server.begin();
  server.setNoDelay(true);
}

void fet_link_poll()
{
  char data[256];
  if ( server.hasClient() )
  {
    NetworkClient fresh = server.accept();
    for (auto& a : apps)
    {
      if ( !a.client.connected() )
      {
        a.client = fresh;
        a.framer = Framer();
        fresh = NetworkClient();
        break;
      }
    }
    fresh.stop();
  }
  for (auto& a : apps)
  {
    int n = a.client.connected() ? a.client.available() : 0;
    if ( n > 0 )
    {
      n = a.client.read((uint8_t*)data, n < (int)sizeof(data) ? n : sizeof(data));
      for (const std::string& m : a.framer.feed(data, n > 0 ? n : 0))
      {
        std::string s = answer(m);
        if ( !s.empty() )
        {
          send_to(a.client, s + "\r\n");
        }
      }
    }
  }
#ifndef PLAYBACK                        // there the serial port carries recordings
  size_t n = 0;
  while ( (n != sizeof(data)) && (Serial.available() > 0) )
  {
    data[n++] = (char)Serial.read();
  }
  for (const std::string& m : serial_framer.feed(data, n))
  {
    std::string s = answer(m);
    if ( !s.empty() )
    {
      Serial.println(s.c_str());
    }
  }
#endif
}

void fet_link_send(const std::string& message)
{
  for (auto& a : apps)
  {
    send_to(a.client, message + "\r\n");
  }
#ifndef PLAYBACK
  Serial.println(message.c_str());
#endif
}
