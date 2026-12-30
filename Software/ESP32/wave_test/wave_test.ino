/*
 * wave_test.ino
 *
 * Fourth proof of concept: shot_test.ino, plus the real sound wave of one
 * microphone. The four D0 outputs only tell when a sound was louder than the
 * threshold. This sketch also samples A0 of one KY-037, about 83000 times per
 * second, from 40 ms before the first sound until 100 ms after it. That shows
 * how the impact swells, how far it rises above the threshold and how loud the
 * muzzle blast before it is.
 *
 * Core 1 polls the four pins exactly as shot_test does. The ADC fills its
 * buffers by DMA and interrupts core 0, so neither disturbs the other.
 *
 * Wiring: see mic_test.ino (N 4, E 5, S 6, W 7, everything on 3V3), plus
 *   A0 of any one of the four  -> GPIO 1
 * The module must run on 3V3: on 5 V, A0 can damage the ESP32.
 *
 * Optional, to recognise a pellet that hits the frame (freETarget calls this a
 * face strike): a spare KY-037 on 3V3 with its capsule against the frame, A0 to
 * GPIO 2. Compile with -DFACE. Both are then sampled at half the speed.
 *
 * Optional, to learn how loud the impact really is: one or two INMP441 on 3V3.
 * Unlike the KY-037 their output has a known scale: full scale is 120 dB SPL.
 * Compile with -DINMP.
 *   SCK -> GPIO 15, WS -> GPIO 16, SD -> GPIO 17, shared by both
 *   L/R -> GND for the one on the frame, 3V3 for the one further away
 *
 * A sound that moves A0 by SOFT_MV but stays under the threshold, such as
 * the blast of a dry shot, is sent as well: a WAVE with shot number 0.
 *
 * Output, 460800 baud: as shot_test, and after END or on its own:
 *   WAVE <shot> <samples> <pins> <time of first sample> <time per sample> <errors>
 *   <millivolts, three hex digits per sample, pins taking turns> ...
 *   WAVEEND
 * and with -DINMP the same between MICS and MICSEND, but four hex digits per
 * sample (signed, 7FFF is full scale), first the one on the frame, until
 * MICS_AFTER_MS.
 * Times in microseconds, relative to the first change of the shot.
 */
#include "soc/gpio_reg.h"
#include "esp_cpu.h"
#include "esp_timer.h"
#include "esp_adc/adc_continuous.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#ifdef INMP
#include "driver/i2s_std.h"
#endif

#define FIRST_PIN    4
#define PIN_MASK     0x0F
#define RECORD_MS    100
#define SLICE_MS     20                 // Interrupts are off this long while waiting
#define QUIET_MS     300                // Arm again after this long without a change
#define MAX_CHANGES  6000
#define HOLD_US      20                 // Back to idle only after this long without a pulse

#define BEFORE_MS    40                 // At 10 m the muzzle blast is some 16 ms ahead of the pellet
#define SAMPLE_HZ    83333              // The most the ADC of the S3 can do, all pins together
#define FRAME        256                // Samples per interrupt, 3 ms
#define RING         16384              // 196 ms, a power of two
#define SOFT_MV      100                // The threshold itself is some 350 mV from rest
#define SOFT_GAP_MS  5000               // Sending takes 0.8 s, with -DINMP 1.4 s, and the board is deaf meanwhile

#define MICS_SCK     GPIO_NUM_15
#define MICS_WS      GPIO_NUM_16
#define MICS_SD      GPIO_NUM_17
#define MICS_HZ      48000              // 64 clocks per sample: 3.07 MHz, the INMP441 goes to 3.2
#define MICS_FRAME   240                // Samples per interrupt, 5 ms
#define MICS_RING    8192               // 171 ms, a power of two
#define MICS_AFTER_MS 30                // Enough for the impact, and it halves the sending time

#ifdef FACE
static const int wave_pin[] = { 1, 2 };
#else
static const int wave_pin[] = { 1 };
#endif
#define N_WAVES      ((int)(sizeof(wave_pin) / sizeof(wave_pin[0])))

