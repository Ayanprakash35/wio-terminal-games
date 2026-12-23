// DEVICE: Seeed Wio Terminal   |   Arduino IDE board: Seeeduino Wio Terminal
//
// GREMLIN KART for the Seeed Wio Terminal
// Board package: "Seeed SAMD Boards". No extra libraries to install.
//
// The kart drives forward by itself.
// Tilt, or joystick left/right = steer     Joystick down = brake
// Top right button (A), held   = drift: hold it in a bend, let go for a boost
// Top left button (C)          = use your item (joystick up works too)
// Top middle button (B)        = pause
//
// Items:  chili = speed boost      slime = drop it behind you
//         sock  = hits the kart ahead      bubble = protects you

#include <Wire.h>       // Lets the board talk to the tilt sensor
#include <TFT_eSPI.h>   // Draws on the color screen (comes with the board)

// ---------- SETTINGS TO PLAY WITH ----------
const bool BUZZER_ON = true;      // Use false for silent racing
const int LAPS = 3;               // Laps in a race
const float TOP_SPEED = 150;      // Your normal top speed
const float RIVAL_SPEED = 134;    // Lower = easier rivals
const float TURNING = 1.9;        // Higher = sharper steering
const int FULL_TILT = 6000;       // Smaller = more sensitive tilting

// ---------- SIZES ----------
const int WIDE = 320;             // Screen width
const int TALL = 240;             // Screen height
const int HORIZON = 84;           // Where the ground begins
const int CELLS = 128;            // The map is 128 x 128 squares
const int CELL = 8;               // Each square is 8 units wide
const int POINTS = 160;           // Points along the middle of the track
const float ROAD = 38;            // Half the road's width
const float CAMERA_UP = 34;       // Camera height
const float CAMERA_BACK = 62;     // Camera distance behind you
const float LENS = 200;           // Bigger = more zoomed in

const int KARTS = 4;              // You and 3 rivals
const int JARS = 9;               // Item jars on the track
const int SLIMES = 6;             // Most slime puddles at once
const int SOCKS = 3;              // Most flying socks at once
const int PLANTS = 24;            // Most decorations

// ---------- THINGS IN THE GAME ----------
struct Kart {                     // Everything about one kart
  float x, y;                     // Where it is
  float angle;                    // Which way it points
  float speed;                    // How fast it goes
  int travel;                     // Track points passed since the start
  int item;                       // 0 none, 1 chili, 2 slime, 3 sock, 4 bubble
  float lane;                     // Rivals: which side they like
  unsigned long useAt;            // Rivals: when to use the item
  unsigned long spinUntil;        // Spinning until this time
  unsigned long boostUntil;       // Boosting until this time
  unsigned long bubbleUntil;      // Protected until this time
  unsigned long finishedAt;       // Finish time, or 0
};
struct Thing {                    // A jar, slime, sock or decoration
  float x, y;                     // Where it is
  bool on;                        // Is it there?
  int target;                     // Socks: which kart it chases
  unsigned long time;             // Jars: back at. Slime and socks: see below
};
struct Seen {                     // Something the camera can see
  float ahead, side;              // Position compared to the camera
  int kind, number;               // What it is, and which one
};

Kart karts[KARTS];                // karts[0] is you
Thing jars[JARS];                 // Item jars
Thing slimes[SLIMES];             // Slime puddles
Thing socks[SOCKS];               // Flying socks
Thing plants[PLANTS];             // Decorations
Seen seen[KARTS + JARS + SLIMES + SOCKS + PLANTS];  // What to draw

// ---------- COLORS ----------
// Mix red, green and blue (each 0-255) into one screen color
#define rgb(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
const uint16_t WHITE = rgb(255, 255, 255), BLACK = rgb(0, 0, 0);
const uint16_t YELLOW = rgb(255, 215, 70), ORANGE = rgb(255, 130, 30);
const uint16_t DARK = rgb(24, 22, 36), PINK = rgb(255, 120, 170);
const uint16_t SLIME = rgb(150, 230, 40), RUBBER = rgb(35, 35, 42);
const uint16_t BODY[KARTS] = {rgb(140, 70, 220), rgb(240, 130, 40),
                              rgb(40, 170, 200), rgb(230, 80, 130)};  // Karts
const uint16_t SKIN[KARTS] = {rgb(110, 200, 90), rgb(220, 200, 90),
                              rgb(150, 160, 230), rgb(200, 140, 110)};  // Gremlins
const char *NAMES[KARTS] = {"YOU", "FANG", "GRUB", "PICKLE"};

// Ground colors for each track: ground 1, ground 2, road 1, road 2,
// curb 1, curb 2, start line 1, start line 2, boost pad
const uint16_t FLOORS[3][9] = {
  {rgb(70, 120, 70), rgb(60, 106, 64), rgb(132, 110, 90), rgb(124, 102, 84),
   rgb(230, 200, 90), rgb(90, 60, 110), WHITE, BLACK, ORANGE},
  {rgb(205, 230, 245), rgb(190, 218, 238), rgb(110, 140, 180), rgb(102, 132, 172),
   rgb(60, 90, 160), rgb(250, 250, 255), WHITE, BLACK, ORANGE},
  {rgb(190, 135, 85), rgb(180, 126, 78), rgb(240, 238, 225), rgb(225, 226, 222),
   rgb(70, 110, 210), rgb(220, 80, 80), WHITE, BLACK, ORANGE}
};
const uint16_t SKIES[3] = {rgb(150, 110, 170), rgb(90, 130, 190), rgb(90, 80, 100)};
const uint16_t HILLS[3] = {rgb(80, 70, 110), rgb(150, 185, 220), rgb(60, 54, 74)};
const char *TRACKS[3] = {"SOGGY SOCK SWAMP", "LEFTOVER GLACIER", "HOMEWORK HIGHWAY"};

// ---------- TRACK SHAPES: corner points, joined into a smooth loop ----------
const int CORNERS = 12;
const int SHAPES[3][CORNERS][2] = {
  {{150, 520}, {170, 270}, {370, 150}, {560, 270}, {760, 150}, {890, 320},
   {760, 500}, {880, 720}, {700, 880}, {520, 700}, {330, 870}, {170, 740}},
  {{140, 500}, {140, 200}, {360, 130}, {470, 330}, {620, 460}, {700, 200},
   {890, 200}, {890, 500}, {800, 740}, {620, 880}, {400, 760}, {200, 820}},
  {{130, 560}, {240, 400}, {140, 200}, {350, 130}, {600, 170}, {880, 140},
   {870, 360}, {620, 400}, {620, 590}, {880, 660}, {760, 880}, {300, 860}}
};

