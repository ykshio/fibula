// fibula - step 1: LED blink
//
// Purpose: confirm that a UF2 built by CI can be flashed to the Seeed XIAO RP2040
// and runs. Cycles the on-board user RGB LED red -> green -> blue, once per
// colour every 500 ms, and prints a heartbeat on USB serial.
//
// XIAO RP2040 user RGB LED (from arduino-pico variant seeed_xiao_rp2040):
//   red = GPIO17, green = GPIO16, blue = GPIO25. The LED is active LOW.
// (The separate NeoPixel on GPIO12, powered via GPIO11, is not used here.)

static const uint8_t LED_PINS[3] = {PIN_LED_R, PIN_LED_G, PIN_LED_B};
static const char *const LED_NAMES[3] = {"red", "green", "blue"};

static const uint8_t LED_ON = LOW;
static const uint8_t LED_OFF = HIGH;

void setup() {
  for (uint8_t pin : LED_PINS) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LED_OFF);
  }
  Serial.begin(115200);
}

void loop() {
  static uint8_t idx = 0;
  static uint32_t count = 0;

  for (uint8_t i = 0; i < 3; i++) {
    digitalWrite(LED_PINS[i], i == idx ? LED_ON : LED_OFF);
  }
  Serial.printf("fibula blink #%lu: %s\r\n", (unsigned long)count++, LED_NAMES[idx]);

  idx = (idx + 1) % 3;
  delay(500);
}
