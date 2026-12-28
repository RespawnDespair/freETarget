#ifdef PLAYBACK
#include "playback.h"
#include "measure.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <vector>
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_http_server.h"
#include "esp_system.h"
#ifdef HOME_WIFI
#include "../../wifi_test.h"
#endif

#define TICKS_PER_US 10
#define LEAD_US      1000

static rmt_channel_handle_t channel[4];
static rmt_encoder_handle_t encoder[4];
static rmt_sync_manager_handle_t together;
static std::vector<rmt_symbol_word_t> symbols[4];
static std::vector<Change> play;
static volatile uint32_t requests;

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

static esp_err_t page(httpd_req_t* r)
{
  return httpd_resp_send(r,
    "<!doctype html><meta name=viewport content='width=device-width'><h1>Timing test</h1><p>Leave this page open.</p>"
    "<h2 id=n>0</h2><script>let n=0,busy=0;setInterval(async()=>{if(busy)return;busy=1;try{await(await fetch('/load')).text();"
    "document.getElementById('n').textContent=++n}catch(e){}busy=0},500)</script>", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t load(httpd_req_t* r)
{
  static char body[8192];
  memset(body, 'x', sizeof(body));
  requests = requests + 1;
  return httpd_resp_send(r, body, sizeof(body));
}

static void network_begin(void)
{
#ifdef HOME_WIFI
  static_assert(sizeof(TEST_WIFI_SSID) > 1, "fill in wifi_test.h");
  WiFi.mode(WIFI_STA);
  WiFi.begin(TEST_WIFI_SSID, TEST_WIFI_PASSWORD);
  for (int i = 0; (i != 200) && (WiFi.status() != WL_CONNECTED); i++)
  {
    delay(100);
  }
#else
  WiFi.softAPConfig(IPAddress(192, 168, 10, 9), IPAddress(192, 168, 10, 9), IPAddress(255, 255, 255, 0));
  WiFi.softAP("FET-TEST");
#endif
  WiFi.setSleep(false);
  httpd_handle_t server = NULL;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.core_id = 0;
  config.lru_purge_enable = true;
  ESP_ERROR_CHECK(httpd_start(&server, &config));
  httpd_uri_t uris[2] = {};
  uris[0].uri = "/", uris[0].method = HTTP_GET, uris[0].handler = page;
  uris[1].uri = "/load", uris[1].method = HTTP_GET, uris[1].handler = load;
  httpd_register_uri_handler(server, &uris[0]);
  httpd_register_uri_handler(server, &uris[1]);
}

static uint32_t write_file(size_t size)
{
  static uint8_t data[1024];
  uint32_t start = millis();
  File f = LittleFS.open("/proof.bin", "w");
  for (size_t done = 0; done < size; done += sizeof(data))
  {
    f.write(data, sizeof(data));
  }
  f.close();
  return millis() - start;
}

static bool read_token(char* out, size_t size)
{
  size_t n = 0;
  while ( true )
  {
    int c = Serial.read();
    if ( c < 0 )
    {
      delay(1);
      continue;
    }
    if ( c > ' ' )
    {
      if ( n + 1 < size )
      {
        out[n++] = (char)c;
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
  Serial.printf("HELLO playback reset=%d address=%s\r\n", (int)esp_reset_reason(),
                WiFi.getMode() == WIFI_STA ? WiFi.localIP().toString().c_str() : WiFi.softAPIP().toString().c_str());
}

void playback_run()
{
  Serial.println("starting");
  bool fs = LittleFS.begin(true, "/fs", 10, "storage");
  rmt_begin();
  network_begin();
  measure_begin(PLAYBACK_PIN, false);
  for (int i = 0; i != 4; i++)                          // pinMode took the pins from the RMT
  {
    ESP_ERROR_CHECK(rmt_disable(channel[i]));
    ESP_ERROR_CHECK(rmt_tx_switch_gpio(channel[i], (gpio_num_t)(PLAYBACK_PIN + i), false));
    ESP_ERROR_CHECK(rmt_enable(channel[i]));
    ESP_ERROR_CHECK(gpio_input_enable((gpio_num_t)(PLAYBACK_PIN + i)));
  }
  ESP_ERROR_CHECK(rmt_sync_reset(together));
  hello();

  char token[40];
  while ( read_token(token, sizeof(token)) )
  {
    if ( !strcmp(token, "HELLO") )
    {
      hello();
      continue;
    }
    if ( strcmp(token, "PLAY") )
    {
      continue;
    }
    read_token(token, sizeof(token));
    int n = atoi(token);
    play.clear();
    for (int i = 0; i != n; i++)
    {
      read_token(token, sizeof(token));
      char* colon = strchr(token, ':');
      play.push_back({strtof(token, NULL), (uint8_t)(colon ? strtoul(colon + 1, NULL, 16) : 0)});
    }
    for (int i = 0; i != 4; i++)
    {
      encode(i);
    }
    for (int i = 0; (i != 1000) && !measure_armed(); i++)
    {
      delay(5);
    }

    // As when someone changes a setting while the target is listening.
    uint32_t start = millis();
    bool     stopped = measure_pause(500);
    if ( stopped )
    {
      write_file(2048);
      measure_resume();
    }
    uint32_t pause_ms = millis() - start;
    delay(50);

    rmt_transmit_config_t once = {};
    ESP_ERROR_CHECK(rmt_sync_reset(together));
    for (int i = 0; i != 4; i++)
    {
      ESP_ERROR_CHECK(rmt_transmit(channel[i], encoder[i], symbols[i].data(), symbols[i].size() * sizeof(rmt_symbol_word_t), &once));
    }
    const Recording* r = measure_wait(2000);
    for (int i = 0; i != 4; i++)
    {
      rmt_tx_wait_all_done(channel[i], 1000);
    }
    if ( r == NULL )
    {
      Serial.printf("NOTHING armed=%d pins=%X\r\n", measure_armed(), measure_pins());
      continue;
    }

    uint32_t us = micros();
    Verdict  v = judge(r->changes, r->n, 0, Frame{260, 13, 130, false}, 6);
    us = micros() - us;
    uint32_t save_ms = write_file(30 * 1024);
    Serial.printf("SHOT %lu %d 0\r\n", (unsigned long)r->number, r->n);
    for (int i = 0; i != r->n; i++)
    {
      Serial.printf("%.2f:%X%s", r->changes[i].t_us, r->changes[i].state, ((i % 16) == 15) ? "\r\n" : " ");
    }
    MeasureStats s = measure_stats();
    Serial.printf("\r\nEND\r\nSTAT gap_us=%lu late=%lu heap=%lu requests=%lu pause_ok=%d pause_ms=%lu save_ms=%lu judge_us=%lu outcome=%d fs=%d reset=%d\r\n",
                  (unsigned long)s.longest_gap_us, (unsigned long)s.late, (unsigned long)ESP.getFreeHeap(), (unsigned long)requests,
                  stopped, (unsigned long)pause_ms, (unsigned long)save_ms, (unsigned long)us, (int)v.outcome, fs, (int)esp_reset_reason());
    measure_release();
  }
}
#endif