static uint32_t change_time[MAX_CHANGES];
static uint8_t  change_state[MAX_CHANGES];
static uint32_t shot_number;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

static uint16_t          ring[RING];    // Channel in the top four bits, value below
static volatile bool     sampling;
static volatile uint32_t ring_count;    // Samples since the last start
static volatile int64_t  first_frame, last_frame;  // End of the first and the last frame
static volatile int64_t  stop_at, soft_at;
static volatile bool     stopping;      // stop_at counts. A time is written in two halves, so it needs
static volatile bool     soft;          // soft_at counts. a flag that is set after it
static int               soft_raw;
static int32_t           rest[SOC_ADC_MAX_CHANNEL_NUM];  // Level in silence, times 64
static adc_channel_t     wave_channel[N_WAVES];
static adc_cali_handle_t cali;

static inline __attribute__((always_inline)) uint32_t read_state(void)
{
  return (REG_READ(GPIO_IN_REG) >> FIRST_PIN) & PIN_MASK;
}

/*
 * Wait up to SLICE_MS for a change. When one comes, record everything for
 * RECORD_MS. Returns the number of changes. Must stay well below the 300 ms
 * interrupt watchdog.
 *
 * The LM393 has no hysteresis: around its threshold the output chatters at
 * more than 1 MHz, which filled the buffer within 15 ms. An output therefore
 * counts as active from its first pulse until it was idle for HOLD_US. The
 * leading edge, the one that matters, is not delayed by this.
 */
static int IRAM_ATTR record(uint32_t before, uint32_t slice, uint32_t length, uint32_t hold, uint32_t mhz, int64_t *first_us)
{
  int      n = 0;
  uint32_t state = before;
  uint32_t now, start;
  uint32_t pulse[4] = { 0, 0, 0, 0 };   // Last time each output was active

  portENTER_CRITICAL(&mux);
  start = esp_cpu_get_cycle_count();
  while ( true )
  {
    uint32_t next = read_state();
    now = esp_cpu_get_cycle_count();
    if ( (next != before) || (state != before) )
    {
      uint32_t active = next ^ before;
      uint32_t held   = state ^ before;
      for (int i = 0; i != 4; i++)
      {
        if ( active & (1u << i) )
        {
          pulse[i] = now;
        }
        else if ( (held & (1u << i)) && ((now - pulse[i]) < hold) )
        {
          active |= 1u << i;
        }
      }
      next = active ^ before;
    }
    if ( next != state )
    {
      if ( n == 0 )
      {
        start = now;
      }
      state = next;
      if ( n != MAX_CHANGES )
      {
        change_time[n]  = now;
        change_state[n] = (uint8_t)next;
        n++;
      }
    }
    if ( (now - start) > ((n == 0) ? slice : length) )
    {
      break;
    }
  }
  if ( n != 0 )                         // The same moment on the clock both cores share
  {
    *first_us = esp_timer_get_time() - ((esp_cpu_get_cycle_count() - change_time[0]) / mhz);
  }
  portEXIT_CRITICAL(&mux);
  return n;
}

static void wait_for_silence(void)
{
  uint32_t last  = read_state();
  uint32_t since = millis();

  while ( (millis() - since) < QUIET_MS )
  {
    uint32_t state = read_state();
    if ( state != last )
    {
      last  = state;
      since = millis();
    }
  }
}

#ifdef INMP
static uint32_t          mics_ring[MICS_RING];     // Left in the top half, right in the bottom half
static volatile bool     mics_sampling;
static volatile uint32_t mics_count;
static volatile int64_t  mics_first, mics_last;    // End of the first and the last frame

/*
 * Runs in the interrupt of core 0. The left microphone comes first; its 24 bits
 * are at the top of the 32, and the upper 16 are far below its own noise.
 */
