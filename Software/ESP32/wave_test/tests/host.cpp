// Runs the real wave_test.ino on the computer: a made-up sound goes into on_frame() and the D0 pins,
// and what the board would send comes out. No board needed; see test_wave.py.
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
using std::max; using std::min;
static double sim_us = 1000;                       // the clock of the made-up world
static void advance(double us);
static int64_t  esp_timer_get_time() { return (int64_t)sim_us; }
static uint32_t esp_cpu_get_cycle_count() { return (uint32_t)(uint64_t)(sim_us * 240); }
static uint32_t millis() { return (uint32_t)(sim_us / 1000); }
static void delay(int ms) { advance(ms * 1000.0); }
static uint32_t pins();
#define IRAM_ATTR
#define REG_READ(x) (advance(0.25), pins() << 4)
#define GPIO_IN_REG 0
#define INPUT 0
#define portMUX_TYPE int
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) (void)(m)
#define portEXIT_CRITICAL(m) (void)(m)
#define constrain(v, a, b) ((v) < (a) ? (a) : (v) > (b) ? (b) : (v))
#define pdTRUE 1
#define portMAX_DELAY 0
#define ESP_ERROR_CHECK(x) (void)(x)
#define SOC_ADC_MAX_CHANNEL_NUM 10
#define SOC_ADC_DIGI_RESULT_BYTES 4
enum { ADC_ATTEN_DB_12, ADC_BITWIDTH_12, ADC_CONV_SINGLE_UNIT_1, ADC_UNIT_1 };
typedef int adc_channel_t, adc_unit_t, adc_cali_handle_t; typedef void* TaskHandle_t; typedef void* adc_continuous_handle_t;
struct adc_digi_output_data_t { union { struct { uint32_t data:12, r:1, channel:4, unit:1, r2:14; } type2; uint32_t val; }; };
struct adc_continuous_evt_data_t { uint8_t* conv_frame_buffer; uint32_t size; };
struct adc_digi_pattern_config_t { int atten, channel, unit, bit_width; };
struct adc_continuous_handle_cfg_t { uint32_t max_store_buf_size, conv_frame_size; struct { uint32_t flush_pool:1; } flags; };
struct adc_continuous_config_t { uint32_t pattern_num; adc_digi_pattern_config_t* adc_pattern; uint32_t sample_freq_hz; int conv_mode; };
struct adc_continuous_evt_cbs_t { bool (*on_conv_done)(void*, const adc_continuous_evt_data_t*, void*); };
struct adc_cali_curve_fitting_config_t { int unit_id, atten, bitwidth; };
// The two INMP441, 300 mm apart; 1.0 is their full scale
typedef void* i2s_chan_handle_t; struct i2s_event_data_t { void* dma_buf; size_t size; };
struct i2s_chan_config_t { int dma_frame_num; }; struct i2s_std_config_t { int clk_cfg, slot_cfg; struct { int mclk, bclk, ws, dout, din; } gpio_cfg; };
struct i2s_event_callbacks_t { bool (*on_recv)(void*, i2s_event_data_t*, void*); };
enum { GPIO_NUM_15 = 15, GPIO_NUM_16, GPIO_NUM_17, I2S_GPIO_UNUSED = -1 };
#define I2S_CHANNEL_DEFAULT_CONFIG(a, b) { 240 }
#define I2S_STD_CLK_DEFAULT_CONFIG(r) (r)
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(a, b) 0
static bool (*mics_cb)(void*, i2s_event_data_t*, void*);
static int i2s_new_channel(void*, void*, void**) { return 0; } static int i2s_channel_init_std_mode(void*, void*) { return 0; }
static int gpio_pulldown_en(int) { return 0; } static int i2s_channel_enable(void*) { return 0; }
static int i2s_channel_register_event_callback(void*, i2s_event_callbacks_t* c, void*) { mics_cb = c->on_recv; return 0; }
static bool (*frame_cb)(void*, const adc_continuous_evt_data_t*, void*);
static int adc_continuous_io_to_channel(int io, int* u, int* c) { *u = 0; *c = io - 1; return 0; }
static int adc_cali_create_scheme_curve_fitting(void*, int*) { return 0; }
static int adc_cali_raw_to_voltage(int, int raw, int* mv) { *mv = (int)lround(raw * 3100.0 / 4096); return 0; }
static int adc_continuous_new_handle(void*, void**) { return 0; }
static int adc_continuous_config(void*, void*) { return 0; }
static int adc_continuous_register_event_callbacks(void*, adc_continuous_evt_cbs_t* c, void*) { frame_cb = c->on_conv_done; return 0; }
static int adc_continuous_start(void*) { return 0; }
static void xTaskNotifyGive(void*) {} static void vTaskDelete(void*) {} static void* xTaskGetCurrentTaskHandle() { return 0; }
static void xTaskCreatePinnedToCore(void (*f)(void*), const char*, int, void* p, int, void*, int) { f(p); }
static void ulTaskNotifyTake(int, int) {} static void pinMode(int, int) {} static int getCpuFrequencyMhz() { return 240; }
static struct { long bytes = 0;                    // the serial line is as slow as the real one
  void setTxBufferSize(int) {} void begin(int) {}
  void printf(const char* f, ...) { char b[400]; va_list a; va_start(a, f); int n = vsnprintf(b, 400, f, a); va_end(a); fputs(b, stdout); advance(n * 21.7); }
  void println(const char* s) { printf("%s\r\n", s); } } Serial;

