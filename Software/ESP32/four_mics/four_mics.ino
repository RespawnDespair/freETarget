/*
 * four_mics.ino
 *
 * Records the sound of a shot or a clap with four INMP441 at the same time, from 20 ms before until
 * 60 ms after it passes 92 dB, and sends it over serial at 460800 baud. waves.py works out the place.
 *
 * Wiring, see wiring.svg. Everything on 3V3, never on 5 V:
 *   SCK -> GPIO 15 and WS -> GPIO 16, shared by all four
 *   SD of 1 and 2 -> GPIO 17, SD of 3 and 4 -> GPIO 18
 *   L/R of 1 and 3 -> GND, of 2 and 4 -> 3V3
 *
 * Output:
 *   HELLO four_mics
 *   LEVEL <1> <2> <3> <4> <offset>     every second: mean square times 100, -1 is a silent wire
 *   SHOT <number> <rate> <before> <samples>
 *   <four hex digits per sample, the microphones taking turns> ...
 *   END <sum of all samples>
 *   NO SYNC                            the two pairs can not be compared: is there sound on SD 17?
 */
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#include "core.h"

#define SCK_PIN GPIO_NUM_15
#define WS_PIN  GPIO_NUM_16
#define SD_12   GPIO_NUM_17
#define SD_34   GPIO_NUM_18
#define FRAME   240                     // Samples per interrupt, 5 ms

static Scan     seen;
static bool     synced;
static uint32_t number;

// The driver refuses a function outside IRAM, and a user value that is not an address in internal RAM
static int pair_number[2] = {0, 1};

static bool IRAM_ATTR on_block(i2s_chan_handle_t rx, i2s_event_data_t *event, void *pair)
{
  store(*(const int *)pair, (const uint32_t *)event->dma_buf, event->size / 8);
  return false;
}

static i2s_chan_handle_t open_pair(int pair, i2s_role_t role, gpio_num_t sd)
{
  i2s_chan_handle_t     rx;
  i2s_chan_config_t     channel = I2S_CHANNEL_DEFAULT_CONFIG(pair ? I2S_NUM_1 : I2S_NUM_0, role);
  i2s_std_config_t      config  = {};
  i2s_event_callbacks_t calls   = {};

  channel.dma_frame_num = FRAME;
  config.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(HZ);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = SCK_PIN;
  config.gpio_cfg.ws   = WS_PIN;
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din  = sd;
  calls.on_recv = on_block;
  ESP_ERROR_CHECK(i2s_new_channel(&channel, NULL, &rx));
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &config));
  ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx, &calls, &pair_number[pair]));
  gpio_pulldown_en(sd);                 // Reads zero when there is no microphone on that side
  return rx;
}

/*
 * Lets both controllers listen to the wire of microphones 1 and 2 for a moment, and compares.
 * Done after every shot as well, so a slip is noticed.
 */
static void compare_pairs(void)
{
  int32_t was = offset, now;

  fine = true;
  esp_rom_gpio_connect_in_signal(SD_12, I2S1I_SD_IN_IDX, false);
  delay(60);                            // The blocks that were under way have the old wire in them
  now = find_offset(min(count[0], count[1]) - MAX_OFFSET);
  esp_rom_gpio_connect_in_signal(SD_34, I2S1I_SD_IN_IDX, false);
  fine = false;
  delay(30);
  if ( now == NO_OFFSET )
  {
    synced = false;
    Serial.println("NO SYNC");
  }
  else
  {
    if ( synced && (now != was) )
    {
      Serial.printf("SLIPPED %ld\r\n", (long)(now - was));
    }
    offset = now;
    synced = true;
  }
  scan_begin(seen, ready());
}

static void send(void)
{
  char     line[ROW * 16 + 1];
  uint32_t sum = 0;

  Serial.printf("SHOT %lu %d %d %d\r\n", (unsigned long)++number, HZ, BEFORE, LENGTH);
  for (uint32_t row = 0; row != LENGTH / ROW; row++)
  {
    sum += hex_row(row, line);
    Serial.println(line);
  }
  Serial.printf("END %08lX\r\n", (unsigned long)sum);
}

void setup()
{
  Serial.setTxBufferSize(8192);
  Serial.begin(460800);
  delay(300);
  Serial.println("\r\nHELLO four_mics");

  // The second controller waits for the clock of the first, so it goes first. Making the clock an output
  // turns its input off, which the second one needs
  i2s_chan_handle_t second = open_pair(1, I2S_ROLE_SLAVE, SD_34);
  i2s_chan_handle_t first  = open_pair(0, I2S_ROLE_MASTER, SD_12);
  gpio_input_enable(SCK_PIN);
  gpio_input_enable(WS_PIN);
  // At the normal strength the edges are too slow for four microphones and their wires: two of them gave noise
  gpio_set_drive_capability(SCK_PIN, GPIO_DRIVE_CAP_3);
  gpio_set_drive_capability(WS_PIN, GPIO_DRIVE_CAP_3);
  ESP_ERROR_CHECK(i2s_channel_enable(second));
  ESP_ERROR_CHECK(i2s_channel_enable(first));
  delay(500);                           // The microphones need a moment after power on
  compare_pairs();
}

void loop()
{
  static uint32_t told;

  if ( scan(seen, ready()) )
  {
    uint32_t hit = seen.next - 1, from = millis();
    while ( ((int32_t)(ready() - (hit + AFTER)) < 0) && (millis() - from < 200) )
    {
      delay(1);
    }
    copy_shot(hit);
    if ( millis() - from < 200 )
    {
      send();
    }
    else
    {
      Serial.println("NO DATA");
    }
    compare_pairs();
    told = millis();                    // The levels start again after a shot
  }
  if ( millis() - told >= 1000 )
  {
    told = millis();
    Serial.printf("LEVEL %ld %ld %ld %ld ", level(seen, 0), level(seen, 1), level(seen, 2), level(seen, 3));
    Serial.println(synced ? String((long)offset) : String("-"));
    level_reset(seen);
    if ( !synced )
    {
      compare_pairs();
    }
  }
  delay(1);
}
