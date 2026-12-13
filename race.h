// "Sunset Race" - pseudo-3D arcade racer for the 32x32 matrix
// Joy1: slider = steering (middle = straight), button A = gas, button B = brake
// Reach the checkpoints before the time runs out. A+B held = leave (read_buttons).
// Attract mode: after R_IDLE_MS without input (menu or game over) the computer drives;
// A starts a real race, B goes back to the menu.

#define R_W        32
#define R_H        32
#define R_HOR      12          // horizon row (sky above)
#define R_CAMH     1.36f       // camera height  (road half width = 1.0)
#define R_F        20.0f       // focal length in pixels
#define R_VMAX     25.0f       // top speed (world units / s), x12 = km/h
#define R_STRIPE   3.0f        // length of one stripe (world units)
#define R_CP_DIST  600.0f      // distance between checkpoints
#define R_CP_TIME  30.0f       // seconds added per checkpoint
#define R_START_T  45.0f
#define R_NCARS    6
#define R_PLAYER_Z 1.6f        // depth where the player car sits
#define R_IDLE_MS  20000       // idle time until attract mode
#define R_PALM_SP  18.0f       // distance between roadside plants on one side
#define R_PALM_X   2.6f        // plant distance from road centre (road half width = 1)
#define R_BIOME    450.0f      // length of one landscape zone (desert / grassland)

struct RaceSection { float start, len, curve; };
struct RaceCar     { float pos, x, tx, speed; CRGB col; };   // tx = lane the car steers to

static RaceSection rSec[8];
static int   rSecN = 0;
static RaceCar rCar[R_NCARS];
static float rPos, rSpeed, rX, rTime, rNextCP, rBg, rCrash, rCPflash, rStateT;
static int   rState;           // 0 countdown, 1 running, 2 game over, 3 attract (demo)
static float rSteerNow = 0;    // steering used this frame (for the car sprite)
static bool  rBrakeNow = false;
static float rDemoLane = 0;    // lane the demo driver aims for
bool raceDemo = false;         // set by the menu: start race_main() in attract mode
static unsigned long rLast;
static float rRowCenter[R_H];  // road centre (px) per screen row
static float rRowZ[R_H];       // depth per screen row

// ---------- tiny 3x5 digits ----------
static const uint16_t rDigits[10] = {
  0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };

static void rPx(int x, int y, CRGB c)
{
if ((x >= 0) && (x < R_W) && (y >= 0) && (y < R_H)) matrix->drawPixel(x, y, c);
}

static void rDigit(int x, int y, int d, CRGB c)
{
uint16_t m = rDigits[d];
for (int r = 0; r < 5; r++)
   for (int k = 0; k < 3; k++)
      if (m & (1 << (14 - (r * 3 + k)))) rPx(x + k, y + r, c);
}

static void rNumber(int x, int y, int v, int digits, CRGB c)
{
for (int i = digits - 1; i >= 0; i--) { rDigit(x + i * 4, y, v % 10, c); v /= 10; }
}

// ---------- track ----------
static void rAddSection()
{
float st = (rSecN == 0) ? 0 : rSec[(rSecN - 1) & 7].start + rSec[(rSecN - 1) & 7].len;
RaceSection &s = rSec[rSecN & 7];
s.start = st;
if ((rSecN < 2) || (random(3) == 0)) { s.len = random(20, 60); s.curve = 0; }
else
   {
   s.len = random(40, 90);
   s.curve = (random(20, 60) / 1000.0f) * (random(2) ? 1 : -1);
   }
rSecN++;
}

// landscape zone at track position p: 0 = desert with palms, 1 = grassland with trees
static int rBiome(float p)
{
return ((int)(p / R_BIOME)) & 1;
}

// cheap hash for a plant slot -> decides gaps and tree kind
static uint8_t rSlotHash(int slot, int side)
{
uint32_t h = (uint32_t)slot * 2654435761u + (side > 0 ? 0x9E37u : 0);
return (h >> 24) & 0xFF;
}

