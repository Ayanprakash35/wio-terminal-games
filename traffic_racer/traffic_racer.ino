// DEVICE: Seeed Wio Terminal   |   Arduino IDE board: Seeeduino Wio Terminal
//
// TRAFFIC RACER for the Seeed Wio Terminal
// Board package: "Seeed SAMD Boards". No extra libraries to install.
//
// Tilt                 = steer
// Blue joystick up     = gas        Joystick down = brakes
// Joystick press       = horn       Top left button (C) = horn too
// Top right button (A) = nitro      Clap or shout = nitro too
// Top middle button (B) = pause
// Cover the back (light sensor) for a second = night mode

#include <Wire.h>       // Lets the board talk to the tilt sensor
#include <TFT_eSPI.h>   // Draws on the color screen (comes with the board)

// ---------- SETTINGS TO PLAY WITH ----------
const bool BUZZER_ON = true;       // Use false for silent driving
const int TOP_SPEED = 160;         // Fastest speed without nitro
const int TRAFFIC_SPEED = 50;      // How fast the other cars drive
const int FULL_TILT = 6000;        // Smaller = more sensitive steering
const int CLAP_LEVEL = 400;        // Smaller = claps set off nitro more easily
const int NIGHT_LEVEL = 30;        // Darker than this = night mode

TFT_eSPI tft;                      // The screen
TFT_eSprite pic = TFT_eSprite(&tft);  // Hidden picture: draw here, then show it

// ---------- COLORS ----------
// Mix red, green and blue (each 0-255) into one screen color
#define rgb(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
const uint16_t WHITE = rgb(255, 255, 255);       // White
const uint16_t BLACK = rgb(0, 0, 0);             // Black
const uint16_t RED = rgb(230, 40, 50);           // Red
const uint16_t YELLOW = rgb(255, 210, 60);       // Yellow
const uint16_t ORANGE = rgb(255, 130, 30);       // Orange
const uint16_t GLASS = rgb(40, 60, 85);          // Dark window blue
const uint16_t PAINTS[] = {rgb(60, 130, 240), rgb(245, 245, 245),
                           rgb(250, 190, 40), rgb(60, 190, 120),
                           rgb(170, 90, 220)};   // Colors for other cars

// ---------- BUTTONS ----------
const int NITRO = 0, PAUSE = 1, HORN = 2, STICK = 3, GAS = 4, BRAKE = 5;
const int BUTTONS = 6;                           // How many we use
const int buttonPins[BUTTONS] = {WIO_KEY_A, WIO_KEY_B, WIO_KEY_C,
                                 WIO_5S_PRESS, WIO_5S_UP, WIO_5S_DOWN};
bool held[BUTTONS];                              // Is it held right now?
bool pressed[BUTTONS];                           // Has there been a new press?
unsigned long changedAt[BUTTONS];                // When it last changed

// ---------- ROAD ----------
const int WIDE = 320;         // Screen width
const int TALL = 240;         // Screen height
const int HORIZON = 92;       // The road starts at this height
const int DEPTH = 148;        // The road is this many pixels tall
const int LANE = 66;          // Lanes are at -66, 0 and 66
const float ZOOM = 2.2;       // Pixels per road unit at the bottom
const int CARS = 5;           // Number of other cars

struct Car {                  // What we remember about each car
  float z;                    // How far ahead it is
  float x;                    // Where it is across the road
  int lane;                   // The lane it wants: -1, 0 or 1
  int paint;                  // Which color it is
  bool truck;                 // Is it a tall truck?
  bool polite;                // Does it listen to your horn?
};
Car cars[CARS];               // All the other cars, farthest first

// ---------- GAME MEMORY ----------
int stage = 0;                // 0 = hold level, 1 = tilt left, 2 = driving, 3 = paused
bool knowsLeft = false;       // Has it learned which way is left?
bool hasTilt = false;         // Did we find the tilt sensor?
bool night = false;           // Is it night in the game?
float speed = 0;              // Your speed
float playerX = 0;            // Where you are across the road
float distance = 0;           // How far you have driven
float curve = 0;              // How bent the road is now
float nextCurve = 0;          // The bend it is changing into
float curveEnds = 0;          // Distance where the next bend begins
float heading = 0;            // Slides the mountains sideways
long bonus = 0;               // Points from passing cars
long best = 0;                // Best score since power-on
int passed = 0;               // Cars you have passed
int lives = 3;                // Lives left
int nitros = 3;               // Nitro boosts left
int nextNitro = 10;           // Passing this many cars earns a nitro
unsigned long nitroUntil = 0; // Nitro runs until this time
unsigned long safeUntil = 0;  // You can't crash until this time
unsigned long closeUntil = 0; // Show "CLOSE!" until this time
unsigned long lastFrame = 0;  // When the last picture was made
unsigned long pausedAt = 0;   // When you pressed pause
unsigned long lightSame = 0;  // When the light last agreed with the game

