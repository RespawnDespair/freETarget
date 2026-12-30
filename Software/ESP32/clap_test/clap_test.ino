/*
 * clap_test.ino
 *
 * Records the wave of each clap with two INMP441, 8 ms before until 22 ms after
 * it passes 92 dB, and sends it over serial at 460800 baud. claps.py shows it.
 * Wiring: SCK 15, WS 16, SD 17, 3V3 and GND; L/R on GND is L, on 3V3 is R.
 */
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#define HZ      48000
#define BLOCK   240
#define RING    4096                    /* frames, 85 ms */
#define BEFORE  384                     /* 8 ms */
#define AFTER   1056                    /* 22 ms */
#define TRIGGER 335000                  /* 92 dB peak */
static i2s_chan_handle_t rx;
static int32_t ring[RING][2], buf[BLOCK][2];
static uint32_t count, skip = HZ, number;

static bool block(void)
{
  size_t got = 0;
  if (i2s_channel_read(rx, buf, sizeof(buf), &got, 200) != ESP_OK || got != sizeof(buf)) { Serial.println("NO DATA"); return false; }
  return true;
}

void setup()
{
  Serial.setTxBufferSize(8192);
  Serial.begin(460800);
  delay(300);
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  i2s_std_config_t c = {};
  ch.dma_frame_num = BLOCK;
  c.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(HZ);
  c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  c.gpio_cfg.mclk = I2S_GPIO_UNUSED; c.gpio_cfg.bclk = GPIO_NUM_15; c.gpio_cfg.ws = GPIO_NUM_16;
  c.gpio_cfg.dout = I2S_GPIO_UNUSED; c.gpio_cfg.din = GPIO_NUM_17;
  ESP_ERROR_CHECK(i2s_new_channel(&ch, NULL, &rx));
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &c));
  gpio_set_pull_mode(GPIO_NUM_17, GPIO_PULLDOWN_ONLY);
  ESP_ERROR_CHECK(i2s_channel_enable(rx));
  Serial.println("\r\nHELLO clap_test");
}

void loop()
{
  static uint32_t alive;
  uint32_t hit = 0;
  bool found = false;

  if (millis() - alive > 2000) { alive = millis(); Serial.println("READY"); }
  if (!block()) return;
  if (skip) { skip = skip > BLOCK ? skip - BLOCK : 0; count = 0; return; }
  for (int i = 0; i < BLOCK; i++, count++)
    for (int k = 0; k < 2; k++) {
      ring[count % RING][k] = buf[i][k] >> 8;
      if (!found && count >= BEFORE && abs(buf[i][k] >> 8) > TRIGGER) { found = true; hit = count; }
    }
  if (!found) return;
  while (count < hit + AFTER) {
    if (!block()) return;
    for (int i = 0; i < BLOCK; i++, count++)
      for (int k = 0; k < 2; k++) ring[count % RING][k] = buf[i][k] >> 8;
  }
  Serial.printf("CLAP %lu %d %d %d\r\n", (unsigned long)++number, HZ, BEFORE, BEFORE + AFTER);
  uint32_t sum = 0;
  for (int i = 0; i < BEFORE + AFTER; i++) {
    uint32_t at = (hit - BEFORE + i) % RING;
    sum += (ring[at][0] & 0xFFFFFF) + (ring[at][1] & 0xFFFFFF);
    Serial.printf("%06lX%06lX%s", (unsigned long)(ring[at][0] & 0xFFFFFF), (unsigned long)(ring[at][1] & 0xFFFFFF), i % 16 == 15 ? "\r\n" : "");
  }
  Serial.printf("END %08lX\r\n", (unsigned long)sum);
  skip = HZ / 4;                        /* the queue overflowed while sending: start fresh */
}