static float rCurveAt(float p)
{
for (int i = 0; i < 8; i++)
   {
   int n = rSecN - 1 - i;
   if (n < 0) break;
   RaceSection &s = rSec[n & 7];
   if (p >= s.start)
      {
      if (p >= s.start + s.len) return 0;
      float t = (p - s.start) / s.len;            // ease in / out
      float e = (t < 0.2f) ? t / 0.2f : (t > 0.8f) ? (1 - t) / 0.2f : 1.0f;
      return s.curve * e;
      }
   }
return 0;
}

static void rSpawnCar(RaceCar &c, float minAhead)
{
// no white / red / green: those blend with rumble strips, player car and grass
static const CRGB cols[] = { CRGB(0,60,255), CRGB(255,200,0), CRGB(0,200,255),
                             CRGB(255,0,255), CRGB(130,0,255) };
c.pos = rPos + minAhead + random(0, 400) / 10.0f;
c.x = (random(3) - 1) * 0.55f;
c.tx = c.x;
c.speed = random(80, 160) / 10.0f;
c.col = cols[random(ARRAY_SIZE(cols))];
}

static void rInit()
{
rSecN = 0;
for (int i = 0; i < 8; i++) rAddSection();
rPos = 0; rSpeed = 0; rX = 0; rBg = 0; rCrash = 0; rCPflash = 0;
rTime = R_START_T; rNextCP = R_CP_DIST;
for (int i = 0; i < R_NCARS; i++) rSpawnCar(rCar[i], 30 + i * 25);
rState = 0; rStateT = 3.0f;
rLast = millis();
Joy1_button_A_RE = 0; Joy1_button_B_RE = 0;
}

static void rInitDemo()
{
rInit();
rState = 3; rStateT = 0; rDemoLane = 0;
}

static float rSteer()
{
int v = 0;
for (int i = 0; i < 4; i++) v += analogRead(Joy1_Analog_inPin);
float s = (v / 4 - 2048) / 1800.0f;
if (fabsf(s) < 0.08f) s = 0;
return constrain(s, -1.0f, 1.0f);
}

// ---------- attract mode driver ----------
// nearest car ahead in a lane (from 'from' to 16 units ahead), 99 = free
static float rLaneFree(float lane, float from, float *carSpeed)
{
float free = 99;
for (int i = 0; i < R_NCARS; i++)
   {
   float rel = rCar[i].pos - rPos;
   if ((rel > from) && (rel < 16) && (fabsf(rCar[i].x - lane) < 0.5f) && (rel < free))
      {
      free = rel;
      if (carSpeed) *carSpeed = rCar[i].speed;
      }
   }
return free;
}

// demo: always full speed. Change lane when a car is ahead; if no lane is free,
// the car in front moves aside (looks like normal traffic, never slows the demo).
static void rDemoDrive(float curve, bool &gas, bool &brake, float &steer)
{
float block = rLaneFree(rDemoLane, R_PLAYER_Z - 0.6f, NULL);
if (block < 16)
   {
   float best = rDemoLane, bestFree = block;
   for (int l = -1; l <= 1; l++)
      {
      float lane = l * 0.55f;
      if ((lane == rDemoLane) || (fabsf(lane - rDemoLane) > 0.6f)) continue;
      float free = rLaneFree(lane, -1.5f, NULL);
      if ((free > bestFree + 2) && (free > 6)) { best = lane; bestFree = free; }
      }
   if (best != rDemoLane) rDemoLane = best;
   else
      {
      // let the blocking car(s) make way to the lane with the most room around them
      for (int i = 0; i < R_NCARS; i++)
         {
         RaceCar &c = rCar[i];
         float rel = c.pos - rPos;
         if ((rel < R_PLAYER_Z - 0.6f) || (rel > 16) || (fabsf(c.x - rDemoLane) > 0.5f)) continue;
         float bestL = c.tx, bestRoom = -1;
         for (int l = -1; l <= 1; l++)
            {
            float lane = l * 0.55f;
            if (fabsf(lane - rDemoLane) < 0.3f) continue;
            float room = 99;
            for (int j = 0; j < R_NCARS; j++)
               if ((j != i) && (fabsf(rCar[j].tx - lane) < 0.3f)) room = min(room, fabsf(rCar[j].pos - c.pos));
            if (room > bestRoom) { bestRoom = room; bestL = lane; }
            }
         c.tx = bestL;
         }
      }
   }
float push = curve * rSpeed * rSpeed * 0.05f / 2.2f;      // counter the curve force
steer = constrain((rDemoLane - rX) * 2.5f + push / max(min(rSpeed / 8.0f, 1.0f), 0.2f), -1.0f, 1.0f);
gas   = true;
brake = false;
}