// ---------- TILT AND SOUND MEMORY ----------
const int TILT_ADDRESS = 0x18;  // Where the built-in tilt sensor lives
int tilt[3];                  // Latest reading: x, y and z
int level[3];                 // Reading when held level
int steerAxis = 0;            // Which of x, y, z does the steering
int steerSign = 1;            // Which direction is right
float steer = 0;              // -100 is full left, 100 is full right
int soundLow = 1023;          // Quietest sound in this frame
int soundHigh = 0;            // Loudest sound in this frame
unsigned long deafUntil = 0;  // Ignore the game's own beeps until this time

// ---------- SOUND ----------

void beep(int pitch, int time) {                 // Play a note, don't wait
  if (!BUZZER_ON) return;                        // Silent mode: do nothing
  tone(WIO_BUZZER, pitch, time);                 // Play it
  deafUntil = millis() + time + 250;             // Don't mistake it for a clap
}

// ---------- TILT SENSOR ----------

void tiltWrite(uint8_t where, uint8_t value) {   // Change one sensor setting
  Wire1.beginTransmission(TILT_ADDRESS);         // Call the sensor
  Wire1.write(where);                            // Say which setting
  Wire1.write(value);                            // Say the new value
  Wire1.endTransmission();                       // Hang up
}

bool findTilt() {                                // Look for the sensor
  Wire1.beginTransmission(TILT_ADDRESS);         // Call it
  if (Wire1.endTransmission() != 0) return false;  // Nobody answered
  tiltWrite(0x20, 0x57);                         // Switch on, 100 times a second
  tiltWrite(0x23, 0x88);                         // Use the most precise mode
  delay(30);                                     // Let it wake up
  return true;                                   // Found it
}

void readTilt() {                                // Get x, y and z
  Wire1.beginTransmission(TILT_ADDRESS);         // Call the sensor
  Wire1.write((uint8_t)(0x28 | 0x80));           // Ask for all the readings
  Wire1.endTransmission(false);                  // Keep the line open
  if (Wire1.requestFrom(TILT_ADDRESS, 6) < 6) return;  // No answer: keep the old
  for (int i = 0; i < 3; i++) {                  // For x, y and z
    int low = Wire1.read();                      // First half of the number
    int high = Wire1.read();                     // Second half
    tilt[i] = (int16_t)((high << 8) | low);      // Join the halves
  }
}

bool learnLeft() {                               // Work out which way is left
  int biggest = 0;                               // Biggest change so far
  for (int i = 0; i < 3; i++) {                  // Check x, y and z
    int change = tilt[i] - level[i];             // Change since held level
    if (abs(change) > biggest) {                 // Bigger than the others?
      biggest = abs(change);                     // Remember it
      steerAxis = i;                             // Steer with this one
      steerSign = change < 0 ? 1 : -1;           // Left must be negative
    }
  }
  return biggest > 2000;                         // Was it tilted enough?
}

void readSteering() {                            // Turn tilt into steering
  readTilt();                                    // Fresh reading
  float amount = (tilt[steerAxis] - level[steerAxis]) * steerSign;  // Tilt
  amount = constrain(amount * 100 / FULL_TILT, -100.0f, 100.0f);    // Limit it
  if (fabsf(amount) < 10) amount = 0;            // Ignore shaky hands
  steer += (amount - steer) * 0.35f;             // Smooth it out
}

// ---------- OTHER CONTROLS ----------

