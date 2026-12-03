#include <Joystick.h>
#include <Keyboard.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_PCD8544.h>

// --- ДИСПЛЕЙ ---
Adafruit_PCD8544 display = Adafruit_PCD8544(A3, 16, 10, 7, 6);

// --- ДЖОЙСТИК ---
Joystick_ Joystick(JOYSTICK_DEFAULT_REPORT_ID, JOYSTICK_TYPE_JOYSTICK,
  2, 0, true, true, false, false, false, false, false, false, false, false, false);

// --- ПИНЫ ---
const int HALL_A = 2;
const int HALL_B = 3;
const int STEER_PIN = A0;
const int MENU_PIN = A1;
const int BTN_STICK = 4;

// --- ПЕРЕМЕННЫЕ ПЕДАЛЕЙ ---
volatile unsigned long lastPulseTime = 0;
volatile unsigned long pulseInterval = 0;
volatile int direction = 0;

float smoothCadence = 0;
unsigned long lastValidInterval = 0;

// --- КНОПКИ ---
bool capsLockActive = false;
bool arrowUpPressed = false;
bool arrowDownPressed = false;
unsigned long btnPressTime = 0;
bool btnWasPressed = false;

int lastMenuState = 0;

void onPulseA() {
  unsigned long now = micros();
  pulseInterval = now - lastPulseTime;
  lastPulseTime = now;

  int b = digitalRead(HALL_B);
  if (b == LOW) direction = -1;
  else direction = 1;
}

void setup() {
  Joystick.setXAxisRange(0, 1023);
  Joystick.begin();
  Keyboard.begin();

  pinMode(HALL_A, INPUT_PULLUP);
  pinMode(HALL_B, INPUT_PULLUP);
  pinMode(MENU_PIN, INPUT);
  pinMode(BTN_STICK, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(HALL_A), onPulseA, FALLING);

  display.begin();
  display.setContrast(50);
  display.clearDisplay();
  display.display();
}

void loop() {
  // 1. СТИК ВЛЕВО/ВПРАВО (руль)
  int steerVal = analogRead(STEER_PIN);
  Joystick.setXAxis(1023 - steerVal);

  // 2. СТИК ВВЕРХ/ВНИЗ (Shift / Ctrl)
  int menuVal = analogRead(MENU_PIN);

  if (menuVal < 300) {
    if (lastMenuState != 1) { Keyboard.press(KEY_LEFT_SHIFT); lastMenuState = 1; }
  } else if (menuVal > 700) {
    if (lastMenuState != 2) { Keyboard.press(KEY_LEFT_CTRL); lastMenuState = 2; }
  } else {
    if (lastMenuState != 0) {
      Keyboard.release(KEY_LEFT_SHIFT);
      Keyboard.release(KEY_LEFT_CTRL);
      lastMenuState = 0;
    }
  }

  // 3. КНОПКА СТИКА (удержание > 2 сек = F)
  int stickBtnState = digitalRead(BTN_STICK);
  if (stickBtnState == LOW) {
    if (!btnWasPressed) {
      btnPressTime = millis();
      btnWasPressed = true;
    } else if (millis() - btnPressTime > 2000) {
      Keyboard.press('f');
      delay(50);
      Keyboard.release('f');
      btnPressTime = millis();
    }
  } else {
    btnWasPressed = false;
  }

  // 4. ПЕДАЛИ И КАДЕНС
  int cadence = 0;
  unsigned long timeSincePulse = micros() - lastPulseTime;

  if (timeSincePulse < 1500000) {
    unsigned long localInterval = pulseInterval;
    if (lastValidInterval > 0 && localInterval > lastValidInterval * 2.5) {
      localInterval = localInterval / 2;
    }
    lastValidInterval = localInterval;

    float rawCadence = 60000000.0 / (localInterval * 6.0);
    rawCadence = constrain(rawCadence, 0, 150);

    smoothCadence = smoothCadence * 0.9 + rawCadence * 0.1;
    cadence = (int)smoothCadence;

    if (direction == 1) {
      // === ВПЕРЁД ===
      if (arrowDownPressed) { Keyboard.release(KEY_DOWN_ARROW); arrowDownPressed = false; }

      if (!arrowUpPressed) {
        Keyboard.press(KEY_UP_ARROW);
        arrowUpPressed = true;
      }

      if (cadence > 55 && !capsLockActive) {
        Keyboard.press(KEY_CAPS_LOCK); delay(50); Keyboard.release(KEY_CAPS_LOCK);
        capsLockActive = true;
      } else if (cadence < 50 && capsLockActive) {
        Keyboard.press(KEY_CAPS_LOCK); delay(50); Keyboard.release(KEY_CAPS_LOCK);
        capsLockActive = false;
      }

    } else if (direction == -1) {
      // === НАЗАД / ТОРМОЗ ===
      if (arrowUpPressed) { Keyboard.release(KEY_UP_ARROW); arrowUpPressed = false; }

      if (pulseInterval < 40000) {          // резкий рывок назад = ручник
        if (arrowDownPressed) { Keyboard.release(KEY_DOWN_ARROW); arrowDownPressed = false; }
      } else {
        if (!arrowDownPressed) {
          Keyboard.press(KEY_DOWN_ARROW);
          arrowDownPressed = true;
        }
      }

    } else {
      if (arrowUpPressed) { Keyboard.release(KEY_UP_ARROW); arrowUpPressed = false; }
      if (arrowDownPressed) { Keyboard.release(KEY_DOWN_ARROW); arrowDownPressed = false; }
    }
  } else {
    // === СТОП (нет импульсов 1.5 с) ===
    smoothCadence = 0;
    lastValidInterval = 0;

    if (arrowUpPressed) { Keyboard.release(KEY_UP_ARROW); arrowUpPressed = false; }
    if (arrowDownPressed) { Keyboard.release(KEY_DOWN_ARROW); arrowDownPressed = false; }

    if (capsLockActive) {
      Keyboard.press(KEY_CAPS_LOCK); delay(50); Keyboard.release(KEY_CAPS_LOCK);
      capsLockActive = false;
    }
  }

  // 5. ДИСПЛЕЙ
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(BLACK);

  display.setCursor(0, 0);
  display.print("CAD: ");
  display.print(cadence);
  display.print(" RPM");

  display.setCursor(0, 15);
  if (direction == 1) display.print("DIR: FORWARD");
  else if (direction == -1) display.print("DIR: BACK");
  else display.print("DIR: STOP");

  display.setCursor(0, 30);
  display.print("Caps: ");
  display.print(capsLockActive ? "ON" : "OFF");

  display.drawRect(0, 41, 84, 6, BLACK);
  int cadWidth = map(cadence, 0, 100, 0, 82);
  display.fillRect(1, 42, constrain(cadWidth, 0, 82), 4, BLACK);

  display.display();
}