// ---------- update ----------
static void rUpdate(float dt)
{
bool gas   = digitalRead(Joy1_button_A_inPin);
bool brake = digitalRead(Joy1_button_B_inPin);
float steer = rSteer();
float curve = rCurveAt(rPos + R_PLAYER_Z);

if (rState == 3)                                // attract mode
   {
   gas = false; brake = false;
   rDemoDrive(curve, gas, brake, steer);
   rStateT += dt;
   if (Joy1_button_A_RE) { Joy1_button_A_RE = 0; rInit(); return; }
   if (Joy1_button_B_RE) { Joy1_button_B_RE = 0; selected_game = gs_none; game_select_menu = 0; return; }
   }

if (rState == 0)                                // countdown
   {
   rStateT -= dt;
   if (rStateT <= 0) { rState = 1; rLast = millis(); }
   return;
   }
if (rState == 2)                                // game over: coast, A = restart, B = menu
   {
   rStateT += dt;
   gas = false; brake = true; steer = 0;
   if ((rStateT > 1.5f) && Joy1_button_A_RE) { Joy1_button_A_RE = 0; rInit(); return; }
   if ((rStateT > 1.5f) && Joy1_button_B_RE) { Joy1_button_B_RE = 0; selected_game = gs_none; game_select_menu = 0; return; }
   if (rStateT * 1000 > R_IDLE_MS) { rInitDemo(); return; }
   }
bool offroad = fabsf(rX) > 1.05f;

if (rCrash > 0) { rCrash -= dt; gas = false; steer = 0; }
if (gas) rSpeed += (rSpeed < 10 ? 9.0f : 5.0f) * dt;
else     rSpeed -= 2.5f * dt;
if (brake) rSpeed -= 15.0f * dt;
if (offroad && (rSpeed > 8.0f) && (rState != 3)) rSpeed -= 18.0f * dt;
rSpeed = constrain(rSpeed, 0.0f, R_VMAX);

float grip = min(rSpeed / 8.0f, 1.0f);
rX += steer * 2.2f * grip * dt;
rX -= curve * rSpeed * rSpeed * 0.05f * dt;    // pushed outwards in curves
rX = constrain(rX, -2.2f, 2.2f);

rSteerNow = (rCrash > 0) ? 0 : steer;
rBrakeNow = brake;
rPos += rSpeed * dt;
rBg  -= curve * rSpeed * dt * 6.0f;

while (rSec[(rSecN - 1) & 7].start < rPos + 60) rAddSection();

// traffic
for (int i = 0; i < R_NCARS; i++)
   {
   RaceCar &c = rCar[i];
   c.pos += c.speed * dt;
   if (c.x != c.tx) c.x += constrain(c.tx - c.x, -1.2f * dt, 1.2f * dt);   // lane change
   float rel = c.pos - rPos;
   if ((rel < -2) || (rel > 120)) { rSpawnCar(c, 30); continue; }
   if ((rState != 3) && (rCrash <= 0) && (fabsf(rel - R_PLAYER_Z) < 0.45f) && (fabsf(c.x - rX) < 0.5f))   // demo never crashes
      {
      rCrash = 0.8f;
      rSpeed = min(rSpeed, c.speed * 0.4f);
      c.pos = rPos + R_PLAYER_Z + 1.0f;
      rX += (rX < c.x) ? -0.3f : 0.3f;
      }
   }

if (rState == 1)
   {
   rTime -= dt;
   if (rPos >= rNextCP) { rTime += R_CP_TIME; rNextCP += R_CP_DIST; rCPflash = 1.5f; }
   if (rTime <= 0) { rTime = 0; rState = 2; rStateT = 0; Joy1_button_A_RE = 0; Joy1_button_B_RE = 0; }
   }
if (rCPflash > 0) rCPflash -= dt;
}