void senseInputs() {                             // Buttons and microphone
  for (int i = 0; i < BUTTONS; i++) {            // Check every button
    bool down = digitalRead(buttonPins[i]) == LOW;  // On this board LOW = held
    if (down != held[i] && millis() - changedAt[i] > 20) {  // Really changed?
      held[i] = down;                            // Remember the new state
      changedAt[i] = millis();                   // Remember when
      if (down) pressed[i] = true;               // Just pressed: note it
    }
  }
  for (int i = 0; i < 100; i++) {                // Listen 100 times
    int sound = analogRead(WIO_MIC);             // Take a sound reading
    if (sound < soundLow) soundLow = sound;      // Keep the lowest
    if (sound > soundHigh) soundHigh = sound;    // Keep the highest
  }
}

bool wasPressed(int button) {                    // Was there a new press?
  bool answer = pressed[button];                 // Save the answer
  pressed[button] = false;                       // Use each press only once
  return answer;                                 // Give the answer
}

bool startPressed() {                            // Any main button will do
  bool any = false;                              // None yet
  for (int i = 0; i < 4; i++) {                  // A, B, C and joystick press
    if (wasPressed(i)) any = true;               // This one was
  }
  return any;                                    // Give the answer
}

bool heardClap() {                               // Was there a loud noise?
  bool loud = soundHigh - soundLow > CLAP_LEVEL; // Big wobble means loud
  soundLow = 1023;                               // Reset for the next picture
  soundHigh = 0;                                 // Reset this too
  return loud && millis() > deafUntil;           // Ignore our own beeps
}

void checkNight() {                              // Day or night?
  int light = analogRead(WIO_LIGHT);             // Measure the light
  bool dark = light < (night ? NIGHT_LEVEL + 20 : NIGHT_LEVEL);  // Dark now?
  if (dark == night) lightSame = millis();       // Nothing has changed
  if (millis() - lightSame > 1000) night = dark; // Changed for a whole second
}

// ---------- GAME RULES ----------

long getScore() {                                // Work out the score
  return (long)(distance / 20) + bonus;          // Distance plus bonuses
}

void newCar(int i) {                             // Put a car far ahead
  float farthest = 250;                          // Never closer than this
  for (int j = 0; j < CARS; j++) {               // Look at the other cars
    if (j != i && cars[j].z > farthest) farthest = cars[j].z;  // Farthest one
  }
  int gap = passed > 90 ? 110 : 200 - passed;    // Traffic gets busier
  cars[i].z = farthest + gap + random(80);       // Go behind that one
  cars[i].lane = random(-1, 2);                  // Pick a lane
  cars[i].x = cars[i].lane * LANE;               // Start in that lane
  cars[i].paint = random(5);                     // Pick a color
  cars[i].truck = random(4) == 0;                // 1 in 4 is a truck
  cars[i].polite = random(3) > 0;                // 2 in 3 are polite
}

void startGame() {                               // Begin a new drive
  speed = playerX = distance = 0;                // Standing still, mid-road
  curve = nextCurve = heading = steer = 0;       // Straight road
  curveEnds = 800;                               // First bend after a while
  bonus = 0;                                     // No bonus yet
  passed = 0;                                    // No cars passed
  lives = 3;                                     // Full lives
  nitros = 3;                                    // Full nitro
  nextNitro = 10;                                // Next one after 10 cars
  nitroUntil = closeUntil = 0;                   // Nothing is running
  safeUntil = millis() + 1500;                   // Safe for a moment
  for (int i = 0; i < CARS; i++) cars[i].z = 0;  // Forget the old cars
  for (int i = 0; i < CARS; i++) newCar(i);      // Send in new ones
  for (int i = 0; i < BUTTONS; i++) pressed[i] = false;  // Forget old presses
  stage = 2;                                     // Drive!
  beep(880, 200);                                // Start signal
  lastFrame = millis();                          // Start the clock
}

void gameOver() {                                // No lives left
  if (getScore() > best) best = getScore();      // New record?
  for (int p = 500; p >= 100; p -= 50) {         // Slide the pitch down
    beep(p, 60);                                 // Sad note
    delay(70);                                   // Wait for it
  }
  delay(500);                                    // Think about your driving
  senseInputs();                                 // Update the buttons
  for (int i = 0; i < BUTTONS; i++) pressed[i] = false;  // Forget old presses
  stage = 0;                                     // Back to the menu
}