// ---------- GAME MEMORY ----------
TFT_eSPI tft;                         // The screen
TFT_eSprite pic = TFT_eSprite(&tft);  // Hidden picture: draw here, then show it
uint16_t *pixels = nullptr;           // The hidden picture's memory
uint8_t ground[CELLS][CELLS / 2];     // The map: two squares in each number
float pathX[POINTS], pathY[POINTS];   // The middle of the track
int track = 0;                        // Which track
int stage = 0;    // 0 menu, 1 tilt left, 2 racing, 3 paused, 4 results
bool useTilt = false;                 // Steering by tilting?
bool hasTilt = false;                 // Did we find the tilt sensor?
bool knowsLeft = false;               // Has it learned which way is left?
float steer = 0;                      // -1 is full left, 1 is full right
float viewAngle = 0;                  // Which way the camera looks
float drift = 0;                      // How long you have been drifting
unsigned long raceStart = 0;          // When the race starts
unsigned long lastFrame = 0;          // When the last picture was made
unsigned long pausedAt = 0;           // When you pressed pause
int lastCount = 0;                    // Last countdown number shown
unsigned long bestTime[3] = {0, 0, 0};  // Best times since power-on

// ---------- TILT AND BUTTONS ----------
const int TILT_ADDRESS = 0x18;        // Where the built-in tilt sensor lives
int tilt[3], level[3];                // Reading now, and when held level
int steerAxis = 0, steerSign = 1;     // How tilting turns into steering
const int DRIFT = 0, PAUSE = 1, USE = 2, STICK = 3;     // Button numbers
const int UP = 4, DOWN = 5, LEFT = 6, RIGHT = 7;        // Joystick numbers
const int BUTTONS = 8;                // How many there are
const int buttonPins[BUTTONS] = {WIO_KEY_A, WIO_KEY_B, WIO_KEY_C, WIO_5S_PRESS,
                                 WIO_5S_UP, WIO_5S_DOWN, WIO_5S_LEFT, WIO_5S_RIGHT};
bool held[BUTTONS];                   // Is it held right now?
bool pressed[BUTTONS];                // Has there been a new press?
unsigned long changedAt[BUTTONS];     // When it last changed

// ---------- SMALL HELPERS ----------

void beep(int pitch, int time) {                 // Play a note, don't wait
  if (BUZZER_ON) tone(WIO_BUZZER, pitch, time);  // Only if sound is on
}

float limit(float value, float low, float high) {  // Keep a number in range
  if (value < low) return low;                   // Too small
  if (value > high) return high;                 // Too big
  return value;                                  // Just right
}

float turnBetween(float from, float to) {        // Shortest turn between angles
  float turn = to - from;                        // The difference
  while (turn > PI) turn -= 2 * PI;              // Too far right: go left
  while (turn < -PI) turn += 2 * PI;             // Too far left: go right
  return turn;                                   // Between -PI and PI
}

float gapBetween(float x1, float y1, float x2, float y2) {  // Distance
  return sqrtf((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2));
}

int wrap(int point) {                            // Track points go in a loop
  return ((point % POINTS) + POINTS) % POINTS;   // Always 0 to 159
}

float pathAngle(int point) {                     // Track direction at a point
  int a = wrap(point - 1), b = wrap(point + 1);  // The points around it
  return atan2f(pathY[b] - pathY[a], pathX[b] - pathX[a]);  // Their direction
}

// ---------- BUTTONS AND TILT ----------

void senseButtons() {                            // Look at every button
  for (int i = 0; i < BUTTONS; i++) {            // One at a time
    bool down = digitalRead(buttonPins[i]) == LOW;  // On this board LOW = held
    if (down != held[i] && millis() - changedAt[i] > 20) {  // Really changed?
      held[i] = down;                            // Remember the new state
      changedAt[i] = millis();                   // Remember when
      if (down) pressed[i] = true;               // Just pressed: note it
    }
  }
}

bool wasPressed(int button) {                    // Was there a new press?
  bool answer = pressed[button];                 // Save the answer
  pressed[button] = false;                       // Use each press only once
  return answer;                                 // Give the answer
}

void forgetPresses() {                           // Ignore old presses
  for (int i = 0; i < BUTTONS; i++) pressed[i] = false;  // Clear them all
}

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

void readSteering() {                            // Work out the steering
  float goal = 0;                                // Straight ahead
  if (useTilt) {                                 // Tilting?
    readTilt();                                  // Fresh reading
    goal = (float)(tilt[steerAxis] - level[steerAxis]) * steerSign / FULL_TILT;
    if (fabsf(goal) < 0.1f) goal = 0;            // Ignore shaky hands
  }
  if (held[LEFT]) goal = -1;                     // The joystick always works
  if (held[RIGHT]) goal = 1;                     // In both directions
  steer += (limit(goal, -1, 1) - steer) * 0.35f; // Smooth it out
}

// ---------- BUILDING THE TRACK ----------

int getCell(int cx, int cy) {                    // What is in this map square?
  uint8_t pair = ground[cy][cx >> 1];            // Two squares together
  return cx & 1 ? pair >> 4 : pair & 15;         // Pick the right half
}

void setCell(int cx, int cy, int value) {        // Change one map square
  if (cx < 0 || cy < 0 || cx >= CELLS || cy >= CELLS) return;  // Off the map
  uint8_t &pair = ground[cy][cx >> 1];           // Two squares together
  if (cx & 1) pair = (pair & 15) | (value << 4); // Change one half
  else pair = (pair & 240) | value;              // Or the other half
}

int cellAt(float x, float y) {                   // What is at this place?
  int cx = (int)x / CELL, cy = (int)y / CELL;    // Which square is it?
  if (x < 0 || y < 0 || cx >= CELLS || cy >= CELLS) return 0;  // Off the map
  return getCell(cx, cy);                        // Look it up
}

void paintCircle(float x, float y, float size, int kind, bool checks) {
  int reach = size / CELL + 1;                   // How many squares to check
  int mx = x / CELL, my = y / CELL;              // The middle square
  for (int cy = my - reach; cy <= my + reach; cy++) {    // Go down
    for (int cx = mx - reach; cx <= mx + reach; cx++) {  // Go across
      if (gapBetween(cx * CELL + 4, cy * CELL + 4, x, y) > size) continue;  // Outside
      setCell(cx, cy, kind + (checks ? (cx / 4 + cy / 4) % 2 : 0));  // Paint
    }
  }
}