// ---------- drawing ----------
static void rDrawSky()
{
for (int y = 0; y <= R_HOR; y++)
   {
   uint8_t t = y * 255 / R_HOR;
   CRGB c = blend(CRGB(20, 0, 50), CRGB(255, 70, 40), t);
   for (int x = 0; x < R_W; x++) rPx(x, y, c);
   }
// sun with stripes
int sx = 16 + ((int)(rBg * 0.3f) % 48 + 48) % 48 - 16;
for (int y = 3; y <= R_HOR; y++)
   {
   if ((y > 8) && ((y & 1) == 0)) continue;
   int dy = y - 8;
   int w = (int)sqrtf(max(0, 30 - dy * dy));
   CRGB c = blend(CRGB(255, 230, 0), CRGB(255, 40, 80), (y - 3) * 255 / 9);
   for (int x = sx - w; x <= sx + w; x++) rPx(x, y, c);
   }
// hills (parallax): red-brown rocks in the desert, purple hills in grassland
CRGB hillCol = rBiome(rPos + 20) ? CRGB(40, 0, 70) : CRGB(90, 25, 10);
for (int x = 0; x < R_W; x++)
   {
   float u = (x - rBg) * 0.25f;
   int h = (int)(2.0f + 1.5f * sinf(u) + 1.0f * sinf(u * 2.3f + 1.0f));
   for (int y = R_HOR - h; y <= R_HOR; y++) rPx(x, y, hillCol);
   }
}

static void rDrawRoad()
{
float x = 0, dx = 0, zPrev = 0;
for (int y = R_H - 1; y > R_HOR; y--)
   {
   int dy = y - R_HOR;
   float z = R_CAMH * R_F / dy;
   float ds = z - zPrev;
   dx += rCurveAt(rPos + z) * ds;
   x  += dx * ds;
   zPrev = z;
   float scale = R_F / z;                     // pixels per world unit
   float center = 15.5f + (x - rX) * scale;
   float half = scale;                         // road half width = 1.0
   rRowCenter[y] = center; rRowZ[y] = z;

   float wz = rPos + z;
   bool  alt = ((int)(wz / R_STRIPE)) & 1;
   bool  cp  = fabsf(wz - rNextCP) < 1.2f;     // checkpoint line
   CRGB grass = rBiome(wz) ? (alt ? CRGB(0, 90, 10)   : CRGB(0, 60, 5))      // grassland
                           : (alt ? CRGB(190, 120, 30) : CRGB(150, 90, 20));  // desert sand
   CRGB road  = alt ? CRGB(45, 45, 55) : CRGB(35, 35, 45);
   CRGB rumb  = alt ? CRGB(255, 255, 255) : CRGB(255, 0, 0);
   float rw = max(half * 0.12f, 0.6f);

   for (int px = 0; px < R_W; px++)
      {
      float d = fabsf(px + 0.5f - center);
      CRGB c;
      if (d > half + rw) c = grass;
      else if (d > half) c = rumb;
      else if (cp) c = (((px + (int)(wz * 2)) & 1) ? CRGB(255, 255, 255) : CRGB(0, 0, 0));
      else if (alt && (d < max(half * 0.04f, 0.5f))) c = CRGB(200, 200, 200);
      else c = road;
      rPx(px, y, c);
      }
   }
}

static void rDrawCar(RaceCar &c, float z)
{
int y = R_HOR + (int)(R_CAMH * R_F / z + 0.5f);
if ((y <= R_HOR) || (y >= R_H)) return;
float scale = R_F / z;
float cx = rRowCenter[y] + c.x * scale;
int w = max(1, (int)(0.5f * scale + 0.5f));
int h = max(1, (int)(w * 0.6f + 0.5f));
int x0 = (int)(cx - w / 2.0f + 0.5f);
for (int yy = y - h + 1; yy <= y; yy++)
   for (int xx = x0; xx < x0 + w; xx++) rPx(xx, yy, c.col);
if (w >= 3) { rPx(x0, y - 1, CRGB(255, 0, 0)); rPx(x0 + w - 1, y - 1, CRGB(255, 0, 0)); }
if (w >= 4) for (int xx = x0 + 1; xx < x0 + w - 1; xx++) rPx(xx, y - h + 1, CRGB(10, 10, 30));
}