void crash() {                                   // You hit somebody
  lives--;                                       // Lose a life
  speed = 0;                                     // Full stop
  nitroUntil = 0;                                // Nitro off
  for (int i = 0; i < 6; i++) {                  // Crunch!
    digitalWrite(LED_BUILTIN, i % 2 == 0 ? HIGH : LOW);  // Flash the LED
    beep(random(80, 300), 50);                   // Crunchy noise
    delay(55);                                   // Wait for it
  }
  digitalWrite(LED_BUILTIN, LOW);                // LED off
  safeUntil = millis() + 2500;                   // Safe for 2.5 seconds
  lastFrame = millis();                          // Don't count the pause
  if (lives == 0) gameOver();                    // That was the last one
}

void honk() {                                    // Use the horn
  beep(420, 180);                                // Beep beep
  for (int i = CARS - 1; i >= 0; i--) {          // Start with the nearest car
    if (cars[i].z < 25 || cars[i].z > 300) continue;     // Too near or too far
    if (fabsf(cars[i].x - playerX) > 45) continue;       // Not in your way
    if (cars[i].polite) {                                // Does it listen?
      if (cars[i].lane == 0) cars[i].lane = random(2) * 2 - 1;  // Go to a side
      else cars[i].lane = 0;                             // Or to the middle
    }
    return;                                      // Only one car hears you
  }
}

void sortCars() {                                // Put the farthest car first
  for (int i = 0; i < CARS - 1; i++) {           // Compare each car...
    for (int j = i + 1; j < CARS; j++) {         // ...with all later ones
      if (cars[j].z > cars[i].z) {               // Wrong order?
        Car saved = cars[i];                     // Remember this one
        cars[i] = cars[j];                       // Swap, part 1
        cars[j] = saved;                         // Swap, part 2
      }
    }
  }
}

void drive(float dt) {                           // dt = seconds since last time
  // --- Speed ---
  bool nitro = millis() < nitroUntil;            // Is nitro burning?
  bool braking = held[BRAKE];                    // Joystick down?
  float goal = 0;                                // No gas: roll to a stop
  float change = 25;                             // Rolling slows you gently
  if (held[GAS]) { goal = TOP_SPEED; change = 60; }       // Gas
  if (nitro) { goal = TOP_SPEED + 80; change = 200; }     // Nitro
  if (fabsf(playerX) > 105 && goal > 40) goal = 40;       // Grass is slow
  if (goal < speed && goal > 0) change = 80;     // Too fast: slow down quicker
  if (braking) { goal = 0; change = 220; }       // Brakes win
  speed += constrain(goal - speed, -change * dt, change * dt);  // Do it
  bool lit = braking || (nitro && millis() % 100 < 50);   // Brake or nitro
  digitalWrite(LED_BUILTIN, lit ? HIGH : LOW);   // Show it on the LED

  // --- Road ---
  float moved = speed * 1.5f * dt;               // How far you went
  distance += moved;                             // Add it up
  if (distance > curveEnds) {                    // Time for a new bend?
    nextCurve = random(-120, 121);               // Pick one
    curveEnds = distance + random(400, 1200);    // And how long it lasts
  }
  curve += (nextCurve - curve) * dt;             // Bend the road slowly
  heading += curve * moved * 0.0012f;            // Turn the mountains

  // --- Steering ---
  float grip = speed > 90 ? 1.5f : speed / 60;   // No steering when stopped
  playerX += steer * grip * 1.4f * dt;           // Steer
  playerX -= curve * speed * 0.0035f * dt;       // Bends push you outwards
  playerX = constrain(playerX, -140.0f, 140.0f); // Stay near the road

  // --- Traffic ---
  float closer = (speed - TRAFFIC_SPEED) * 1.5f * dt;  // How much you gain
  if (closer > 30) closer = 30;                  // Never skip through a car
  if (closer < 0 && cars[CARS - 1].z > 400) closer = 0;  // Traffic waits

  for (int i = 0; i < CARS; i++) {               // Update every car
    Car &c = cars[i];                            // Call this one c
    c.z -= closer;                               // Move it
    float side = c.lane * LANE - c.x;            // Distance to its lane
    c.x += constrain(side, -90 * dt, 90 * dt);   // Slide towards it

    if (c.z > 130 && c.z < 350 && passed >= 10 && random(500) == 0) {
      c.lane = c.lane == 0 ? random(2) * 2 - 1 : 0;  // Surprise lane change
    }

    float gap = fabsf(c.x - playerX);            // Sideways distance to you
    if (c.z < 20 && c.z > -15 && gap < 40 && millis() > safeUntil) {  // Hit?
      crash();                                   // Ouch
      return;                                    // Skip the rest
    }
    if (c.z < -20) {                             // Did you pass it?
      passed++;                                  // Count it
      bonus += 10;                               // 10 points
      if (gap < 60 && millis() > safeUntil) {    // Was it very close?
        bonus += 25;                             // Extra points
        closeUntil = millis() + 800;             // Show the message
        beep(1200, 40);                          // Whoosh
      }
      if (passed >= nextNitro) {                 // Passed enough cars?
        nextNitro += 10;                         // Next one in 10 more
        if (nitros < 5) nitros++;                // Earn a nitro, 5 at most
      }
      newCar(i);                                 // Send it far ahead again
    }
  }
  sortCars();                                    // Keep farthest first
}