static bool on_mics(i2s_chan_handle_t rx, i2s_event_data_t *event, void *user)
{
  int64_t  now = esp_timer_get_time();
  const uint32_t *sample = (const uint32_t *)event->dma_buf;
  uint32_t n = event->size / 8;
  uint32_t count = mics_count;

  if ( !mics_sampling )
  {
    return false;
  }
  for (uint32_t i = 0; i != n; i++)
  {
    mics_ring[(count + i) % MICS_RING] = (sample[2 * i] & 0xFFFF0000) | (sample[2 * i + 1] >> 16);
  }
  if ( count == 0 )
  {
    mics_first = now;
  }
  mics_last  = now;
  mics_count = count + n;
  if ( stopping && (now >= stop_at) )
  {
    mics_sampling = false;
  }
  return false;
}

static void mics_begin(void)
{
  i2s_chan_handle_t     rx;
  i2s_chan_config_t     channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  i2s_std_config_t      config  = {};
  i2s_event_callbacks_t calls   = {};

  channel.dma_frame_num = MICS_FRAME;
  config.clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(MICS_HZ);
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  config.gpio_cfg.bclk = MICS_SCK;
  config.gpio_cfg.ws   = MICS_WS;
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din  = MICS_SD;
  calls.on_recv = on_mics;
  ESP_ERROR_CHECK(i2s_new_channel(&channel, NULL, &rx));
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &config));
  gpio_pulldown_en(MICS_SD);            // Reads zero when there is no microphone on that side
  ESP_ERROR_CHECK(i2s_channel_register_event_callback(rx, &calls, NULL));
  ESP_ERROR_CHECK(i2s_channel_enable(rx));
}

static void send_mics(uint32_t shot, int64_t first_us)
{
  static const char hex[] = "0123456789ABCDEF";
  char    line[24 * 8 + 1];
  int     used = 0;
  int32_t count = (int32_t)mics_count;

  if ( mics_sampling || (count <= 2 * MICS_FRAME) )
  {
    Serial.printf("NO SAMPLES from the INMP441\r\n");
    return;
  }
  double  period = (double)(mics_last - mics_first) / (count - MICS_FRAME);
  int32_t last   = count - (int32_t)((double)(mics_last - first_us - MICS_AFTER_MS * 1000) / period);
  int32_t start  = max(last - (int32_t)((BEFORE_MS + MICS_AFTER_MS) * 1000 / period), max((int32_t)0, count - MICS_RING));
  int32_t n      = last - start;

  Serial.printf("MICS %lu %ld 2 %.1f %.5f 0\r\n", (unsigned long)shot, (long)(2 * n),
                (double)(mics_last - first_us) - (count - 1 - start) * period, period / 2);
  for (int32_t i = 0; i < n; i++)
  {
    uint32_t both = mics_ring[(start + i) % MICS_RING];
    for (int shift = 28; shift >= 0; shift -= 4)
    {
      line[used++] = hex[(both >> shift) & 15];
    }
    if ( (used == 24 * 8) || (i == (n - 1)) )
    {
      line[used] = 0;
      Serial.println(line);
      used = 0;
    }
  }
  Serial.printf("MICSEND\r\n");
}
#endif

/*
 * Runs in the interrupt of core 0, once per frame
 */
static bool on_frame(adc_continuous_handle_t adc, const adc_continuous_evt_data_t *data, void *user)
{
  int64_t  now = esp_timer_get_time();
  const adc_digi_output_data_t *sample = (const adc_digi_output_data_t *)data->conv_frame_buffer;
  uint32_t n = data->size / sizeof(*sample);
  uint32_t count = ring_count;

  if ( !sampling )
  {
    return false;
  }
  for (uint32_t i = 0; i != n; i++)
  {
    uint32_t channel = sample[i].type2.channel;
    int32_t  value   = sample[i].type2.data;

    ring[(count + i) % RING] = (uint16_t)((channel << 12) | value);
    if ( channel >= SOC_ADC_MAX_CHANNEL_NUM )
    {
      continue;
    }
    if ( count == 0 )
    {
      rest[channel] = value * 64;
    }
    if ( !soft && (abs(value - (rest[channel] / 64)) > soft_raw) )
    {
      soft_at = now - (int64_t)(n - 1 - i) * 1000000 / SAMPLE_HZ;
      soft    = true;
    }
    if ( i < (uint32_t)N_WAVES )        // One sample per pin per frame follows a slow drift
    {
      rest[channel] += value - (rest[channel] / 64);
    }
  }
  if ( count == 0 )
  {
    first_frame = now;
  }
  last_frame = now;
  ring_count = count + n;
  if ( stopping && (now >= stop_at) )
  {
    sampling = false;
  }
  return false;
}