// palm at world depth z, side -1 left / +1 right
static void rDrawPalm(float z, int side)
{
int y = R_HOR + (int)(R_CAMH * R_F / z + 0.5f);
if ((y <= R_HOR) || (y >= R_H)) return;
float scale = R_F / z;
int bx = (int)(rRowCenter[y] + side * R_PALM_X * scale + 0.5f);
int h  = max(2, (int)(1.4f * scale + 0.5f));
uint16_t trunk = matrix->Color(140, 70, 10);
uint16_t leaf  = matrix->Color(0, 230, 60);
// trunk, slightly bent away from the road
int tx = bx;
for (int i = 0; i < h; i++)
   {
   float t = (float)i / h;
   tx = bx + (int)(side * t * t * scale * 0.25f + 0.5f * side);
   matrix->drawPixel(tx, y - i, trunk);
   if (scale > 9) matrix->drawPixel(tx + 1, y - i, trunk);
   }
int ty = y - h;
if (scale < 2.5f) { matrix->drawPixel(tx, ty, leaf); return; }
// fronds
int f = max(2, (int)(scale * 0.5f + 0.5f));
matrix->drawLine(tx, ty, tx - f,     ty + f / 2, leaf);
matrix->drawLine(tx, ty, tx + f,     ty + f / 2, leaf);
matrix->drawLine(tx, ty, tx - f / 2, ty - f / 2, leaf);
matrix->drawLine(tx, ty, tx + f / 2, ty - f / 2, leaf);
if (f >= 4)
   {
   matrix->drawLine(tx, ty, tx - f, ty + f, leaf);
   matrix->drawLine(tx, ty, tx + f, ty + f, leaf);
   }
}

// tree at world depth z: kind 0 = round leaf tree, 1 = fir
static void rDrawTree(float z, int side, int kind)
{
int y = R_HOR + (int)(R_CAMH * R_F / z + 0.5f);
if ((y <= R_HOR) || (y >= R_H)) return;
float scale = R_F / z;
int bx = (int)(rRowCenter[y] + side * R_PALM_X * scale + 0.5f);
uint16_t trunk = matrix->Color(110, 55, 10);
uint16_t leaf  = kind ? matrix->Color(0, 120, 70) : matrix->Color(40, 200, 0);
if (scale < 2.5f) { matrix->drawPixel(bx, y, trunk); matrix->drawPixel(bx, y - 1, leaf); return; }
int th = max(1, (int)(0.35f * scale + 0.5f));            // trunk height
matrix->drawFastVLine(bx, y - th + 1, th, trunk);
if (kind == 0)
   {
   int r = max(1, (int)(0.45f * scale + 0.5f));
   matrix->fillCircle(bx, y - th - r + 1, r, leaf);
   }
else
   {
   int h = max(3, (int)(1.3f * scale + 0.5f));
   int top = y - th - h + 1;
   for (int i = 0; i < h; i++)
      {
      int w = (i * (int)(0.45f * scale + 1)) / h;
      matrix->drawFastHLine(bx - w, top + i, 2 * w + 1, leaf);
      }
   }
}

// cars and roadside plants, far to near
static void rDrawSprites()
{
struct Spr { float z; int8_t type; int8_t idx; } spr[R_NCARS + 16];
int n = 0;
for (int i = 0; i < R_NCARS; i++)
   {
   float z = rCar[i].pos - rPos;
   if ((z >= 1.0f) && (z <= R_CAMH * R_F)) spr[n++] = { z, 0, (int8_t)i };
   }
// palms every R_PALM_SP units, left and right side shifted by half a spacing
for (int side = -1; side <= 1; side += 2)
   {
   float off = (side > 0) ? R_PALM_SP / 2 : 0;
   float p = ceilf((rPos + 1.0f - off) / R_PALM_SP) * R_PALM_SP + off;
   for (; (p - rPos <= R_CAMH * R_F) && (n < R_NCARS + 16); p += R_PALM_SP)
      {
      uint8_t hsh = rSlotHash((int)(p / R_PALM_SP), side);
      if (hsh < 90) continue;                         // leave gaps (~35 %)
      // idx: 0 palm, 1 leaf tree, 2 fir
      int8_t kind = rBiome(p) ? (1 + (hsh & 1)) : 0;
      spr[n++] = { p - rPos, (int8_t)side, kind };
      }
   }
for (int i = 0; i < n; i++)
   for (int j = i + 1; j < n; j++)
      if (spr[j].z > spr[i].z) { Spr t = spr[i]; spr[i] = spr[j]; spr[j] = t; }
for (int i = 0; i < n; i++)
   {
   if (spr[i].type == 0) rDrawCar(rCar[spr[i].idx], spr[i].z);
   else if (spr[i].idx == 0) rDrawPalm(spr[i].z, spr[i].type);
   else rDrawTree(spr[i].z, spr[i].type, spr[i].idx - 1);
   }
}