// ---------- DRAWING ----------

int roadMiddle(int d) {                          // Middle of the road at depth d
  float far = d < DEPTH ? 1 - (float)d / DEPTH : 0;   // 1 = horizon, 0 = here
  float bend = curve * far * far;                // Bends show in the distance
  return WIDE / 2 + bend - playerX * ZOOM * d / DEPTH;  // Follow you
}

void drawSky() {                                 // Sky, sun or moon, mountains
  for (int y = 0; y < HORIZON; y += 4) {         // Bands from top to horizon
    uint16_t color = night ? rgb(6 + y / 6, 8 + y / 5, 30 + y / 2)
                           : rgb(60 + y * 2, 140 + y, 235);  // Fade downwards
    pic.fillRect(0, y, WIDE, 4, color);          // One band
  }
  int slide = (int)heading;                      // How far you have turned
  int sunX = 230 - slide / 4 % 200;              // The sun moves very slowly
  if (night) {                                   // Night sky
    for (int i = 0; i < 30; i++) {               // 30 stars
      pic.drawPixel((i * 73 + 11) % WIDE, 28 + (i * 37) % 45, WHITE);  // A star
    }
    pic.fillCircle(sunX, 50, 11, rgb(240, 240, 215));  // Moon
    pic.fillCircle(sunX + 5, 47, 10, rgb(14, 18, 55)); // Bite out of the moon
  } else {                                       // Day
    pic.fillCircle(sunX, 50, 13, rgb(255, 235, 130));  // Sun
  }
  uint16_t rock = night ? rgb(25, 30, 60) : rgb(110, 130, 175);  // Mountains
  for (int i = -1; i < 6; i++) {                 // Enough to fill the width
    int x = i * 80 - ((slide % 80) + 80) % 80;   // Slide them sideways
    pic.fillTriangle(x, HORIZON, x + 45, HORIZON - 30, x + 90, HORIZON, rock);
    pic.fillTriangle(x + 40, HORIZON, x + 75, HORIZON - 17, x + 115, HORIZON, rock);
  }
}

void drawRoad() {                                // Grass, road and lines
  int offset = (long)distance % 80;              // Makes the stripes move
  for (int d = 0; d < DEPTH; d++) {              // Every row below the horizon
    int y = HORIZON + d;                         // Row on the screen
    int half = 100 * ZOOM * d / DEPTH;           // Half the road's width
    int middle = roadMiddle(d);                  // Middle of the road
    int z = 60 * DEPTH / (d + 1) - 60;           // How far away this row is
    bool stripe = ((z + offset) / 40) % 2 == 0;  // Light or dark stripe?
    uint16_t grass, road;                        // Colors for this row
    if (night) {                                 // Night colors
      grass = stripe ? rgb(12, 42, 30) : rgb(8, 32, 24);
      road = rgb(32, 34, 44);
    } else {                                     // Day colors
      grass = stripe ? rgb(95, 180, 80) : rgb(80, 160, 70);
      road = stripe ? rgb(98, 100, 108) : rgb(92, 94, 102);
    }
    pic.drawFastHLine(0, y, WIDE, grass);        // Grass all the way across
    int edge = 1 + d / 14;                       // Curb gets wider when nearer
    pic.drawFastHLine(middle - half - edge, y, (half + edge) * 2,
                      stripe ? RED : WHITE);     // Red and white curb
    pic.drawFastHLine(middle - half, y, half * 2, road);  // The road
    if (night && d > 40 && d < 135) {            // Headlight glow
      int glow = 26 + (135 - d) / 3;             // Wider further away
      pic.drawFastHLine(WIDE / 2 - glow, y, glow * 2, rgb(78, 78, 72));
    }
    if (stripe) {                                // Dashed lane lines
      int line = 1 + d / 35;                     // Thicker when nearer
      pic.drawFastHLine(middle - half / 3 - line / 2, y, line, WHITE);
      pic.drawFastHLine(middle + half / 3 - line / 2, y, line, WHITE);
    }
  }
}