// The world: rest 2.0 V, threshold 1.68 V, a blast at 1.0 s, a hit 16 ms later (or never)
static double hit_at, blast_mv, hit_mv, decay = 1500, loud = 0; static bool two = true; static bool face;
static const double late[4] = { 120, 0, 60, 200 };  // A0 is wired to pin 2, GPIO 6
static double ring_wave(double t) { return t < 0 ? 0 : sin(2 * M_PI * t / 100) * (1 - exp(-t / 40)) * exp(-t / decay); }
static double a0(double t, int pin) {
  return 2000 - blast_mv * ring_wave((t - hit_at + 16000) / 3) - hit_mv * ring_wave(t - hit_at - late[pin]);
}
static uint32_t pins() { uint32_t s = 0; for (int i = 0; i != 4; i++) s |= (a0(sim_us, i) < 1680) << i; return s; }
static const double SAMPLE = 1e6 / 83333.0;
static double next_sample = 1000; static uint32_t taken = 0; static bool busy = false;
static double next_mic = 1000; static uint32_t mic_taken = 0;
static uint32_t level(double x) { x = constrain(x, -1.0, 1.0); return (uint32_t)(int32_t)(x * 2147483000.0) & 0xFFFFFF00; }
static void advance_mics(double target) {
  static uint32_t buf[480];
  if (!mics_cb) { next_mic = target; return; }
  while (next_mic <= target) {
    double hiss = ((int)(mic_taken * 7919u % 13) - 6) * 1e-5;
    buf[2 * (mic_taken % 240)]     = level(hiss + loud * ring_wave(next_mic - hit_at - 100));
    buf[2 * (mic_taken % 240) + 1] = two ? level(hiss + loud / 4 * ring_wave(next_mic - hit_at - 100 - 300 / .335)) : 0;
    mic_taken++; next_mic += 1e6 / 48000;
    if (mic_taken % 240 == 0) { i2s_event_data_t e{ buf, sizeof buf }; double keep = sim_us; sim_us = next_mic + 4; mics_cb(0, &e, 0); sim_us = keep; }
  }
}
static void advance(double us) {
  static adc_digi_output_data_t buf[256];
  sim_us += us;
  if (busy || !frame_cb) { if (!frame_cb) next_sample = sim_us; return; }
  double target = sim_us; busy = true; advance_mics(target); busy = false;
  while (next_sample <= target) {
    int ch = face ? taken & 1 : 0; double mv = ch ? 2100 + 300 * ring_wave(next_sample - hit_at) : a0(next_sample, 2);
    adc_digi_output_data_t s{}; s.type2.channel = ch; s.type2.data = (uint32_t)constrain(mv * 4096 / 3100, 0, 4095);
    buf[taken++ % 256] = s; next_sample += SAMPLE;
    if (taken % 256 == 0) { adc_continuous_evt_data_t d{ (uint8_t*)buf, sizeof buf }; busy = true;
      double keep = sim_us; sim_us = next_sample - SAMPLE + 4; frame_cb(0, &d, 0); sim_us = keep; busy = false; }
  }
}
#include "../wave_test.ino"
int main(int argc, char** argv) {
  blast_mv = atof(argv[1]); hit_mv = atof(argv[2]);
  if (argc > 3) decay = atof(argv[3]);
  if (argc > 4) { loud = fabs(atof(argv[4])); two = atof(argv[4]) > 0; }
#ifdef FACE
  face = true;
#endif
  hit_at = 1e6 + 123.4; setup(); loop();
}