static void rDrawPlayer()
{
// 9x5 rear view of the player car
static const char *spr[5] = {
  "  RRRRR  ",
  " RBBBBBR ",
  "RRRRRRRRR",
  "LRRRRRRRL",
  "KK     KK" };
if ((rCrash > 0) && (((int)(rCrash * 10)) & 1)) return;   // blink after crash
int ox = 12 + (rSteerNow > 0.3f ? 1 : rSteerNow < -0.3f ? -1 : 0);
int oy = 26;
int shake = (fabsf(rX) > 1.05f && rSpeed > 2 && (millis() / 60) & 1) ? 1 : 0;
bool braking = rBrakeNow;
for (int r = 0; r < 5; r++)
   for (int k = 0; k < 9; k++)
      {
      CRGB c;
      switch (spr[r][k])
         {
         case 'R': c = CRGB(220, 0, 0); break;
         case 'B': c = CRGB(0, 20, 60); break;
         case 'L': c = braking ? CRGB(255, 80, 80) : CRGB(120, 0, 0); break;
         case 'K': c = CRGB(15, 15, 15); break;
         default: continue;
         }
      rPx(ox + k, oy + r - shake, c);
      }
}

static void rDrawHud()
{
CRGB tc = (rTime < 10 && ((millis() / 250) & 1)) ? CRGB(255, 0, 0) : CRGB(255, 255, 0);
if (rState == 3) return;           // attract mode shows its own text
rNumber(0, 0, (int)ceilf(rTime), 2, tc);
rNumber(20, 0, (int)(rSpeed * 12), 3, CRGB(255, 255, 255));
if ((rCPflash > 0) && ((millis() / 150) & 1))
   for (int x = 0; x < R_W; x++) { rPx(x, 6, CRGB(0, 255, 0)); }
}

static void rDrawText(const char *s, int y, uint16_t col)
{
matrix->setTextSize(1);
matrix->setTextWrap(false);
matrix->setTextColor(col);
int w = strlen(s) * 6 - 1;
matrix->setCursor((R_W - w) / 2, y);
matrix->print(s);
}

static void rDraw()
{
rDrawSky();
rDrawRoad();
rDrawSprites();
rDrawPlayer();
rDrawHud();
if (rState == 0)
   {
   char b[2] = { (char)('0' + (int)ceilf(rStateT)), 0 };
   matrix->fillRect(12, 14, 9, 11, 0);
   rDrawText(b, 16, 0xFFE0);
   }
else if (rState == 2)
   {
   matrix->fillRect(0, 7, 32, 25, 0);
   rDrawText("ENDE", 9, 0xF800);
   char b[8];
   snprintf(b, sizeof(b), "%d", (int)(rPos / 10));
   rDrawText(b, 19, 0xFFFF);
   }
else if (rState == 3)
   {
   // alternate "DEMO" and "A=GO" in the sky
   if ((millis() / 1500) & 1) rDrawText("DEMO", 0, 0xFFE0);
   else                       rDrawText("A=GO", 0, 0x07FF);
   }
matrix->show();
}

// called from game() while selected_game == gs_race
void race_main()
{
if (raceDemo) rInitDemo(); else rInit();
raceDemo = false;
while ((GPIO5 == 8) && (selected_game == gs_race))
   {
   unsigned long now = millis();
   float dt = (now - rLast) / 1000.0f;
   rLast = now;
   if (dt > 0.1f) dt = 0.1f;
   rUpdate(dt);
   if (selected_game != gs_race) break;
   rDraw();
   delay(1);
   }
}