void drawTrees() {                               // Trees beside the road
  int offset = (long)distance % 240;             // They move as you drive
  for (int i = 5; i >= 0; i--) {                 // Farthest first
    float z = i * 120 - offset % 120;            // How far away
    if (z < -25) continue;                       // Already behind you
    float near = 60 / (z + 60);                  // 1 = here, 0 = far away
    int d = DEPTH * near;                        // Rows below the horizon
    int size = 70 * near;                        // Tree size
    int side = (i + offset / 120) % 2 ? 1 : -1;  // Left, right, left...
    int x = roadMiddle(d) + side * 165 * ZOOM * near;  // Beside the road
    int y = HORIZON + d;                         // Bottom of the trunk
    uint16_t leaf = night ? rgb(10, 50, 35) : rgb(35, 120, 60);  // Leaves
    pic.fillRect(x - size / 12, y - size / 3, size / 6 + 1, size / 3, rgb(95, 65, 45));
    pic.fillTriangle(x - size / 2, y - size / 4, x + size / 2, y - size / 4,
                     x, y - size, leaf);         // Bottom leaves
    pic.fillTriangle(x - size / 3, y - size * 2 / 3, x + size / 3, y - size * 2 / 3,
                     x, y - size * 5 / 4, leaf); // Top leaves
  }
}

void drawVehicle(int x, int bottom, int w, bool truck, uint16_t paint, bool brakes) {
  int h = truck ? w : w * 6 / 10;                // Trucks are taller
  int top = bottom - h;                          // Top edge
  int wheel = h / 6 + 1;                         // Wheel height
  pic.fillRect(x - w / 2, bottom - wheel, w, wheel, night ? BLACK : rgb(45, 45, 52));
  pic.fillRect(x - w / 2 + 1, bottom - wheel, w / 5, wheel + w / 20, BLACK);
  pic.fillRect(x + w / 2 - w / 5 - 1, bottom - wheel, w / 5, wheel + w / 20, BLACK);
  if (truck) {                                   // Truck: one big box
    pic.fillRect(x - w / 2, top, w, h - wheel, paint);          // The box
    pic.drawFastVLine(x, top + h / 12, h * 2 / 3, BLACK);       // Door line
    pic.fillRect(x - w / 2, top, w, h / 14, rgb(90, 90, 100));  // Top edge
  } else {                                       // Car: roof, window, body
    pic.fillRoundRect(x - w * 3 / 8, top, w * 3 / 4, h * 2 / 3, w / 10, paint);
    pic.fillRect(x - w * 3 / 10, top + h / 10, w * 3 / 5, h / 3, GLASS);
    pic.fillRoundRect(x - w / 2, top + h * 9 / 20, w, h * 2 / 5, w / 14, paint);
  }
  if (w < 8) return;                             // Too small for details
  uint16_t lamp = brakes || night ? rgb(255, 30, 40) : rgb(150, 20, 30);  // Lights
  int lampY = bottom - wheel - h / 5;            // Height of the lights
  pic.fillRect(x - w / 2 + w / 20, lampY, w / 6, h / 9 + 1, lamp);          // Left
  pic.fillRect(x + w / 2 - w / 20 - w / 6, lampY, w / 6, h / 9 + 1, lamp);  // Right
}

void drawPlayer() {                              // Your car
  if (millis() < safeUntil && millis() / 100 % 2) return;  // Blink after a crash
  int x = WIDE / 2 + steer / 9;                  // Lean into the turn
  if (millis() < nitroUntil) {                   // Nitro flames
    int flame = 6 + millis() / 30 % 3 * 4;       // Flickering size
    for (int side = -1; side <= 1; side += 2) {  // Left and right pipe
      int fx = x + side * 18;                    // Where the pipe is
      pic.fillTriangle(fx - 6, 226, fx + 6, 226, fx, 226 + flame, ORANGE);
      pic.fillTriangle(fx - 3, 226, fx + 3, 226, fx, 226 + flame / 2, YELLOW);
    }
  }
  drawVehicle(x, 226, 84, false, RED, held[BRAKE]);  // The car
  pic.fillRect(x - 13, 207, 26, 8, WHITE);       // Number plate
}

