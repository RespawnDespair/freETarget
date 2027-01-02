// host <file> <late> [drop]   Runs the real sketch on the computer.
// file: 24 bit samples as int32, four per moment. late: samples the second pair starts later.
// drop: moment at which the second pair loses one block.
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstdarg>
#include <string>
#include <vector>
#include <algorithm>
using std::min; using std::max;

typedef int gpio_num_t; typedef int esp_err_t;
enum { GPIO_NUM_15 = 15, GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, I2S_GPIO_UNUSED = -1 };
enum { I2S1I_SD_IN_IDX = 30, I2S_DATA_BIT_WIDTH_32BIT = 32, I2S_SLOT_MODE_STEREO = 2 };
enum i2s_role_t { I2S_ROLE_MASTER, I2S_ROLE_SLAVE }; enum { I2S_NUM_0, I2S_NUM_1 };
#define ESP_ERROR_CHECK(x) do { if ( x ) { fprintf(stderr, "refused: %s\n", #x); exit(3); } } while (0)
#define IRAM_ATTR
#define GPIO_DRIVE_CAP_3 3
typedef int i2s_chan_handle_t;
struct i2s_event_data_t { void *dma_buf; size_t size; };
struct i2s_chan_config_t { int id, role, dma_frame_num; };
struct i2s_std_config_t { int clk_cfg, slot_cfg; struct { int mclk, bclk, ws, dout, din; } gpio_cfg; };
struct i2s_event_callbacks_t { bool (*on_recv)(i2s_chan_handle_t, i2s_event_data_t *, void *); };
#define I2S_CHANNEL_DEFAULT_CONFIG(a, b) { a, b, 0 }
#define I2S_STD_CLK_DEFAULT_CONFIG(r) (r)
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a, b) 0

static std::vector<int32_t> sound;
static long now_at, started, late, drop = -1;         // in samples; started: when the first pair was switched on
static int  wire[2] = { 17, 18 }, input_on[32];
static bool running[2];
static struct { bool (*call)(i2s_chan_handle_t, i2s_event_data_t *, void *); void *user; int role; std::vector<uint32_t> dma; int frame; } pair_[2];

static void clock_tick(void)
{
  if ( (now_at + 1) * 4 > (long)sound.size() ) { fflush(stdout); exit(0); }
  for (int p = 0; p != 2; p++)
  {
    // the slave hears nothing unless the clock comes back in on both pins, and the master runs
    if ( !running[p] || !running[0] || ((p == 1) && (now_at < started + late || !input_on[15] || !input_on[16])) || ((p == 0) && (now_at < started - late)) ) continue;
    const int32_t *s = &sound[now_at * 4 + (wire[p] == 17 ? 0 : 2)];
    pair_[p].dma.push_back((uint32_t)s[0] << 8);
    pair_[p].dma.push_back((uint32_t)s[1] << 8);
    if ( (int)pair_[p].dma.size() == 2 * pair_[p].frame )
    {
      i2s_event_data_t e = { pair_[p].dma.data(), pair_[p].dma.size() * 4 };
      if ( (p == 1) && (drop >= 0) && (now_at >= drop) ) drop = -1;
      else pair_[p].call(p, &e, pair_[p].user);
      pair_[p].dma.clear();
    }
  }
  now_at++;
}
static void delay(int ms) { for (int i = 0; i < ms * 48; i++) clock_tick(); }
static uint32_t millis(void) { return now_at / 48; }

static int i2s_new_channel(const i2s_chan_config_t *c, void *, i2s_chan_handle_t *rx) { *rx = c->id; pair_[c->id].role = c->role; pair_[c->id].frame = c->dma_frame_num; return 0; }
static int i2s_channel_init_std_mode(i2s_chan_handle_t p, const i2s_std_config_t *c)
{
  wire[p] = c->gpio_cfg.din;
  input_on[c->gpio_cfg.bclk] = input_on[c->gpio_cfg.ws] = pair_[p].role == I2S_ROLE_SLAVE;
  return 0;
}
static int i2s_channel_register_event_callback(i2s_chan_handle_t p, const i2s_event_callbacks_t *c, void *user) { if ( (uintptr_t)user < 4096 ) return 0x102; pair_[p].call = c->on_recv; pair_[p].user = user; return 0; }
static std::map<int, int> strength;
static int gpio_set_drive_capability(int g, int s) { strength[g] = s; return 0; }
// On the real board two of the four microphones gave noise with the clocks at the normal strength
static int i2s_channel_enable(i2s_chan_handle_t p) { if ( (strength[15] != 3) || (strength[16] != 3) ) return 0x103; running[p] = true; if ( p == 0 ) started = now_at; return 0; }
static int gpio_pulldown_en(int) { return 0; }
static int gpio_input_enable(int g) { input_on[g] = 1; return 0; }
static void esp_rom_gpio_connect_in_signal(int g, int, bool) { wire[1] = g; }

struct String { std::string s; String(long v) : s(std::to_string(v)) {} String(const char *t) : s(t) {} };
static struct
{
  void out(const std::string &t) { fputs(t.c_str(), stdout); for (size_t i = 0; i < t.size(); i++) clock_tick(); }   // 460800 baud: one sample per character
  void setTxBufferSize(int) {} void begin(int) {}
  void println(const char *t) { out(std::string(t) + "\r\n"); }
  void println(const String &t) { println(t.s.c_str()); }
  void printf(const char *f, ...) { char b[200]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a); out(b); }
} Serial;

#include "../four_mics.ino"

int main(int argc, char **argv)
{
  FILE *f = fopen(argv[1], "rb");
  int32_t v[4];
  while ( fread(v, 4, 4, f) == 4 ) sound.insert(sound.end(), v, v + 4);
  late = atol(argv[2]);
  if ( argc > 3 ) drop = atol(argv[3]);
  setup();
  while ( true ) loop();
}
