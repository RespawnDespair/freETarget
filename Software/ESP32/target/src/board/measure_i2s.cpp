#include "measure.h"
#ifndef MIC_KY037
#include <Arduino.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"

// Any free pin will do, but SCK and WS must be able to drive all four microphones and their wires.
#define SCK_PIN      GPIO_NUM_15
#define WS_PIN       GPIO_NUM_16
#define SD_12        GPIO_NUM_17        // inputs 1 (L/R to GND) and 2 (L/R to 3V3)
#define SD_34        GPIO_NUM_18        // inputs 3 (L/R to GND) and 4 (L/R to 3V3)

#define FRAME        240                // samples per interrupt, 5 ms
#define PRIORITY     1
#define QUIET_MS     300
#define STUCK_MS     3000
#define TRIES        3                  // so often the pairs may fail to match before it is called a fault

static Pairs             pairs;         // static, so in internal memory: the interrupt also runs while the flash is busy
static Scan              scan;
static Sample4           wave[WAVE_LENGTH];
static Recording         recording;
static SemaphoreHandle_t ready, released, paused, resumed;
static volatile bool     pause_wanted, armed;
static volatile uint8_t  tag_now, stuck, dead;
static bool              synced;
static int               failed;        // comparisons in a row that gave nothing, while there was a signal
static MeasureStats      stats;

// The driver refuses a function outside internal memory, and a user value that is not an address in it.
static int pair_number[2] = {0, 1};

static bool IRAM_ATTR on_block(i2s_chan_handle_t, i2s_event_data_t* event, void* pair)
{
  pairs.store(*(const int*)pair, (const uint32_t*)event->dma_buf, event->size / 8);
  return false;
}

static i2s_chan_handle_t open_pair(int pair, i2s_role_t role, gpio_num_t sd)
{
  i2s_chan_handle_t     rx;
  i2s_chan_config_t     channel = I2S_CHANNEL_DEFAULT_CONFIG(pair ? I2S_NUM_1 : I2S_NUM_0, role);
  i2s_std_config_t      config = {};
  i2s_event_callbacks_t calls = {};

  channel.dma_frame_num = FRAME;
  config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(WAVE_HZ);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = SCK_PIN;
  config.gpio_cfg.ws = WS_PIN;
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din = sd;
  calls.on_recv = on_block;
  ESP_ERROR_CHECK(i2s_new_channel(&channel, NULL, &rx));
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &config));
  ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx, &calls, &pair_number[pair]));
  gpio_pulldown_en(sd);                 // reads zero when there is no microphone on that side
  return rx;
}

static void open_microphones(void)
{
  // The second controller waits for the clock of the first, so it goes first. Making the clock an output
  // turns its input off, which the second one needs.
  i2s_chan_handle_t second = open_pair(1, I2S_ROLE_SLAVE, SD_34);
  i2s_chan_handle_t first = open_pair(0, I2S_ROLE_MASTER, SD_12);
  gpio_input_enable(SCK_PIN);
  gpio_input_enable(WS_PIN);
  // At the normal strength the edges are too slow for four microphones and their wires: two of them gave noise.
  gpio_set_drive_capability(SCK_PIN, GPIO_DRIVE_CAP_3);
  gpio_set_drive_capability(WS_PIN, GPIO_DRIVE_CAP_3);
  ESP_ERROR_CHECK(i2s_channel_enable(second));
  ESP_ERROR_CHECK(i2s_channel_enable(first));
  delay(500);                           // the microphones need a moment after power on
}

// Lets both controllers listen to the wire of microphones 1 and 2 for a moment, and compares. False: they slipped since the last time.
static bool compare_pairs(void)
{
  int32_t was = pairs.offset, now;
  bool    knew = synced;

  pairs.fine = true;
  esp_rom_gpio_connect_in_signal(SD_12, I2S1I_SD_IN_IDX, false);
  delay(60);                            // the blocks that were under way have the old wire in them
  uint32_t a = pairs.count[0], b = pairs.count[1];
  now = pairs.find_offset((((int32_t)(a - b) < 0) ? a : b) - 600);
  esp_rom_gpio_connect_in_signal(SD_34, I2S1I_SD_IN_IDX, false);
  pairs.fine = false;
  delay(30);
  synced = now != Pairs::NO_OFFSET;
  pairs.offset = synced ? now : was;
  scan.begin(pairs, pairs.ready());
  return synced && (!knew || (now == was));
}

static void pause_if_wanted(void)
{
  if ( pause_wanted )
  {
    xSemaphoreGive(paused);
    xSemaphoreTake(resumed, portMAX_DELAY);
    scan.begin(pairs, pairs.ready());
  }
}