static void sampling_start(void)
{
  sampling   = false;
#ifdef INMP
  mics_sampling = false;
#endif
  delay(5);                             // An interrupt that was busy is done now
  ring_count = 0;
  stopping   = false;
  soft       = false;
  sampling   = true;
#ifdef INMP
  mics_count    = 0;
  mics_sampling = true;
#endif
}

/*
 * Runs on core 0: the interrupt ends up on the core that asks for it
 */
static void adc_begin(void *parent)
{
  adc_continuous_handle_t     adc;
  adc_continuous_handle_cfg_t store  = { .max_store_buf_size = 4 * FRAME * SOC_ADC_DIGI_RESULT_BYTES,
                                         .conv_frame_size = FRAME * SOC_ADC_DIGI_RESULT_BYTES };
  adc_digi_pattern_config_t   pattern[N_WAVES] = {};
  adc_continuous_config_t     config = {};
  adc_continuous_evt_cbs_t    calls  = {};
  adc_cali_curve_fitting_config_t curve = {};
  adc_unit_t                  unit;

  for (int i = 0; i != N_WAVES; i++)
  {
    ESP_ERROR_CHECK(adc_continuous_io_to_channel(wave_pin[i], &unit, &wave_channel[i]));
    pattern[i].atten     = ADC_ATTEN_DB_12;       // Up to about 3.1 V
    pattern[i].channel   = wave_channel[i];
    pattern[i].unit      = unit;
    pattern[i].bit_width = ADC_BITWIDTH_12;
  }
  store.flags.flush_pool = 1;           // Nobody reads the pool, on_frame takes everything
  config.pattern_num    = N_WAVES;
  config.adc_pattern    = pattern;
  config.sample_freq_hz = SAMPLE_HZ;
  config.conv_mode      = ADC_CONV_SINGLE_UNIT_1;
  calls.on_conv_done    = on_frame;
  curve.unit_id  = ADC_UNIT_1;
  curve.atten    = ADC_ATTEN_DB_12;
  curve.bitwidth = ADC_BITWIDTH_12;

  ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&curve, &cali));
  soft_raw = SOFT_MV * 4096 / 3100;
  ESP_ERROR_CHECK(adc_continuous_new_handle(&store, &adc));
  ESP_ERROR_CHECK(adc_continuous_config(adc, &config));
  ESP_ERROR_CHECK(adc_continuous_register_event_callbacks(adc, &calls, NULL));
  ESP_ERROR_CHECK(adc_continuous_start(adc));
#ifdef INMP
  mics_begin();
#endif
  xTaskNotifyGive((TaskHandle_t)parent);
  vTaskDelete(NULL);
}

/*
 * Keeps the wave around first_us. Must come before anything is sent: that takes
 * longer than the ring can hold.
 */
static bool sampling_stop(int64_t first_us)
{
  uint32_t start_ms = millis();

  stop_at  = first_us + RECORD_MS * 1000;
  stopping = true;
  while ( sampling )
  {
    if ( (millis() - start_ms) > 500 )
    {
      Serial.printf("NO SAMPLES from the ADC\r\n");
      return false;
    }
    delay(1);
  }
#ifdef INMP
  while ( mics_sampling && ((millis() - start_ms) <= 500) )
  {
    delay(1);
  }
#endif
  return true;
}

