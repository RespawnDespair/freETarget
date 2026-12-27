/*
 * shot_test.ino
 *
 * Third proof of concept for a freETarget minimalistic port to the ESP32:
 * records every level change of the four KY-037 outputs for 100 ms after the
 * first sound and sends the raw recording to shot_viewer.py on the PC.
 *
 * At 10 m the muzzle blast can reach the target before the pellet does, so
 * keeping only the first edge (mic_test) may time the wrong sound. mic_test
 * also lost edges when a comparator chattered faster than the capture ISR.
 * Here core 1 polls all four pins in one register read with its interrupts
 * off, so the channels share one clock and nothing is overwritten.
 *
 * Wiring: see mic_test.ino (N 4, E 5, S 6, W 7, everything on 3V3).
 *
 * Output, 460800 baud:
 *   HELLO shot_test <cpu MHz> idle <hex state>
 *   READY <hex state>            armed, repeated every 2 s
 *   SHOT <n> <number of changes> <state before>
 *   <microseconds since first change>:<hex state> ...
 *   END
 * Bit 0 = North, 1 = East, 2 = South, 3 = West.
 */
#include "soc/gpio_reg.h"
#include "esp_cpu.h"

#define FIRST_PIN    4
#define PIN_MASK     0x0F
#define RECORD_MS    100
#define SLICE_MS     20                 // Interrupts are off this long while waiting
#define QUIET_MS     300                // Arm again after this long without a change
#define MAX_CHANGES  6000
#define HOLD_US      20                 // Back to idle only after this long without a pulse

static uint32_t change_time[MAX_CHANGES];
static uint8_t  change_state[MAX_CHANGES];
static uint32_t shot_number;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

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
static int IRAM_ATTR record(uint32_t before, uint32_t slice, uint32_t length, uint32_t hold)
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

void setup(void)
{
  Serial.setTxBufferSize(4096);
  Serial.begin(460800);
  for (int i = 0; i != 4; i++)
  {
    pinMode(FIRST_PIN + i, INPUT);
  }
  delay(500);
  Serial.printf("\r\nHELLO shot_test %lu idle %lX\r\n", (unsigned long)getCpuFrequencyMhz(), (unsigned long)read_state());
}

void loop(void)
{
  uint32_t mhz = getCpuFrequencyMhz();
  uint32_t last_ready = 0;
  uint32_t before;
  int      n = 0;

  wait_for_silence();
  before = read_state();
  while ( n == 0 )
  {
    if ( (last_ready == 0) || ((millis() - last_ready) > 2000) )
    {
      Serial.printf("READY %lX\r\n", (unsigned long)before);
      last_ready = millis();
    }
    n = record(before, SLICE_MS * 1000 * mhz, RECORD_MS * 1000 * mhz, HOLD_US * mhz);
  }

  shot_number++;
  Serial.printf("SHOT %lu %d %lX\r\n", (unsigned long)shot_number, n, (unsigned long)before);
  for (int i = 0; i != n; i++)
  {
    Serial.printf("%.2f:%X%s", (double)(change_time[i] - change_time[0]) / mhz, change_state[i],
                  ((i % 16) == 15) ? "\r\n" : " ");
  }
  Serial.printf("\r\nEND\r\n");
}
