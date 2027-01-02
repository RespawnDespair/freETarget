#include "measure.h"
#ifdef MIC_KY037
#include <Arduino.h>
#include "esp_cpu.h"
#include "soc/gpio_reg.h"

// Priority 1: anything the system must run on this core (stopping it during a flash write, for one)
// goes first as soon as interrupts are on again. Nothing else of ours runs here.
#define PRIORITY     1
#define SLICE_US     20000          // interrupts are off this long while waiting
#define RECORD_US    100000         // must stay well below the 300 ms interrupt watchdog
#define HOLD_US      20             // back to idle only after this long without a pulse
#define QUIET_MS     300
#define STUCK_MS     3000
#define MAX_CHANGES  6000

static uint32_t          when[MAX_CHANGES];
static Change            changes[MAX_CHANGES];
static Recording         recording;
static int               shift;
static uint32_t          mhz;
static portMUX_TYPE      mux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t ready, released, paused, resumed;
static volatile bool     pause_wanted, armed;
static volatile uint8_t  tag_now, tag_seen, stuck;
static volatile uint32_t first_ms;
static MeasureStats      stats;

static inline __attribute__((always_inline)) uint32_t read_pins(void)
{
  return (REG_READ(GPIO_IN_REG) >> shift) & 0x0F;
}

/*
 * Look for one slice; when a pin goes high, record every change for RECORD_US.
 * The LM393 has no hysteresis and chatters at more than 1 MHz around its threshold, so an output
 * counts as high from its first pulse until it was low for HOLD_US. The leading edge is not delayed.
 *
 * noinline is essential: without it the compiler merges this into measure_task, which is in flash, and
 * waiting for flash then blinds the loop for up to 9 us. From internal memory it looks at least every 1 us.
 */
static int IRAM_ATTR __attribute__((noinline)) record(bool* late)
{
  const uint32_t hold = HOLD_US * mhz, slice = SLICE_US * mhz, length = RECORD_US * mhz;
  uint32_t pulse[4] = {0, 0, 0, 0};
  uint32_t state = 0, start, now;
  int      n = 0;
  bool     first_look = true;
  uint32_t last_look, longest_look = 0;

  *late = false;
  portENTER_CRITICAL(&mux);
  start = last_look = esp_cpu_get_cycle_count();
  while ( true )
  {
    uint32_t next = read_pins();
    now = esp_cpu_get_cycle_count();
    if ( (n != 0) && ((now - last_look) > longest_look) )
    {
      longest_look = now - last_look;
    }
    last_look = now;
    if ( next | state )
    {
      for (int i = 0; i != 4; i++)
      {
        if ( next & (1u << i) )
        {
          pulse[i] = now;
        }
        else if ( (state & (1u << i)) && ((now - pulse[i]) < hold) )
        {
          next |= 1u << i;
        }
      }
      if ( next != state )
      {
        if ( n == 0 )
        {
          start = now;
          tag_seen = tag_now;
          *late = first_look;
        }
        state = next;
        if ( n != MAX_CHANGES )
        {
          when[n] = now;
          changes[n].state = (uint8_t)next;
          n++;
        }
      }
    }
    first_look = false;
    if ( (now - start) > ((n == 0) ? slice : length) )
    {
      break;
    }
  }
  portEXIT_CRITICAL(&mux);
  if ( n != 0 )
  {
    stats.longest_look_ns = longest_look * 1000 / mhz;
  }
  return n;
}

static void pause_if_wanted(void)
{
  if ( pause_wanted )
  {
    xSemaphoreGive(paused);
    xSemaphoreTake(resumed, portMAX_DELAY);
  }
}

// Interrupts stay on here: nothing is being timed.
static void wait_for_quiet(void)
{
  uint32_t last[4];
  uint32_t since = millis();
  for (uint32_t& l : last)
  {
    l = since;
  }
  uint32_t quiet_from[4] = {since, since, since, since};

  while ( true )
  {
    pause_if_wanted();
    uint32_t pins = read_pins(), now = millis();
    uint8_t  bad = 0;
    bool     quiet = true;
    for (int i = 0; i != 4; i++)
    {
      if ( pins & (1u << i) )
      {
        last[i] = now;
      }
      if ( (now - last[i]) >= QUIET_MS )
      {
        quiet_from[i] = now;
      }
      else
      {
        quiet = false;
      }
      if ( (now - quiet_from[i]) > STUCK_MS )
      {
        bad |= 1u << i;
      }
    }
    stuck = bad;
    if ( quiet )
    {
      return;
    }
  }
}

static void measure_task(void*)
{
  uint32_t number = 0;

  while ( true )
  {
    wait_for_quiet();
    armed = true;
    int      n = 0;
    bool     late = false;
    uint32_t left = esp_cpu_get_cycle_count();
    while ( n == 0 )
    {
      if ( pause_wanted )
      {
        armed = false;
        pause_if_wanted();
        wait_for_quiet();         // or a sound that began during the pause would be timed from its middle
        armed = true;
      }
      else
      {
        uint32_t gap = (esp_cpu_get_cycle_count() - left) / mhz;
        if ( gap > stats.longest_gap_us )
        {
          stats.longest_gap_us = gap;
        }
      }
      n = record(&late);
      left = esp_cpu_get_cycle_count();
    }
    armed = false;
    first_ms = millis() - RECORD_US / 1000;
    if ( late )
    {
      stats.late++;
    }
    for (int i = 0; i != n; i++)
    {
      changes[i].t_us = (float)((double)(when[i] - when[0]) / mhz);
    }
    recording = {++number, first_ms, tag_seen, (uint16_t)n, changes};
    xSemaphoreGive(ready);
    while ( xSemaphoreTake(released, pdMS_TO_TICKS(5)) != pdTRUE )
    {
      pause_if_wanted();
    }
  }
}

void measure_begin(int first_pin, bool pull_down)
{
  shift = first_pin;
  mhz = getCpuFrequencyMhz();
  for (int i = 0; i != 4; i++)
  {
    pinMode(first_pin + i, pull_down ? INPUT_PULLDOWN : INPUT);
  }
  ready = xSemaphoreCreateBinary();
  released = xSemaphoreCreateBinary();
  paused = xSemaphoreCreateBinary();
  resumed = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(measure_task, "measure", 4096, NULL, PRIORITY, NULL, 1);
}

void measure_tag(uint8_t tag)      { tag_now = tag; }
void measure_release()             { xSemaphoreGive(released); }
bool measure_armed()               { return armed; }
uint8_t measure_stuck()            { return stuck; }
uint8_t measure_dead()             { return 0; }
uint8_t measure_pins()             { return (uint8_t)read_pins(); }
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
