#ifdef PLAYBACK
#include "playback.h"
#include "app.h"
#include <Arduino.h>
#include <WiFi.h>
#include <vector>
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_system.h"

#define TICKS_PER_US 10
#define LEAD_US      1000

static rmt_channel_handle_t channel[4];
static rmt_encoder_handle_t encoder[4];
static rmt_sync_manager_handle_t together;
static std::vector<rmt_symbol_word_t> symbols[4];
static std::vector<Change> play;
static SemaphoreHandle_t reported;

static void rmt_begin(void)
{
  for (int i = 0; i != 4; i++)
  {
    rmt_tx_channel_config_t config = {};
    config.gpio_num = (gpio_num_t)(PLAYBACK_PIN + i);
    config.clk_src = RMT_CLK_SRC_DEFAULT;
    config.resolution_hz = TICKS_PER_US * 1000000;
    config.mem_block_symbols = 48;
    config.trans_queue_depth = 1;
    ESP_ERROR_CHECK(rmt_new_tx_channel(&config, &channel[i]));
    rmt_copy_encoder_config_t copy = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&copy, &encoder[i]));
    ESP_ERROR_CHECK(rmt_enable(channel[i]));
    ESP_ERROR_CHECK(gpio_input_enable((gpio_num_t)(PLAYBACK_PIN + i)));   // the measuring side reads the same pin
  }
  rmt_sync_manager_config_t sync = {};
  sync.tx_channel_array = channel;
  sync.array_size = 4;
  ESP_ERROR_CHECK(rmt_new_sync_manager(&sync, &together));
}

// One pin as a list of levels with their lengths. A length is at most 15 bits, so long ones are cut up.
static void encode(int pin)
{
  std::vector<uint16_t> half;           // bit 15 = level
  uint32_t from = 0;
  uint8_t  level = 0;
  auto add = [&](uint32_t to) {
    for (uint32_t left = to - from; left != 0; )
    {
      uint32_t part = left > 40000 ? 30000 : (left > 32767 ? left / 2 : left);
      half.push_back((uint16_t)(part | (level << 15)));
      left -= part;
    }
    from = to;
  };
  for (const Change& c : play)
  {
    uint8_t next = c.state >> pin & 1;
    if ( next != level )
    {
      add((uint32_t)lround((c.t_us + LEAD_US) * TICKS_PER_US));
      level = next;
    }
  }
  add(from + 100);
  level = 0;
  add(from + 100);
  if ( half.size() & 1 )
  {
    add(from + 100);
  }
  symbols[pin].resize(half.size() / 2);
  memcpy(symbols[pin].data(), half.data(), half.size() * 2);
}

static uint32_t sum;                    // of all characters of the tokens read

static bool read_token(char* out, size_t size, uint32_t timeout_ms = 0)
{
  size_t n = 0;
  uint32_t start = millis();
  while ( true )
  {
    int c = Serial.read();
    if ( c < 0 )
    {
      if ( timeout_ms && ((millis() - start) > timeout_ms) )
      {
        return false;
      }
      delay(1);
      continue;
    }
    if ( c > ' ' )
    {
      if ( n + 1 < size )
      {
        out[n++] = (char)c;
        sum = sum * 31 + c;
      }
    }
    else if ( n )
    {
      out[n] = 0;
      return true;
    }
  }
}

static void hello(void)
{
  Serial.printf("HELLO playback restarts=%lu wifi=%d rssi=%d address=%s\r\n", (unsigned long)app_restarts(), (int)WiFi.status(), (int)WiFi.RSSI(),
                WiFi.getMode() == WIFI_STA ? WiFi.localIP().toString().c_str() : WiFi.softAPIP().toString().c_str());
}

// PLAY <number> <t:state>... <sum>. Bytes get lost on a busy board, so the sender waits for a + after
// every 32 changes, and sends everything again after RESEND.
static bool receive(void)
{
  char token[40];
  sum = 0;
  play.clear();
  bool good = read_token(token, sizeof(token), 1000);
  int  n = atoi(token);
  good = good && (n <= 6000);
  for (int i = 0; good && (i != n); i++)
  {
    good = read_token(token, sizeof(token), 1000);
    char* colon = strchr(token, ':');
    play.push_back({strtof(token, NULL), (uint8_t)(colon ? strtoul(colon + 1, NULL, 16) : 0)});
    if ( (i % 32) == 31 )
    {
      Serial.println("+");
    }
  }
  uint32_t expected = sum;
  return good && read_token(token, sizeof(token), 1000) && (strtoul(token, NULL, 16) == expected);
}

static bool wait_until_armed(void)
{
  for (int i = 0; (i != 1000) && !measure_armed(); i++)
  {
    delay(5);
  }
  return measure_armed();
}

static void playback_task(void*)
{
  char token[40];
  while ( WiFi.getMode() == WIFI_STA && WiFi.status() != WL_CONNECTED )
  {
    delay(100);
  }
  hello();
  while ( read_token(token, sizeof(token)) )
  {
    if ( !strcmp(token, "HELLO") )
    {
      hello();
    }
    if ( strcmp(token, "PLAY") )
    {
      continue;
    }
    if ( !receive() )
    {
      while ( Serial.read() >= 0 )
      {
      }
      Serial.println("RESEND");
      continue;
    }
    for (int i = 0; i != 4; i++)
    {
      encode(i);
    }
    wait_until_armed();
    {
      Pause pause;                      // as when someone changes something just before the shot
      target->act("{\"do\":\"magazine\",\"size\":" + std::to_string(target->session.magazine) + "}", uptime_ms());
    }
    delay(5);
    wait_until_armed();

    xSemaphoreTake(reported, 0);
    rmt_transmit_config_t once = {};
    ESP_ERROR_CHECK(rmt_sync_reset(together));
    for (int i = 0; i != 4; i++)
    {
      ESP_ERROR_CHECK(rmt_transmit(channel[i], encoder[i], symbols[i].data(), symbols[i].size() * sizeof(rmt_symbol_word_t), &once));
    }
    for (int i = 0; i != 4; i++)
    {
      rmt_tx_wait_all_done(channel[i], 1000);
    }
    if ( xSemaphoreTake(reported, pdMS_TO_TICKS(3000)) != pdTRUE )
    {
      Serial.printf("NOTHING armed=%d pins=%X\r\n", measure_armed(), measure_pins());
    }
  }
}

void playback_report(const Recording* r, uint32_t shown_after_ms)
{
  unsigned long deaf = millis() - r->start_ms;          // everything saved; then comes 300 ms of quiet
  Serial.printf("SHOT %lu %d 0\r\n", (unsigned long)r->number, r->n);
  for (int i = 0; i != r->n; i++)
  {
    Serial.printf("%.2f:%X%s", r->changes[i].t_us, r->changes[i].state, ((i % 16) == 15) ? "\r\n" : " ");
  }
  MeasureStats s = measure_stats();
  Serial.printf("\r\nEND\r\nSTAT gap_us=%lu late=%lu look_ns=%lu heap=%lu shown_ms=%lu deaf_ms=%lu restarts=%lu\r\n", (unsigned long)s.longest_gap_us,
                (unsigned long)s.late, (unsigned long)s.longest_look_ns, (unsigned long)ESP.getFreeHeap(), (unsigned long)shown_after_ms, deaf,
                (unsigned long)app_restarts());
  xSemaphoreGive(reported);
}

void playback_begin()
{
  reported = xSemaphoreCreateBinary();
  rmt_begin();                                          // takes the pins over from measure_begin, which still reads them
  xTaskCreatePinnedToCore(playback_task, "playback", 12288, NULL, 2, NULL, 0);
}
#endif
