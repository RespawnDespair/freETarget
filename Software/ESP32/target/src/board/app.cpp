#include "app.h"
#include "fet_link.h"
#include "http_api.h"
#include "link_task.h"
#include "measure.h"
#include "net.h"
#include "playback.h"
#include "../web_files.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <algorithm>
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"

#ifdef MIC_KY037
#define MICROPHONE  MIC_KY037_NAME
#define MAX_CHANGES 6000
#ifdef PLAYBACK
#define FIRST_PIN PLAYBACK_PIN
#else
#define FIRST_PIN 4
#endif
#ifdef HOME_WIFI
static const bool LOOSE_PINS = true;          // test on the desk: without microphones the inputs must not float
#else
static const bool LOOSE_PINS = false;
#endif
#else
#define MICROPHONE MIC_INMP441_NAME
#ifdef PLAYBACK
#error "Only recordings of the KY-037 can be played: build with MIC_KY037 as well"
#endif
#endif

Target* target;
static SemaphoreHandle_t mutex;
static uint32_t          restarts;
static std::string       last_reset = "none";

Lock::Lock()   { xSemaphoreTake(mutex, portMAX_DELAY); }
Lock::~Lock()  { xSemaphoreGive(mutex); }
Pause::Pause() { stopped = measure_pause(500); }

Pause::~Pause()
{
  measure_tag(target->session.tag());         // sounds from before this change do not count
  if ( stopped )
  {
    measure_resume();
  }
}

int64_t uptime_ms()          { return esp_timer_get_time() / 1000; }
uint32_t app_restarts()      { return restarts; }
const char* app_last_reset() { return last_reset.c_str(); }

static const char* unwanted_reset()
{
  switch ( esp_reset_reason() )
  {
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_INT_WDT:  return "interrupt_watchdog";
    case ESP_RST_TASK_WDT: return "task_watchdog";
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_BROWNOUT: return "low_voltage";
    default:               return NULL;
  }
}

static void count_restarts(Store& store)
{
  std::string text;
  if ( store.load_text("restarts", text) && (text.find(' ') != std::string::npos) )
  {
    restarts = strtoul(text.c_str(), NULL, 10);
    last_reset = text.substr(text.find(' ') + 1);
  }
  if ( const char* why = unwanted_reset() )
  {
    restarts++;
    last_reset = why;
    store.save_text("restarts", std::to_string(restarts) + " " + last_reset);
  }
}

static uint32_t shown_ms;                     // when the page could see the last sound

static void handle(const Recording* r, Store& store)
{
  Frame       frame;
  double      temperature;
  std::string order;
  int64_t     at = uptime_ms() - (millis() - r->start_ms);
  {
    Lock lock;
    if ( !target->session.hears() )
    {
      return;
    }
    frame = target->settings.frame();
    temperature = target->settings.temperature;
    order = target->settings.mic_order;
  }

#ifdef MIC_KY037
  static Change* corners = (Change*)ps_malloc(MAX_CHANGES * sizeof(Change));
  const Change*  raw = r->changes;
  size_t         n = std::min<size_t>(r->n, MAX_CHANGES);
  for (size_t i = 0; i != n; i++)
  {
    corners[i] = {r->changes[i].t_us, remap(r->changes[i].state, order.c_str())};
  }
  Verdict v = judge(corners, n, 0, frame, temperature);
#else
  const Sample4* raw = r->wave;
  size_t         n = r->n;
  Verdict        v = judge_wave(raw, n, order.c_str(), frame, temperature, r->slipped);
#endif
  auto line = [&](int64_t at_ms) { return recording_json(raw, n, order, at_ms); };

  std::string message, recording;
  {
    Lock lock;                                // measuring waits for release: the flash is free
    if ( target->sound(v, r->tag, at, line) )
    {
      message = target->last_shot_message(at / 1000.0);
      recording = line(target->now_ms(at));
    }
    measure_tag(target->session.tag());       // a full magazine stops the target, and the turn may be over
  }
  shown_ms = millis();
  if ( !message.empty() )
  {
    fet_link_send(message);
    Lock lock;
    store.add_recording(recording);
  }
}

// What was only decided after comparing with the other target. Rare, so it may take the time of a shot.
static void settle(Store& store)
{
  std::vector<std::string> messages;
  {
    Pause pause;
    while ( target->due(uptime_ms()) )
    {
      std::string recording;
      if ( target->settle(uptime_ms(), recording) )
      {
        messages.push_back(target->last_shot_message(uptime_ms() / 1000.0));
        store.add_recording(recording);
      }
    }
  }
  for (const std::string& m : messages)
  {
    fet_link_send(m);
  }
}

void app_run()
{
  mutex = xSemaphoreCreateMutex();
  bool mounted = LittleFS.begin(false, "/fs", 10, "storage");
  if ( !mounted )
  {
    // Only a part that was never used may be formatted by itself: anything else could still hold cards.
    const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "storage");
    uint32_t head[64];
    bool     empty = part && (esp_partition_read(part, 0, head, sizeof(head)) == ESP_OK) &&
                 std::all_of(std::begin(head), std::end(head), [](uint32_t w) { return w == 0xFFFFFFFF; });
    mounted = empty && LittleFS.begin(true, "/fs", 10, "storage");
  }
  static Store store("/fs");
  std::vector<CardFile> cards;
  for (const WebCard& c : WEB_CARDS)
  {
    cards.push_back({c.id, c.json});
  }
  static Target the_target(store, cards, esp_random() >> 4, MICROPHONE);
  target = &the_target;
  target->load();
  if ( !mounted )
  {
    target->storage_missing();
  }
  count_restarts(store);
  net_begin(target->settings);
  http_begin();
  fet_link_begin();
  link_begin();
#ifdef MIC_KY037
  measure_begin(FIRST_PIN, LOOSE_PINS);
#else
  measure_begin();
#endif
  measure_tag(target->session.tag());
#ifdef PLAYBACK
  playback_begin();
#endif

  int64_t change_net_at = 0;
  while ( true )
  {
    if ( const Recording* r = measure_wait(20) )
    {
      handle(r, store);
#ifdef PLAYBACK
      playback_report(r, shown_ms - r->start_ms);
#endif
      measure_release();
    }
    fet_link_poll();
    bool due;
    {
      Lock lock;
      target->tick(uptime_ms(), measure_stuck(), measure_armed(), measure_dead());
      measure_tag(target->session.tag());
      due = target->due(uptime_ms());
      if ( target->take_network_change() )
      {
        change_net_at = uptime_ms() + 2000;   // first let the page have its answer
      }
    }
    if ( due )
    {
      settle(store);
    }
    if ( change_net_at && (uptime_ms() > change_net_at) )
    {
      change_net_at = 0;
      Settings s;
      {
        Lock lock;
        s = target->settings;
      }
      net_change(s);
    }
  }
}
