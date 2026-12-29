/*
 * drive_test.ino
 *
 * Bench test for the paper drive and the light of the E-target box: does the
 * 28BYJ-48 pull the paper strip in fixed steps, and do the motor and the leds
 * leave the microphone inputs alone?
 *
 * Wiring:
 *
 *   ULN2003 IN1..IN4 -> GPIO 10, 11, 12, 13     (board on 5 V, common GND)
 *   Led strip data   -> GPIO 16 through a 74AHCT125 and 330 ohm;
 *                       10 kohm from the 74AHCT125 input to GND
 *   Feed button      -> GPIO 17 to GND
 *   KY-037 D0        -> North, East, South, West: GPIO 4, 5, 6, 7 (on 3V3)
 *
 * Commands over serial, 115200 baud, end each one with Enter:
 *
 *   p        feed 10 mm                 P        20 times p, with a pause
 *   f        feed 150 mm (new strip)    b        10 mm back
 *   cw cr cg whole strip white, red or green     co   off
 *   l<0-100> brightness in percent
 *   q        count edges on the microphones for 10 s
 *   t        the same, with a new colour every 100 ms
 *   m        the same, while the motor runs
 *
 * Board: ESP32-S3 Dev Module, arduino-esp32 core. No libraries needed.
 */
#define PIN_LED       16
#define PIN_BUTTON    17
#define N_LEDS        43
#define N_MICS        4

#define STEPS_TURN    2048              // Full steps per turn of the motor shaft (nominal)
#define GEAR_RATIO    (24.0 / 13.0)     // 24 teeth on the roller, 13 on the motor, no idler: direction not tried yet
#define ROLLER_MM     16.0
#define STEPS_SECOND  500               // Top speed
#define STEPS_START   150               // Speed of the first step
#define RAMP_MS       100

static const uint8_t pin_motor[4] = { 10, 11, 12, 13 };
static const uint8_t pin_mic[N_MICS] = { 4, 5, 6, 7 };
static const uint8_t full_step[4] = { 0b0011, 0b0110, 0b1100, 0b1001 };   // Two coils at a time

static volatile uint32_t edges[N_MICS];
static rmt_data_t led_data[N_LEDS * 32];
static int  phase;
static int  brightness = 30;            // Percent
static char colour = 'o';
static long total_steps;

static void ARDUINO_ISR_ATTR on_edge(void *user)
{
  uint32_t i = (uint32_t)(uintptr_t)user;
  edges[i] = edges[i] + 1;
}

/* One colour channel per led only, so the strip never takes more than about 0.9 A */
static void show(char new_colour)
{
  colour = new_colour;
  uint8_t level = (uint8_t)(brightness * 255 / 100);
  uint8_t grbw[4] = { (uint8_t)(colour == 'g' ? level : 0), (uint8_t)(colour == 'r' ? level : 0), 0, (uint8_t)(colour == 'w' ? level : 0) };
  int n = 0;

  for (int led = 0; led != N_LEDS; led++)
  {
    for (int bit = 0; bit != 32; bit++)
    {
      bool one = grbw[bit / 8] & (0x80 >> (bit % 8));
      led_data[n].level0    = 1;
      led_data[n].duration0 = one ? 6 : 3;                    // Ticks of 0.1 us
      led_data[n].level1    = 0;
      led_data[n].duration1 = one ? 6 : 9;
      n++;
    }
  }
  rmtWrite(PIN_LED, led_data, n, RMT_WAIT_FOR_EVER);
  delayMicroseconds(100);                                     // Latch
}

static void coils(uint8_t pattern)
{
  for (int i = 0; i != 4; i++)
  {
    digitalWrite(pin_motor[i], (pattern >> i) & 1);
  }
}

static long steps_for(double mm)
{
  return lround(mm / (PI * ROLLER_MM) * GEAR_RATIO * STEPS_TURN);
}

/* Coils are switched off afterwards: the motor would get warm and the friction holds the strip */
static void feed(double mm)
{
  long steps = steps_for(fabs(mm));
  int  dir = (mm < 0) ? -1 : 1;
  uint32_t began = millis();

  for (long i = 0; i != steps; i++)
  {
    double t = min(1.0, (millis() - began) / (double)RAMP_MS);
    phase = (phase + dir) & 3;
    coils(full_step[phase]);
    delayMicroseconds((uint32_t)(1e6 / (STEPS_START + (STEPS_SECOND - STEPS_START) * t)));
  }
  coils(0);
  total_steps += dir * steps;
  Serial.printf("fed %.1f mm: %ld steps in %lu ms, total %ld steps\r\n", mm, steps, millis() - began, total_steps);
}

static void count_edges(char mode)
{
  char before = colour;
  static const char cycle[3] = { 'w', 'r', 'g' };

  for (int i = 0; i != N_MICS; i++)
  {
    edges[i] = 0;
  }
  Serial.println("counting for 10 s, keep quiet...");
  uint32_t began = millis();
  for (int n = 0; millis() - began < 10000; n++)
  {
    if ( mode == 't' )
    {
      show(cycle[n % 3]);
    }
    if ( mode == 'm' )
    {
      feed(10);
    }
    delay(100);
  }
  if ( mode == 't' )
  {
    show(before);
  }
  Serial.printf("edges N %lu, E %lu, S %lu, W %lu\r\n",
                (unsigned long)edges[0], (unsigned long)edges[1], (unsigned long)edges[2], (unsigned long)edges[3]);
}

static void command(String line)
{
  line.trim();
  if ( line == "p" )       feed(10);
  else if ( line == "b" )  feed(-10);
  else if ( line == "f" )  feed(150);
  else if ( line == "P" )
  {
    for (int i = 0; i != 20; i++)
    {
      feed(10);
      delay(500);
    }
  }
  else if ( line == "cw" || line == "cr" || line == "cg" || line == "co" )
  {
    show(line[1]);
    Serial.printf("colour %c at %d %%\r\n", colour, brightness);
  }
  else if ( line.length() > 1 && line[0] == 'l' && isDigit(line[1]) )
  {
    brightness = constrain(line.substring(1).toInt(), 0, 100);
    show(colour);
    Serial.printf("brightness %d %%\r\n", brightness);
  }
  else if ( line == "q" || line == "t" || line == "m" )
  {
    count_edges(line[0]);
  }
  else if ( line.length() )
  {
    Serial.println("p P f b | cw cr cg co | l<0-100> | q t m");
  }
}

void setup()
{
  Serial.begin(115200);
  for (int i = 0; i != 4; i++)
  {
    pinMode(pin_motor[i], OUTPUT);
  }
  coils(0);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  for (int i = 0; i != N_MICS; i++)
  {
    pinMode(pin_mic[i], INPUT);
    attachInterruptArg(pin_mic[i], on_edge, (void *)(uintptr_t)i, CHANGE);
  }
  if ( !rmtInit(PIN_LED, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000) )
  {
    Serial.println("FAILED rmtInit");
  }
  show('o');
  Serial.printf("drive_test: 10 mm = %ld steps\r\n", steps_for(10));
  command("?");
}

void loop()
{
  static bool was_down;
  bool down = digitalRead(PIN_BUTTON) == LOW;

  if ( down && !was_down )
  {
    delay(20);
    if ( digitalRead(PIN_BUTTON) == LOW )
    {
      feed(150);
    }
  }
  was_down = down;
  if ( Serial.available() )
  {
    command(Serial.readStringUntil('\n'));
  }
}