void drawTraffic() {                             // All cars, and you
  bool drawnPlayer = false;                      // Not drawn yet
  for (int i = 0; i < CARS; i++) {               // Farthest first
    if (cars[i].z > 900) continue;               // Too far to see
    if (cars[i].z < 8 && !drawnPlayer) {         // This one is nearer than you?
      drawPlayer();                              // Then draw you first
      drawnPlayer = true;                        // Only once
    }
    float near = 60 / (cars[i].z + 60);          // 1 = right here, 0 = far away
    int d = DEPTH * near;                        // Rows below the horizon
    int x = roadMiddle(d) + cars[i].x * ZOOM * near;  // Place on the road
    int w = 96 * near;                           // Size on the screen
    drawVehicle(x, HORIZON + d, w < 4 ? 4 : w, cars[i].truck,
                PAINTS[cars[i].paint], false);   // Draw it
  }
  if (!drawnPlayer) drawPlayer();                // You are the nearest
}

void words(const char *text, int x, int y, int font, uint16_t color) {  // Write text
  pic.setTextColor(color);                       // Pick the color
  pic.drawString(text, x, y, font);              // Font 2 is small, 4 is big
}

void drawTopBar() {                              // Speed, score, nitro, lives
  char text[24];                                 // Space for some words
  pic.fillRect(0, 0, WIDE, 24, rgb(20, 22, 32)); // Dark bar
  snprintf(text, sizeof(text), "%d km/h", (int)speed);  // Speed
  words(text, 6, 4, 2, WHITE);                   // Write it
  snprintf(text, sizeof(text), "Score %ld", getScore());  // Score
  words(text, 84, 4, 2, YELLOW);                 // Write it
  for (int i = 0; i < nitros; i++) {             // One flame per nitro
    pic.fillTriangle(190 + i * 12, 18, 198 + i * 12, 18, 194 + i * 12, 5, ORANGE);
  }
  for (int i = 0; i < lives; i++) {              // One small car per life
    pic.fillRect(262 + i * 19, 6, 9, 5, RED);    // Roof
    pic.fillRect(259 + i * 19, 11, 15, 6, RED);  // Body
  }
}

void drawDriving() {                             // The whole driving picture
  drawSky();                                     // Farthest away first
  drawRoad();                                    // Then the road
  drawTrees();                                   // Then the trees
  drawTraffic();                                 // Then the cars
  drawTopBar();                                  // Numbers on top
  if (millis() < closeUntil) words("CLOSE! +25", 95, 36, 4, YELLOW);  // Near miss
  if (stage == 3) {                              // Paused?
    pic.fillRect(60, 80, 200, 70, rgb(20, 22, 32));     // Dark box
    words("PAUSED", 108, 90, 4, WHITE);                 // Say so
    words("Press the middle button", 82, 124, 2, WHITE);  // How to go on
  }
  pic.pushSprite(0, 0);                          // Show the finished picture
}

void drawMenu() {                                // Start and setup screens
  char text[40];                                 // Space for some words
  pic.fillSprite(rgb(20, 22, 32));               // Dark background
  for (int i = 0; i < 16; i++) {                 // Red and white stripe
    pic.fillRect(i * 20, 50, 20, 6, i % 2 ? WHITE : RED);
  }
  words("TRAFFIC RACER", 58, 16, 4, YELLOW);     // Title
  if (!hasTilt) {                                // No sensor?
    words("Tilt sensor not found", 20, 80, 2, WHITE);  // Say so
  } else if (stage == 0) {                       // First step
    snprintf(text, sizeof(text), "Score %ld     Best %ld", getScore(), best);
    words(text, 20, 68, 2, WHITE);               // Scores
    words("Joystick up: gas     Down: brake", 20, 94, 2, WHITE);
    words("Right button or clap: nitro", 20, 114, 2, WHITE);
    words("Left button: horn     Middle: pause", 20, 134, 2, WHITE);
    words("Hold it level,", 20, 168, 4, YELLOW);
    words("press a top button", 20, 198, 4, YELLOW);
  } else {                                       // Second step
    words("Tilt it LEFT", 20, 80, 4, YELLOW);
    words("like a steering wheel.", 20, 110, 4, WHITE);
    words("Hold it there and", 20, 160, 4, WHITE);
    words("press a top button", 20, 190, 4, WHITE);
  }
  pic.pushSprite(0, 0);                          // Show the finished picture
}