static void send_wave(uint32_t shot, int64_t first_us)
{
  static const char hex[] = "0123456789ABCDEF";
  char     line[64 * 3 + 1];
  uint32_t errors = 0;

  if ( ring_count <= 2 * FRAME )
  {
    return;
  }

  int32_t count  = (int32_t)ring_count;
  double  period = (double)(last_frame - first_frame) / (count - FRAME);
  int32_t last   = count - (int32_t)((double)(last_frame - stop_at) / period);
  int32_t start  = last - (int32_t)((BEFORE_MS + RECORD_MS) * 1000 / period);

  start = max(start, max((int32_t)0, count - RING));
  while ( (start < last) && ((ring[start % RING] >> 12) != (uint32_t)wave_channel[0]) )
  {
    start++;                            // Always begin with the first pin
  }
  int32_t n = (last - start) / N_WAVES * N_WAVES;

  for (int32_t i = 0; i < n; i++)
  {
    errors += (ring[(start + i) % RING] >> 12) != (uint32_t)wave_channel[i % N_WAVES];
  }
  Serial.printf("WAVE %lu %ld %d %.1f %.5f %lu\r\n", (unsigned long)shot, (long)n, N_WAVES,
                (double)(last_frame - first_us) - (count - 1 - start) * period, period, (unsigned long)errors);
  int used = 0;
  for (int32_t i = 0; i < n; i++)
  {
    int mv = 0;
    adc_cali_raw_to_voltage(cali, ring[(start + i) % RING] & 0x0FFF, &mv);
    mv = constrain(mv, 0, 0xFFF);
    line[used++] = hex[mv >> 8];
    line[used++] = hex[(mv >> 4) & 15];
    line[used++] = hex[mv & 15];
    if ( (used == 64 * 3) || (i == (n - 1)) )
    {
      line[used] = 0;
      Serial.println(line);
      used = 0;
    }
  }
  Serial.printf("WAVEEND\r\n");
}

void setup(void)
{
  Serial.setTxBufferSize(4096);
  Serial.begin(460800);
  for (int i = 0; i != 4; i++)
  {
    pinMode(FIRST_PIN + i, INPUT);
  }
  delay(500);
  xTaskCreatePinnedToCore(adc_begin, "adc", 4096, xTaskGetCurrentTaskHandle(), 5, NULL, 0);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  Serial.printf("\r\nHELLO wave_test %lu idle %lX\r\n", (unsigned long)getCpuFrequencyMhz(), (unsigned long)read_state());
}

void loop(void)
{
  static uint32_t last_soft = 0;
  uint32_t mhz = getCpuFrequencyMhz();
  uint32_t last_ready = 0;
  uint32_t before;
  int64_t  first_us = 0;
  int      n = 0;

  sampling_start();
  wait_for_silence();
  before = read_state();
  soft   = false;
  while ( n == 0 )
  {
    if ( (last_ready == 0) || ((millis() - last_ready) > 2000) )
    {
      Serial.printf("READY %lX\r\n", (unsigned long)before);
      last_ready = millis();
    }
    n = record(before, SLICE_MS * 1000 * mhz, RECORD_MS * 1000 * mhz, HOLD_US * mhz, mhz, &first_us);

/*
 * A soft sound may be the muzzle blast of a shot that is still on its way, so
 * keep listening for RECORD_MS before sending it on its own.
 */
    if ( (n == 0) && soft && ((esp_timer_get_time() - soft_at) > (RECORD_MS * 1000)) )
    {
      if ( (last_soft != 0) && ((millis() - last_soft) < SOFT_GAP_MS) )
      {
        soft = false;
        continue;
      }
      if ( sampling_stop(soft_at) )
      {
        send_wave(0, soft_at);
#ifdef INMP
        send_mics(0, soft_at);
#endif
      }
      last_soft = millis();
      return;
    }
  }

  bool wave = sampling_stop(first_us);

  shot_number++;
  Serial.printf("SHOT %lu %d %lX\r\n", (unsigned long)shot_number, n, (unsigned long)before);
  for (int i = 0; i != n; i++)
  {
    Serial.printf("%.2f:%X%s", (double)(change_time[i] - change_time[0]) / mhz, change_state[i],
                  ((i % 16) == 15) ? "\r\n" : " ");
  }
  Serial.printf("\r\nEND\r\n");
  if ( wave )
  {
    send_wave(shot_number, first_us);
#ifdef INMP
    send_mics(shot_number, first_us);
#endif
  }
}
