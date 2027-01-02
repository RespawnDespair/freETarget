// A board for test_measure.cpp: two I2S controllers that hear a recording, and a clock that runs while the program waits.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>

#define IRAM_ATTR
#define ESP_ERROR_CHECK(x) do { if ( x ) { printf("  refused: %s\n", #x); throw Refused(); } } while (0)
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY 0xFFFFFFFFu
struct Refused {};
struct Over {};                                          // the sound is finished

enum gpio_num_t { GPIO_NUM_15 = 15, GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, I2S_GPIO_UNUSED = -1 };
enum { I2S1I_SD_IN_IDX = 30, GPIO_DRIVE_CAP_3 = 3, I2S_DATA_BIT_WIDTH_32BIT = 32, I2S_SLOT_MODE_STEREO = 2, I2S_NUM_0 = 0, I2S_NUM_1 = 1 };
enum i2s_role_t { I2S_ROLE_MASTER, I2S_ROLE_SLAVE };
typedef int esp_err_t;
typedef int i2s_chan_handle_t;
struct i2s_event_data_t { void* dma_buf; size_t size; };
struct i2s_chan_config_t { int id; i2s_role_t role; int dma_frame_num; };
struct i2s_std_config_t { int clk_cfg, slot_cfg; struct { int mclk, bclk, ws, dout, din; } gpio_cfg; };
typedef bool (*i2s_call_t)(i2s_chan_handle_t, i2s_event_data_t*, void*);
struct i2s_event_callbacks_t { i2s_call_t on_recv; };
#define I2S_CHANNEL_DEFAULT_CONFIG(port, role) {port, role, 0}
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) (rate)
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, mode) 0

struct Board
{
  std::vector<int32_t> sound;                            // 24 bits, four microphones taking turns
  long late = 0, drop = -1;                              // the second pair starts so much later; the moment it loses one block
  std::function<void()> every_ms;                        // what the other core does
  long now = 0, started = 0;
  int  wire[2] = {17, 18};
  bool running[2] = {false, false}, slave[2] = {false, false}, input[64] = {};
  int  strength[64] = {};
  i2s_call_t call[2] = {};
  void* user[2] = {};
  int  frame[2] = {};
  std::vector<uint32_t> dma[2];

  void tick()
  {
    if ( (size_t)(now + 1) * 4 > sound.size() ) throw Over();
    for (int p = 0; p != 2; p++)
    {
      // the slave hears nothing unless the clock comes back in on both pins, and the master runs
      if ( !running[p] || !running[0] || (slave[p] && (!input[15] || !input[16])) ) continue;
      if ( now < started + (p ? late : -late) ) continue;
      const int32_t* s = &sound[now * 4 + (wire[p] == 17 ? 0 : 2)];
      dma[p].push_back((uint32_t)s[0] << 8), dma[p].push_back((uint32_t)s[1] << 8);
      if ( (int)dma[p].size() == 2 * frame[p] )
      {
        i2s_event_data_t e = {dma[p].data(), dma[p].size() * 4};
        if ( p && (drop >= 0) && (now >= drop) ) drop = -1;
        else call[p](p, &e, user[p]);
        dma[p].clear();
      }
    }
    if ( (++now % 48 == 0) && every_ms ) every_ms();
  }
};
inline Board board;

inline uint32_t millis() { return (uint32_t)(board.now / 48); }
inline void delay(uint32_t ms) { for (uint32_t i = 0; i != ms * 48; i++) board.tick(); }

struct Semaphore { int given = 0; };
typedef Semaphore* SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateBinary() { return new Semaphore; }
inline int xSemaphoreGive(SemaphoreHandle_t s) { s->given = 1; return pdTRUE; }
inline int xSemaphoreTake(SemaphoreHandle_t s, uint32_t ms)
{
  for (uint32_t i = 0; !s->given && (i != ms); i++) delay(1);
  int got = s->given;
  s->given = 0;
  return got;
}
inline void (*started_task)(void*) = nullptr;
inline int  started_core = -1;
inline void xTaskCreatePinnedToCore(void (*f)(void*), const char*, int, void*, int, void*, int core) { started_task = f, started_core = core; }

inline esp_err_t i2s_new_channel(const i2s_chan_config_t* c, void*, i2s_chan_handle_t* rx) { *rx = c->id, board.slave[c->id] = c->role == I2S_ROLE_SLAVE, board.frame[c->id] = c->dma_frame_num; return 0; }
inline esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t p, const i2s_std_config_t* c)
{
  board.wire[p] = c->gpio_cfg.din;
  board.input[c->gpio_cfg.bclk] = board.input[c->gpio_cfg.ws] = board.slave[p];       // an output is no input any more
  return 0;
}
inline esp_err_t i2s_channel_register_event_callback(i2s_chan_handle_t p, const i2s_event_callbacks_t* c, void* user)
{
  if ( (uintptr_t)user < 4096 ) return 0x102;            // a number instead of an address: the real driver refuses it
  board.call[p] = c->on_recv, board.user[p] = user;
  return 0;
}
inline esp_err_t i2s_channel_enable(i2s_chan_handle_t p)
{
  if ( (board.strength[15] != 3) || (board.strength[16] != 3) ) return 0x103;         // on the real board two of the four gave noise
  board.running[p] = true;
  if ( p == 0 ) board.started = board.now;
  return 0;
}
inline int  gpio_pulldown_en(gpio_num_t) { return 0; }
inline int  gpio_input_enable(gpio_num_t g) { board.input[g] = true; return 0; }
inline int  gpio_set_drive_capability(gpio_num_t g, int s) { board.strength[g] = s; return 0; }
inline void esp_rom_gpio_connect_in_signal(int g, int, bool) { board.wire[1] = g; }