// ---------- MAIN PROGRAM ----------

void setup() {                                   // Runs once at the start
  for (int i = 0; i < BUTTONS; i++) pinMode(buttonPins[i], INPUT_PULLUP);
  pinMode(WIO_MIC, INPUT);                       // Microphone is listened to
  pinMode(WIO_LIGHT, INPUT);                     // Light sensor is read
  pinMode(WIO_BUZZER, OUTPUT);                   // Buzzer sends sound out
  pinMode(LED_BUILTIN, OUTPUT);                  // LED sends light out
  tft.begin();                                   // Start the screen
  tft.setRotation(3);                            // Joystick at the bottom right
  tft.fillScreen(BLACK);                         // Clear it
  pic.setColorDepth(16);                         // Try full color first
  if (pic.createSprite(WIDE, TALL) == nullptr) { // Not enough memory?
    pic.setColorDepth(8);                        // Use fewer colors
    pic.createSprite(WIDE, TALL);                // And try again
  }
  Wire1.begin();                                 // Start the tilt sensor's line
  Wire1.setClock(400000);                        // Talk quickly
  hasTilt = findTilt();                          // Find the tilt sensor
}

void loop() {                                    // Runs forever
  senseInputs();                                 // Buttons and microphone

  if (stage < 2) {                               // In the menu?
    drawMenu();                                  // Show it
    if (!hasTilt) hasTilt = findTilt();          // Sensor missing? Try again
    if (!startPressed() || !hasTilt) return;     // Wait for a button
    readTilt();                                  // How is it held?
    if (stage == 0) {                            // Held level
      for (int i = 0; i < 3; i++) level[i] = tilt[i];  // Remember level
      randomSeed(micros());                      // Your timing shuffles traffic
      if (knowsLeft) startGame();                // Already set up: drive
      else stage = 1;                            // Otherwise learn left
      beep(600, 60);                             // Click
    } else if (learnLeft()) {                    // Tilted far enough?
      knowsLeft = true;                          // Learned it
      startGame();                               // Drive!
    } else {                                     // Not tilted enough
      beep(200, 150);                            // Wrong: try again
    }
    return;                                      // Skip the driving part
  }

  if (wasPressed(PAUSE)) {                       // Pause button?
    if (stage == 2) {                            // Driving: take a break
      pausedAt = millis();                       // Remember when
      stage = 3;                                 // Paused
    } else {                                     // Paused: drive on
      unsigned long away = millis() - pausedAt;  // How long was the break?
      nitroUntil += away;                        // Don't let nitro,
      safeUntil += away;                         // crash safety
      closeUntil += away;                        // or messages run out
      for (int i = 0; i < BUTTONS; i++) pressed[i] = false;  // Forget presses
      stage = 2;                                 // Driving again
    }
    digitalWrite(LED_BUILTIN, LOW);              // LED off
    lastFrame = millis();                        // Don't count the break
  }
  if (stage == 3) {                              // Paused?
    drawDriving();                               // Keep showing the picture
    return;                                      // But don't move anything
  }

  unsigned long now = millis();                  // What time is it?
  float dt = (now - lastFrame) / 1000.0f;        // Seconds since last time
  if (dt > 0.2f) dt = 0.2f;                      // Never jump too far
  lastFrame = now;                               // Remember for next time

  readSteering();                                // Tilt
  checkNight();                                  // Light sensor
  bool horn = wasPressed(HORN);                  // Top left button?
  if (wasPressed(STICK) || horn) honk();         // Or joystick press: horn
  bool boost = wasPressed(NITRO);                // Top right button?
  if (heardClap()) boost = true;                 // Or a clap?
  if (boost && nitros > 0 && now >= nitroUntil) {  // Nitro!
    nitros--;                                    // Use one up
    nitroUntil = now + 2000;                     // Burn for 2 seconds
    beep(1500, 150);                             // Whoosh
  }

  drive(dt);                                     // Move everything
  if (stage == 2) drawDriving();                 // Show the result
}