void buildTrack() {                              // Make the whole map
  for (int i = 0; i < POINTS; i++) {             // Smooth the corners
    float where = (float)i * CORNERS / POINTS;   // Position between corners
    int c = where;                               // The corner before
    float t = where - c;                         // How far past it, 0 to 1
    float out[2];                                // The answer: x and y
    for (int k = 0; k < 2; k++) {                // First x, then y
      float p0 = SHAPES[track][(c + CORNERS - 1) % CORNERS][k];  // 4 corners
      float p1 = SHAPES[track][c][k];
      float p2 = SHAPES[track][(c + 1) % CORNERS][k];
      float p3 = SHAPES[track][(c + 2) % CORNERS][k];
      out[k] = 0.5f * (2 * p1 + (p2 - p0) * t +  // A smooth curve formula
                       (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t +
                       (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
    }
    pathX[i] = out[0];                           // Save x
    pathY[i] = out[1];                           // Save y
  }
  for (int cy = 0; cy < CELLS; cy++) {           // Fill the map with ground
    for (int cx = 0; cx < CELLS; cx++) setCell(cx, cy, (cx / 4 + cy / 4) % 2);
  }
  for (int i = 0; i < POINTS; i++) {             // Curbs first
    paintCircle(pathX[i], pathY[i], ROAD + 9, 4 + i / 2 % 2, false);
  }
  for (int i = 0; i < POINTS; i++) {             // Then the road on top
    paintCircle(pathX[i], pathY[i], ROAD, 2, true);
  }
  float a = pathAngle(0);                        // Direction at the start
  for (int s = -36; s <= 36; s += 4) {           // Across the road
    for (int f = -8; f <= 7; f += 4) {           // Along the road
      int cx = (pathX[0] + cosf(a) * f - sinf(a) * s) / CELL;  // Map square
      int cy = (pathY[0] + sinf(a) * f + cosf(a) * s) / CELL;
      setCell(cx, cy, 6 + (cx + cy) % 2);        // Black and white squares
    }
  }
  for (int pad = 0; pad < 3; pad++) {            // 3 boost pads
    int i = 28 + pad * 50;                       // Where on the track
    float side = pad % 2 ? 18 : -18;             // Left or right
    a = pathAngle(i);                            // Direction here
    paintCircle(pathX[i] - sinf(a) * side, pathY[i] + cosf(a) * side, 13, 8, false);
  }
  for (int i = 0; i < JARS; i++) {               // 3 rows of 3 jars
    int point = 18 + i / 3 * 50;                 // Where on the track
    float side = (i % 3 - 1) * 23;               // Left, middle, right
    a = pathAngle(point);                        // Direction here
    jars[i].x = pathX[point] - sinf(a) * side;   // Put it there
    jars[i].y = pathY[point] + cosf(a) * side;
    jars[i].on = true;                           // Ready to grab
  }
  for (int i = 0; i < PLANTS; i++) {             // Decorations
    int point = i * POINTS / PLANTS;             // Spread along the track
    float side = i % 2 ? 72 : -72;               // Left or right of the road
    a = pathAngle(point);                        // Direction here
    plants[i].x = pathX[point] - sinf(a) * side; // Put it there
    plants[i].y = pathY[point] + cosf(a) * side;
    plants[i].on = true;                         // Show it...
    for (int k = 0; k < POINTS; k++) {           // ...unless it blocks a road
      if (gapBetween(plants[i].x, plants[i].y, pathX[k], pathY[k]) < 60) plants[i].on = false;
    }
  }
}

// ---------- RACING ----------

void startRace() {                               // Line everybody up
  buildTrack();                                  // Make the map
  for (int i = 0; i < KARTS; i++) {              // Every kart
    Kart &k = karts[i];                          // Call this one k
    k = Kart();                                  // Forget the old race
    int spot = i == 0 ? KARTS - 1 : i - 1;       // You start last
    k.travel = -3 - spot * 2;                    // Behind the line
    int point = wrap(k.travel);                  // That track point
    float side = spot % 2 ? 16 : -16;            // Left or right
    k.angle = pathAngle(point);                  // Face forwards
    k.x = pathX[point] - sinf(k.angle) * side;   // Put it there
    k.y = pathY[point] + cosf(k.angle) * side;
    k.lane = (i - 2) * 17;                       // Rivals prefer a side
  }
  for (int i = 0; i < SLIMES; i++) slimes[i].on = false;  // No slime
  for (int i = 0; i < SOCKS; i++) socks[i].on = false;    // No socks
  viewAngle = karts[0].angle;                    // Look forwards
  steer = drift = 0;                             // Wheel straight
  raceStart = millis() + 3500;                   // 3, 2, 1...
  lastCount = 4;                                 // Nothing counted yet
  lastFrame = millis();                          // Start the clock
  forgetPresses();                               // Ignore old presses
  stage = 2;                                     // Race!
}

float progress(int i) {                          // How far along is this kart?
  Kart &k = karts[i];                            // Call it k
  if (k.finishedAt) return 1000000.0f - (k.finishedAt - raceStart) / 100.0f;  // Done
  int next = wrap(k.travel + 1);                 // The next track point
  return k.travel - gapBetween(k.x, k.y, pathX[next], pathY[next]) / 50;
}

int getPlace(int i) {                            // 1st, 2nd, 3rd or 4th?
  int place = 1;                                 // Start by assuming first
  for (int j = 0; j < KARTS; j++) {              // Check the others
    if (j != i && progress(j) > progress(i)) place++;  // This one is ahead
  }
  return place;                                  // The answer
}

void spinOut(int i) {                            // Hit by something nasty
  Kart &k = karts[i];                            // Call it k
  if (millis() < k.spinUntil + 1000) return;     // Only just recovered
  if (millis() < k.bubbleUntil) {                // Protected by a bubble?
    k.bubbleUntil = 0;                           // The bubble pops
    if (i == 0) beep(1400, 60);                  // Pop!
    return;                                      // But no harm done
  }
  k.spinUntil = millis() + 1100;                 // Spin around
  k.boostUntil = 0;                              // Boost is gone
  if (i == 0) beep(160, 350);                    // Ouch
}

void useItem(int i) {                            // Use the item you hold
  Kart &k = karts[i];                            // Call it k
  int item = k.item;                             // What is it?
  if (item == 0) return;                         // Nothing: stop here
  k.item = 0;                                    // Used up
  if (item == 1) k.boostUntil = millis() + 1600; // Chili: go fast
  if (item == 2) {                               // Slime: drop it behind
    int oldest = 0;                              // Find a free or old puddle
    for (int s = 0; s < SLIMES; s++) {           // Check them all
      if (!slimes[s].on) { oldest = s; break; }  // Free: use it
      if (slimes[s].time < slimes[oldest].time) oldest = s;  // Older one
    }
    slimes[oldest].x = k.x - cosf(k.angle) * 28; // Behind the kart
    slimes[oldest].y = k.y - sinf(k.angle) * 28;
    slimes[oldest].on = true;                    // It is there now
    slimes[oldest].time = millis();              // Remember when
  }
  if (item == 3) {                               // Sock: throw it ahead
    int target = -1;                             // Nobody yet
    for (int j = 0; j < KARTS; j++) {            // Find the next kart ahead
      if (j == i || karts[j].finishedAt || progress(j) < progress(i)) continue;
      if (target < 0 || progress(j) < progress(target)) target = j;  // Closest
    }
    if (target < 0) k.boostUntil = millis() + 700;  // You lead: tiny boost
    for (int s = 0; s < SOCKS && target >= 0; s++) {  // Find a free sock
      if (socks[s].on) continue;                 // This one is flying
      socks[s].x = k.x;                          // Start at the kart
      socks[s].y = k.y;
      socks[s].target = target;                  // Chase that kart
      socks[s].time = millis() + 4000;           // Give up after 4 seconds
      socks[s].on = true;                        // Off it goes
      break;                                     // One is enough
    }
  }
  if (item == 4) k.bubbleUntil = millis() + 6000;  // Bubble: safe for a while
  if (i == 0) beep(900, 80);                     // Use sound
}

void followTrack(int i) {                        // Count progress, help if lost
  Kart &k = karts[i];                            // Call it k
  int best = 0;                                  // Best step so far
  float nearest = 99999;                         // Its distance
  for (int step = -3; step <= 6; step++) {       // Only look nearby
    int p = wrap(k.travel + step);               // That track point
    float gap = gapBetween(k.x, k.y, pathX[p], pathY[p]);  // How far?
    if (gap < nearest) { nearest = gap; best = step; }     // Closer: keep it
  }
  k.travel += best;                              // Move the counter
  if (nearest > 125) {                           // Hopelessly lost?
    int p = wrap(k.travel);                      // Go back to the track
    k.x = pathX[p];                              // Put it there
    k.y = pathY[p];
    k.angle = pathAngle(p);                      // Face forwards
    k.speed = 0;                                 // Start again
    if (i == 0) { viewAngle = k.angle; beep(300, 150); }  // Tell you
  }
  if (k.travel >= LAPS * POINTS && !k.finishedAt) {  // Finished?
    k.finishedAt = millis();                     // Save the time
    if (i == 0) {                                // Was it you?
      unsigned long time = k.finishedAt - raceStart;  // Your race time
      if (bestTime[track] == 0 || time < bestTime[track]) bestTime[track] = time;
      beep(1047, 400);                           // Ta-da
      forgetPresses();                           // Ignore old presses
      stage = 4;                                 // Show the results
    }
  }
}

void moveKart(int i, float dt) {                 // Drive one kart
  Kart &k = karts[i];                            // Call it k
  unsigned long now = millis();                  // What time is it?
  int cell = cellAt(k.x, k.y);                   // What is under it?
  bool grass = cell < 2;                         // Off the road?
  if (cell == 8 && now >= k.spinUntil) {         // On a boost pad?
    if (i == 0 && now > k.boostUntil) beep(1300, 60);  // Whoosh
    k.boostUntil = now + 700;                    // Boost
  }
  bool boost = now < k.boostUntil;               // Boosting now?
  float goal, turn;                              // Wanted speed and turn

  if (i == 0) {                                  // --- You ---
    goal = held[DOWN] ? 0 : TOP_SPEED;           // Brake or go
    turn = steer * TURNING;                      // Steering
    bool drifting = held[DRIFT] && fabsf(steer) > 0.25f && k.speed > 70 && !grass;
    if (drifting) {                              // Sliding round a bend
      turn *= 1.4f;                              // Turn sharper
      drift += dt;                               // Charge the boost
    } else {                                     // Not drifting
      if (drift > 0.8f && !held[DRIFT]) {        // Let go with a full charge?
        k.boostUntil = now + 900;                // Reward!
        beep(1100, 80);                          // Whoosh
      }
      drift = 0;                                 // Start again
    }
  } else {                                       // --- Rivals ---
    int p = wrap(k.travel + 5);                  // Look ahead
    float a = pathAngle(p);                      // Direction there
    float tx = pathX[p] - sinf(a) * k.lane;      // Aim for their side
    float ty = pathY[p] + cosf(a) * k.lane;
    float bend = turnBetween(k.angle, atan2f(ty - k.y, tx - k.x));  // Turn needed
    turn = limit(bend * 4, -2.6f, 2.6f);         // Steer that way
    goal = RIVAL_SPEED + i * 3 - fabsf(bend) * 40;  // Slow down in bends
    goal += limit((karts[0].travel - k.travel) * 0.6f, -12, 10);  // Keep it close
    if (k.item && now > k.useAt) useItem(i);     // Use their items
  }

  if (grass && !boost) goal = goal > 55 ? 55 : goal;  // Slow off the road
  if (boost) goal = TOP_SPEED + 65;              // Boosts are fast
  if (now < k.spinUntil) { goal = 0; turn = 0; } // Spinning: helpless
  float change = goal > k.speed ? (boost ? 260 : 75) : 150;  // Speed up or slow down
  k.speed += limit(goal - k.speed, -change * dt, change * dt);  // Do it
  k.angle += turn * dt * limit(k.speed / 60, 0, 1);  // No turning when parked
  k.x = limit(k.x + cosf(k.angle) * k.speed * dt, 8, 1015);  // Move
  k.y = limit(k.y + sinf(k.angle) * k.speed * dt, 8, 1015);  // Stay on the map
  followTrack(i);                                // Count progress
}

void updateThings(float dt) {                    // Jars, slime, socks, bumps
  unsigned long now = millis();                  // What time is it?
  for (int j = 0; j < JARS; j++) {               // Every jar
    if (!jars[j].on && now > jars[j].time) jars[j].on = true;  // It is back
    for (int i = 0; i < KARTS && jars[j].on; i++) {  // Did a kart touch it?
      if (gapBetween(karts[i].x, karts[i].y, jars[j].x, jars[j].y) > 16) continue;
      jars[j].on = false;                        // Taken
      jars[j].time = now + 4000;                 // Back in 4 seconds
      if (karts[i].item == 0) {                  // Empty hands?
        karts[i].item = random(1, 5);            // Get a random item
        karts[i].useAt = now + random(1500, 6000);  // Rivals wait a bit
        if (i == 0) beep(1500, 60);              // Bling
      }
    }
  }
  for (int s = 0; s < SLIMES; s++) {             // Every puddle
    for (int i = 0; i < KARTS && slimes[s].on; i++) {  // Did a kart hit it?
      if (gapBetween(karts[i].x, karts[i].y, slimes[s].x, slimes[s].y) > 14) continue;
      slimes[s].on = false;                      // Splat
      spinOut(i);                                // Whee
    }
  }
  for (int s = 0; s < SOCKS; s++) {              // Every flying sock
    if (!socks[s].on) continue;                  // Not flying
    Kart &t = karts[socks[s].target];            // Its target
    float a = atan2f(t.y - socks[s].y, t.x - socks[s].x);  // Which way?
    socks[s].x += cosf(a) * 290 * dt;            // Fly there
    socks[s].y += sinf(a) * 290 * dt;
    if (gapBetween(t.x, t.y, socks[s].x, socks[s].y) < 20) {  // Hit?
      socks[s].on = false;                       // Gone
      spinOut(socks[s].target);                  // Smelly
    }
    if (now > socks[s].time) socks[s].on = false;  // Gave up
  }
  for (int i = 0; i < KARTS; i++) {              // Karts bump each other
    for (int j = i + 1; j < KARTS; j++) {        // Every pair
      float gap = gapBetween(karts[i].x, karts[i].y, karts[j].x, karts[j].y);
      if (gap > 18 || gap < 0.1f) continue;      // Not touching
      float push = (18 - gap) / 2 / gap;         // How hard to push
      float px = (karts[i].x - karts[j].x) * push;  // Which way
      float py = (karts[i].y - karts[j].y) * push;
      karts[i].x += px;  karts[i].y += py;       // One goes this way
      karts[j].x -= px;  karts[j].y -= py;       // The other goes that way
    }
  }
}

// ---------- DRAWING ----------

void words(const char *text, int x, int y, int font, uint16_t color) {  // Write text
  pic.setTextColor(color);                       // Pick the color
  pic.drawString(text, x, y, font);              // Font 2 is small, 4 is big
}

void drawSky() {                                 // Sky and hills
  uint16_t sky = SKIES[track];                   // This track's sky
  pic.fillRect(0, 0, WIDE, HORIZON, sky);        // Fill it
  int slide = (int)(viewAngle * 200) % 80;       // Hills turn with you
  if (slide < 0) slide += 80;                    // Keep it positive
  for (int i = 0; i < 6; i++) {                  // Enough hills to fill it
    int x = i * 80 - slide;                      // Where this one is
    pic.fillTriangle(x - 20, HORIZON, x + 25, HORIZON - 26, x + 70, HORIZON, HILLS[track]);
    pic.fillTriangle(x + 25, HORIZON, x + 60, HORIZON - 15, x + 95, HORIZON, HILLS[track]);
  }
}

void drawGround(float camX, float camY) {        // The map, seen in 3D
  float c = cosf(viewAngle), s = sinf(viewAngle);  // Camera direction
  uint16_t colors[9];                            // This track's colors
  for (int i = 0; i < 9; i++) {                  // Get them ready
    uint16_t k = FLOORS[track][i];               // One color
    colors[i] = pixels ? (uint16_t)((k >> 8) | (k << 8)) : k;  // Screen order
  }
  for (int y = HORIZON; y < TALL; y += 2) {      // Every second row
    float far = CAMERA_UP * LENS / (y - HORIZON + 2);  // How far this row is
    float step = far / LENS * 2;                 // Map distance per 2 pixels
    // Whole-number maths (65536 = 1 unit) is much faster here
    int32_t wx = (camX + c * far + s * step * 80) * 65536;  // Left end, x
    int32_t wy = (camY + s * far - c * step * 80) * 65536;  // Left end, y
    int32_t dx = -s * step * 65536;              // Step to the right, x
    int32_t dy = c * step * 65536;               // Step to the right, y
    uint16_t *row = pixels ? pixels + y * WIDE : nullptr;  // Picture memory
    for (int x = 0; x < WIDE; x += 2) {          // Every second pixel
      int cx = wx >> 19, cy = wy >> 19;          // Which map square?
      int kind = 0;                              // Plain ground off the map
      if ((cx | cy) >= 0 && cx < CELLS && cy < CELLS) kind = getCell(cx, cy);
      if (row) {                                 // Fast way: fill 4 pixels
        row[x] = row[x + 1] = row[x + WIDE] = row[x + WIDE + 1] = colors[kind];
      } else {                                   // Slow way, if memory is low
        pic.fillRect(x, y, 2, 2, colors[kind]);  // Same 4 pixels
      }
      wx += dx;                                  // Step to the right
      wy += dy;
    }
  }
}

void drawKart(int i, int x, int y, float size) { // One gremlin in a kart
  Kart &k = karts[i];                            // Call it k
  int w = size;                                  // Width on the screen
  bool spinning = millis() < k.spinUntil;        // Spinning now?
  bool front = fabsf(turnBetween(viewAngle, k.angle)) > 1.7f;  // Facing you?
  if (spinning) {                                // Spinning looks...
    int turn = millis() / 90 % 4;                // ...like 4 quick poses
    front = turn == 2;                           // One from the front
    if (turn % 2) w = w * 7 / 10;                // Two from the side
  }
  int lean = i == 0 ? steer * w / 12 : 0;        // You lean into bends
  int u = w / 12 + 1;                            // A handy small size
  pic.fillEllipse(x, y, w * 6 / 10, u, rgb(30, 34, 34));  // Shadow
  if (millis() < k.boostUntil && !front) {       // Boost flames
    int flame = u * (2 + millis() / 40 % 3);     // Flickering size
    pic.fillTriangle(x - w / 4 - u, y - u * 2, x - w / 4 + u, y - u * 2, x - w / 4, y + flame, ORANGE);
    pic.fillTriangle(x + w / 4 - u, y - u * 2, x + w / 4 + u, y - u * 2, x + w / 4, y + flame, ORANGE);
  }
  // Pointy ears, then the head
  int hx = x + lean, hy = y - w * 6 / 10;        // Middle of the head
  int r = w / 5 + 1;                             // Head size
  pic.fillTriangle(hx - r / 2, hy - r / 2, hx - r / 2, hy + r / 2, hx - r * 5 / 2, hy - r, SKIN[i]);
  pic.fillTriangle(hx + r / 2, hy - r / 2, hx + r / 2, hy + r / 2, hx + r * 5 / 2, hy - r, SKIN[i]);
  pic.fillCircle(hx, hy, r, SKIN[i]);            // Head
  if (front) {                                   // Face
    pic.fillCircle(hx - r / 2, hy - r / 6, r / 4 + 1, YELLOW);  // Left eye
    pic.fillCircle(hx + r / 2, hy - r / 6, r / 4 + 1, YELLOW);  // Right eye
    pic.fillRect(hx - r / 2, hy + r / 2, r, r / 5 + 1, BLACK);  // Mouth
  } else {                                       // Back of the head
    pic.fillTriangle(hx - r / 3, hy - r + 1, hx + r / 3, hy - r + 1, hx, hy - r * 5 / 3, BODY[i]);
  }
  // Kart body and wheels
  pic.fillRoundRect(x - w * 3 / 10, y - w * 45 / 100, w * 6 / 10, w * 3 / 10, u, BODY[i]);
  pic.fillRoundRect(x - w * 4 / 10, y - w * 28 / 100, w * 8 / 10, w * 2 / 10, u, BODY[i]);
  pic.fillRect(x - w * 2 / 10, y - w * 24 / 100, w * 4 / 10, u, WHITE);  // Stripe
  pic.fillRoundRect(x - w / 2, y - w * 26 / 100, w / 5, w * 26 / 100, u / 2, RUBBER);
  pic.fillRoundRect(x + w / 2 - w / 5, y - w * 26 / 100, w / 5, w * 26 / 100, u / 2, RUBBER);
  if (i == 0 && drift > 0) {                     // Drift sparks
    uint16_t spark = drift > 0.8f ? ORANGE : WHITE;  // Orange means ready
    for (int n = 0; n < 5; n++) {                // 5 random sparks
      int side = n % 2 ? 1 : -1;                 // Left or right wheel
      pic.fillRect(x + side * (w / 2 + random(10)), y - random(12), 3, 3, spark);
    }
  }
  if (millis() < k.bubbleUntil) {                // Bubble around it
    pic.drawCircle(x, y - w * 4 / 10, w * 7 / 10, WHITE);      // Outer ring
    pic.drawCircle(x, y - w * 4 / 10, w * 7 / 10 - 1, rgb(150, 220, 255));
  }
}

void drawItem(int item, int x, int y, int r) {   // Item picture, r = its size
  if (item == 1) {                               // Chili
    pic.fillTriangle(x - r / 2, y - r / 2, x + r / 2, y - r / 2, x + r / 3, y + r, rgb(230, 40, 30));
    pic.fillRect(x - r / 8, y - r, r / 4 + 1, r / 2, rgb(60, 160, 60));
  }
  if (item == 2) {                               // Slime
    pic.fillEllipse(x, y + r / 3, r, r / 2, SLIME);
    pic.fillCircle(x - r / 3, y + r / 5, r / 6 + 1, WHITE);
  }
  if (item == 3) {                               // Smelly sock
    pic.fillRect(x - r / 2, y - r, r * 7 / 10, r * 3 / 2, WHITE);
    pic.fillRect(x - r / 2, y + r / 4, r * 3 / 2, r / 2 + 1, WHITE);
    pic.fillRect(x - r / 2, y - r * 3 / 4, r * 7 / 10, r / 4 + 1, PINK);
  }
  if (item == 4) {                               // Bubble
    pic.drawCircle(x, y, r, WHITE);
    pic.drawCircle(x, y, r - 1, rgb(150, 220, 255));
    pic.fillCircle(x - r / 3, y - r / 3, r / 5 + 1, WHITE);
  }
}

void drawPlant(int x, int y, float zoom) {       // Decoration for this track
  int w = 26 * zoom, h = 40 * zoom;              // Size on the screen
  if (track == 0) {                              // Swamp: giant mushroom
    pic.fillRect(x - w / 8, y - h / 2, w / 4 + 1, h / 2, rgb(225, 215, 190));
    pic.fillEllipse(x, y - h / 2, w / 2, h / 4, rgb(190, 60, 120));
    pic.fillCircle(x - w / 5, y - h * 11 / 20, w / 12, WHITE);
    pic.fillCircle(x + w / 5, y - h / 2, w / 14, WHITE);
  } else if (track == 1) {                       // Glacier: wedge of cheese
    pic.fillTriangle(x - w / 2, y, x + w / 2, y, x + w / 2, y - h * 7 / 10, rgb(250, 205, 70));
    pic.fillCircle(x + w / 4, y - h / 4, w / 10, rgb(215, 165, 40));
    pic.fillCircle(x, y - h / 10, w / 14, rgb(215, 165, 40));
  } else {                                       // Homework: standing pencil
    pic.fillRect(x - w / 6, y - h, w / 3 + 1, h, rgb(250, 190, 50));
    pic.fillTriangle(x - w / 6, y - h, x + w / 6, y - h, x, y - h * 5 / 4, rgb(240, 210, 170));
    pic.fillRect(x - w / 6, y - h / 8, w / 3 + 1, h / 8, PINK);
  }
}

int addSeen(int count, float x, float y, int kind, int number, float camX, float camY) {
  float dx = x - camX, dy = y - camY;            // Compared to the camera
  float c = cosf(viewAngle), s = sinf(viewAngle);  // Camera direction
  float ahead = dx * c + dy * s;                 // How far in front
  float side = dy * c - dx * s;                  // How far to the right
  if (ahead < 22 || ahead > 700) return count;   // Behind you or too far
  if (fabsf(side) > ahead + 40) return count;    // Outside the picture
  int place = count;                             // Keep the farthest first
  while (place > 0 && seen[place - 1].ahead < ahead) {  // Make room
    seen[place] = seen[place - 1];               // Shift the nearer one
    place--;                                     // Look one further
  }
  seen[place].ahead = ahead;                     // Save everything
  seen[place].side = side;
  seen[place].kind = kind;
  seen[place].number = number;
  return count + 1;                              // One more to draw
}

void drawThings(float camX, float camY) {        // Everything on the ground
  int count = 0;                                 // Nothing yet
  for (int i = 0; i < PLANTS; i++) if (plants[i].on) count = addSeen(count, plants[i].x, plants[i].y, 0, i, camX, camY);
  for (int i = 0; i < JARS; i++) if (jars[i].on) count = addSeen(count, jars[i].x, jars[i].y, 1, i, camX, camY);
  for (int i = 0; i < SLIMES; i++) if (slimes[i].on) count = addSeen(count, slimes[i].x, slimes[i].y, 2, i, camX, camY);
  for (int i = 0; i < SOCKS; i++) if (socks[i].on) count = addSeen(count, socks[i].x, socks[i].y, 3, i, camX, camY);
  for (int i = 0; i < KARTS; i++) count = addSeen(count, karts[i].x, karts[i].y, 4, i, camX, camY);

  for (int n = 0; n < count; n++) {              // Farthest first
    float zoom = LENS / seen[n].ahead;           // Nearer means bigger
    int x = WIDE / 2 + seen[n].side * zoom;      // Place on the screen
    int y = HORIZON + CAMERA_UP * zoom;          // Where it touches the ground
    int i = seen[n].number;                      // Which one
    if (seen[n].kind == 0) drawPlant(x, y, zoom);  // Decoration
    if (seen[n].kind == 1) {                     // Item jar
      int r = 7 * zoom;                          // Its size
      int hop = (sinf(millis() / 200.0f + i) + 1) * 2 * zoom;  // It floats
      pic.fillRoundRect(x - r, y - r * 5 / 2 - hop, r * 2, r * 2, r / 3, rgb(120, 230, 220));
      pic.fillRect(x - r * 7 / 10, y - r * 3 - hop, r * 14 / 10, r / 2 + 1, rgb(220, 90, 60));
      if (r > 3) pic.fillCircle(x, y - r * 3 / 2 - hop, r / 2, YELLOW);  // Glowing snack
    }
    if (seen[n].kind == 2) pic.fillEllipse(x, y, 11 * zoom, 4 * zoom, SLIME);  // Slime
    if (seen[n].kind == 3) drawItem(3, x, y - 10 * zoom, 6 * zoom);  // Sock
    if (seen[n].kind == 4) drawKart(i, x, y, 24 * zoom);             // Kart
  }
}

void drawInfo() {                                // Place, lap, item, small map
  char text[24];                                 // Space for some words
  const char *places[] = {"1st", "2nd", "3rd", "4th"};  // Place names
  Kart &me = karts[0];                           // You
  int place = getPlace(0);                       // Your place
  pic.fillRoundRect(4, 4, 62, 30, 4, DARK);      // Box for the place
  words(places[place - 1], 12, 8, 4, place == 1 ? YELLOW : WHITE);  // Write it
  int lap = me.travel < 0 ? 1 : me.travel / POINTS + 1;  // Your lap
  if (lap > LAPS) lap = LAPS;                    // Never more than the last
  pic.fillRoundRect(72, 4, 62, 20, 4, DARK);     // Box for the lap
  snprintf(text, sizeof(text), "Lap %d/%d", lap, LAPS);  // Make the words
  words(text, 79, 6, 2, WHITE);                  // Write them
  pic.fillRoundRect(142, 4, 36, 36, 6, DARK);    // Box for the item
  drawItem(me.item, 160, 22, 10);                // The item in it
  pic.fillRoundRect(244, 4, 72, 72, 4, DARK);    // Box for the small map
  for (int i = 0; i < POINTS; i++) {             // Draw the track
    pic.fillRect(248 + pathX[i] / 16, 8 + pathY[i] / 16, 2, 2, rgb(150, 150, 165));
  }
  for (int i = KARTS - 1; i >= 0; i--) {         // Draw every kart
    pic.fillCircle(248 + karts[i].x / 16, 8 + karts[i].y / 16, 2, i ? BODY[i] : WHITE);
  }
}

void drawRace() {                                // The whole racing picture
  Kart &me = karts[0];                           // You
  viewAngle += turnBetween(viewAngle, me.angle) * 0.3f;  // Camera follows you
  float camX = me.x - cosf(viewAngle) * CAMERA_BACK;  // Behind you
  float camY = me.y - sinf(viewAngle) * CAMERA_BACK;
  drawSky();                                     // Farthest away first
  drawGround(camX, camY);                        // Then the track
  drawThings(camX, camY);                        // Then everything on it
  drawInfo();                                    // Then the numbers
  long wait = (long)(raceStart - millis());      // Time until the start
  if (stage == 2 && wait > 0) {                  // Counting down?
    char text[4];                                // Space for a number
    int count = wait / 1000 + 1;                 // 3, 2, 1
    if (count > 3) count = 3;                    // Start at 3
    snprintf(text, sizeof(text), "%d", count);   // Make the word
    pic.fillCircle(160, 62, 20, DARK);           // Dark circle
    words(text, 153, 51, 4, YELLOW);             // Write it
  } else if (stage == 2 && wait > -800) {        // Just started?
    words("GO!", 140, 50, 4, YELLOW);            // Go go go
  }
  if (stage == 3) {                              // Paused?
    pic.fillRoundRect(50, 90, 220, 66, 6, DARK); // Dark box
    words("PAUSED", 108, 98, 4, WHITE);          // Say so
    words("Middle: go on     Left: quit", 72, 130, 2, WHITE);  // Choices
  }
  if (stage == 4) drawResults();                 // Finished?
  pic.pushSprite(0, 0);                          // Show the finished picture
}

void showTime(unsigned long time, char *text, int size) {  // 83450 -> 1:23.4
  snprintf(text, size, "%lu:%02lu.%lu", time / 60000, time / 1000 % 60, time / 100 % 10);
}

void drawResults() {                             // Who won?
  char text[40], clock[16];                      // Space for some words
  pic.fillRoundRect(40, 44, 240, 172, 8, DARK);  // Dark box
  words(getPlace(0) == 1 ? "YOU WON!" : "FINISHED", 100, 52, 4, YELLOW);
  for (int i = 0; i < KARTS; i++) {              // Every kart
    int place = getPlace(i);                     // Its place
    int y = 66 + place * 20;                     // Its line
    pic.fillCircle(66, y + 8, 6, SKIN[i]);       // Its gremlin
    snprintf(text, sizeof(text), "%d.  %s", place, NAMES[i]);  // Place and name
    words(text, 82, y, 2, i == 0 ? YELLOW : WHITE);  // Write it
    if (karts[i].finishedAt) {                   // Already finished?
      showTime(karts[i].finishedAt - raceStart, clock, sizeof(clock));  // Its time
      words(clock, 200, y, 2, WHITE);            // Write it
    }
  }
  showTime(bestTime[track], clock, sizeof(clock));  // Best time
  snprintf(text, sizeof(text), "Best time here: %s", clock);  // Make the words
  words(text, 60, 172, 2, WHITE);                // Write them
  words("Press the right button", 60, 192, 2, PINK);  // How to go on
}

void drawMenu() {                                // Title and setup screens
  char text[40], clock[16];                      // Space for some words
  pic.fillSprite(DARK);                          // Dark background
  words("GREMLIN KART", 72, 12, 4, SLIME);       // Title
  if (stage == 1) {                              // Learning left
    words("Tilt it LEFT", 40, 70, 4, YELLOW);
    words("like a steering wheel.", 40, 100, 4, WHITE);
    words("Hold it there and press", 20, 150, 4, WHITE);
    words("the right button.", 20, 180, 4, WHITE);
  } else {                                       // Track choice
    for (int i = 0; i < POINTS; i++) {           // Draw the chosen track
      pic.fillCircle(22 + pathX[i] / 9, 44 + pathY[i] / 9, 3, FLOORS[track][4]);
    }
    words(TRACKS[track], 144, 62, 2, YELLOW);    // Its name
    words("<  joystick  >", 160, 82, 2, WHITE);  // How to choose
    if (bestTime[track]) {                       // Raced here before?
      showTime(bestTime[track], clock, sizeof(clock));  // Best time
      snprintf(text, sizeof(text), "Best: %s", clock);  // Make the words
      words(text, 160, 106, 2, WHITE);           // Write them
    }
    words("RIGHT BUTTON: tilt to steer", 30, 172, 2, SLIME);
    words("(hold it level first)", 146, 188, 2, WHITE);
    words("PRESS JOYSTICK: joystick to steer", 30, 212, 2, PINK);
  }
  pic.pushSprite(0, 0);                          // Show the finished picture
}

// ---------- MAIN PROGRAM ----------

void menuLoop() {                                // Runs while in the menu
  if (stage == 0) {                              // Choosing a track
    int change = (wasPressed(RIGHT) ? 1 : 0) - (wasPressed(LEFT) ? 1 : 0);
    if (change != 0) {                           // Joystick moved?
      track = (track + change + 3) % 3;          // Next track, in a loop
      buildTrack();                              // Make its map
      beep(600, 40);                             // Click
    }
    if (wasPressed(STICK)) {                     // Joystick steering
      useTilt = false;                           // No tilting
      randomSeed(micros());                      // Your timing shuffles items
      startRace();                               // Go!
      return;                                    // Leave the menu
    }
    if (wasPressed(DRIFT)) {                     // Tilt steering
      if (!hasTilt) hasTilt = findTilt();        // Look again if missing
      if (!hasTilt) { beep(200, 200); return; }  // No sensor: use the joystick
      readTilt();                                // How is it held?
      for (int i = 0; i < 3; i++) level[i] = tilt[i];  // Remember level
      useTilt = true;                            // Steer by tilting
      randomSeed(micros());                      // Your timing shuffles items
      beep(600, 60);                             // Click
      if (knowsLeft) { startRace(); return; }    // Already set up: go
      stage = 1;                                 // Otherwise learn left
    }
  } else if (wasPressed(DRIFT)) {                // Learning left
    readTilt();                                  // How is it held?
    if (learnLeft()) {                           // Tilted far enough?
      knowsLeft = true;                          // Learned it
      startRace();                               // Go!
      return;                                    // Leave the menu
    }
    beep(200, 150);                              // Not enough: try again
  }
  drawMenu();                                    // Show the menu
}

void setup() {                                   // Runs once at the start
  for (int i = 0; i < BUTTONS; i++) pinMode(buttonPins[i], INPUT_PULLUP);
  pinMode(WIO_BUZZER, OUTPUT);                   // Buzzer sends sound out
  tft.begin();                                   // Start the screen
  tft.setRotation(3);                            // Joystick at the bottom right
  tft.fillScreen(BLACK);                         // Clear it
  pic.setColorDepth(16);                         // Try full color first
  pixels = (uint16_t *)pic.createSprite(WIDE, TALL);  // Make the hidden picture
  if (pixels == nullptr) {                       // Not enough memory?
    pic.setColorDepth(8);                        // Use fewer colors
    pic.createSprite(WIDE, TALL);                // And try again
  }
  Wire1.begin();                                 // Start the tilt sensor's line
  Wire1.setClock(400000);                        // Talk quickly
  hasTilt = findTilt();                          // Find the tilt sensor
  buildTrack();                                  // Make the first track
}

void loop() {                                    // Runs forever
  senseButtons();                                // Look at the buttons
  if (stage < 2) {                               // In the menu?
    menuLoop();                                  // Run it
    return;                                      // Skip the racing part
  }

  if (stage == 3) {                              // Paused?
    if (wasPressed(PAUSE)) {                     // Go on?
      unsigned long away = millis() - pausedAt;  // How long was the break?
      raceStart += away;                         // Don't count it
      for (int i = 0; i < KARTS; i++) {          // Every kart's timers too
        if (karts[i].finishedAt) karts[i].finishedAt += away;
        karts[i].spinUntil += away;              // Moving old times is harmless
        karts[i].boostUntil += away;
        karts[i].bubbleUntil += away;
        karts[i].useAt += away;
      }
      for (int i = 0; i < JARS; i++) jars[i].time += away;      // And the items
      for (int i = 0; i < SLIMES; i++) slimes[i].time += away;
      for (int i = 0; i < SOCKS; i++) socks[i].time += away;
      lastFrame = millis();                      // Restart the clock
      stage = 2;                                 // Race on
    } else if (wasPressed(USE)) {                // Quit?
      forgetPresses();                           // Ignore old presses
      stage = 0;                                 // Back to the menu
      return;                                    // Done here
    }
    drawRace();                                  // Keep showing the picture
    return;                                      // But don't move anything
  }
  if (stage == 2 && wasPressed(PAUSE)) {         // Pause?
    pausedAt = millis();                         // Remember when
    forgetPresses();                             // Ignore old presses
    stage = 3;                                   // Stop
    return;                                      // Done here
  }
  if (stage == 4 && wasPressed(DRIFT)) {         // Leave the results?
    forgetPresses();                             // Ignore old presses
    stage = 0;                                   // Back to the menu
    return;                                      // Done here
  }

  unsigned long now = millis();                  // What time is it?
  float dt = (now - lastFrame) / 1000.0f;        // Seconds since last time
  if (dt > 0.1f) dt = 0.1f;                      // Never jump too far
  lastFrame = now;                               // Remember for next time

  long wait = (long)(raceStart - now);           // Time until the start
  if (wait > 0) {                                // Still counting down?
    int count = wait / 1000 + 1;                 // Which number?
    if (count < lastCount) beep(500, 120);       // Beep for each one
    lastCount = count;                           // Remember it
    forgetPresses();                             // No early items
  } else {                                       // Racing!
    if (lastCount > 0) { beep(1000, 350); lastCount = 0; }  // Go!
    if (stage == 2) {                            // You are still racing
      readSteering();                            // Tilt or joystick
      bool up = wasPressed(UP);                  // Joystick up?
      if (wasPressed(USE) || up) useItem(0);     // Use the item
      moveKart(0, dt);                           // Move you
    }
    for (int i = 1; i < KARTS; i++) {            // Move the rivals
      if (!karts[i].finishedAt) moveKart(i, dt);
    }
    updateThings(dt);                            // Items and bumps
  }
  drawRace();                                    // Show the result
}