// Which inputs are loud now. Also finds out once a second which wires are silent, and whether the pairs match.
static uint8_t listen(void)
{
  uint32_t end = pairs.ready();
  if ( end - scan.next > Pairs::RING / 2 )       // nobody looked for 85 ms: what was heard then can not be timed any more
  {
    scan.begin(pairs, end);
    stats.late++;
  }
  uint8_t loud = scan.loud(pairs, end), silent;
  if ( scan.second(silent) )
  {
    if ( !synced && !loud )
    {
      compare_pairs();
      failed = (synced || ((silent & 0x03) == 0x03)) ? 0 : failed + 1;
    }
    // A signal on both wires that never matches: the clock does not reach the second controller as it should.
    dead = silent | ((failed >= TRIES) ? 0x0C : 0);
  }
  return loud;
}

// Returns when the pairs run together and it has been quiet for a while.
static void wait_for_quiet(void)
{
  uint32_t since = millis(), last[4] = {since, since, since, since}, quiet_from[4] = {since, since, since, since};

  while ( true )
  {
    pause_if_wanted();
    uint8_t  loud = listen(), bad = 0;
    uint32_t now = millis();
    bool     quiet = true;
    for (int m = 0; m != 4; m++)
    {
      last[m] = (loud >> m & 1) ? now : last[m];
      if ( (now - last[m]) >= QUIET_MS )
      {
        quiet_from[m] = now;
      }
      else
      {
        quiet = false;
      }
      bad |= ((now - quiet_from[m]) > STUCK_MS) << m;
    }
    stuck = bad;
    if ( synced && quiet )
    {
      return;
    }
    if ( !loud )
    {
      delay(1);
    }
  }
}

static void measure_task(void*)
{
  uint32_t number = 0;

  open_microphones();
  compare_pairs();
  while ( true )
  {
    wait_for_quiet();
    armed = true;
    while ( !listen() )
    {
      delay(1);
      if ( pause_wanted )
      {
        armed = false;
        pause_if_wanted();
        wait_for_quiet();               // or a sound that began during the pause would be recorded from its middle
        armed = true;
      }
    }
    armed = false;
    uint32_t hit = scan.next - 1, from = millis();
    uint8_t  tag = tag_now;
    uint32_t start_ms = from - (pairs.ready() - hit) / (WAVE_HZ / 1000);
    while ( ((int32_t)(pairs.ready() - (hit + WAVE_AFTER)) < 0) && (millis() - from < 200) )
    {
      delay(1);
    }
    bool whole = (int32_t)(pairs.ready() - (hit + WAVE_AFTER)) >= 0;
    pairs.copy(hit - WAVE_BEFORE, WAVE_LENGTH, wave);
    bool together = compare_pairs();    // after every sound, so that a slip is noticed before its place is believed
    recording = {++number, start_ms, tag, (uint16_t)WAVE_LENGTH, wave, !whole || !together};
    xSemaphoreGive(ready);
    while ( xSemaphoreTake(released, pdMS_TO_TICKS(5)) != pdTRUE )
    {
      pause_if_wanted();
    }
    scan.begin(pairs, pairs.ready());
  }
}

void measure_begin()
{
  ready = xSemaphoreCreateBinary();
  released = xSemaphoreCreateBinary();
  paused = xSemaphoreCreateBinary();
  resumed = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(measure_task, "measure", 4096, NULL, PRIORITY, NULL, 1);      // its interrupts run there as well
}

void measure_tag(uint8_t tag)      { tag_now = tag; }
void measure_release()             { xSemaphoreGive(released); }
bool measure_armed()               { return armed; }
uint8_t measure_stuck()            { return stuck; }
uint8_t measure_dead()             { return dead; }
uint8_t measure_pins()             { return 0; }
MeasureStats measure_stats()       { return stats; }

const Recording* measure_wait(uint32_t timeout_ms)
{
  return (xSemaphoreTake(ready, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) ? &recording : NULL;
}

bool measure_pause(uint32_t timeout_ms)
{
  xSemaphoreTake(paused, 0);
  pause_wanted = true;
  if ( xSemaphoreTake(paused, pdMS_TO_TICKS(timeout_ms)) == pdTRUE )
  {
    return true;
  }
  pause_wanted = false;
  if ( xSemaphoreTake(paused, pdMS_TO_TICKS(150)) == pdTRUE )   // it stopped just too late
  {
    xSemaphoreGive(resumed);
  }
  return false;
}

void measure_resume()
{
  pause_wanted = false;
  xSemaphoreGive(resumed);
}
#endif
