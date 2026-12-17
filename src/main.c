#include "levels.h"
#include "raylib.h"
#include "resources/destroy.h"
#include "resources/hit.h"
#include "resources/loose.h"
#include "resources/reset.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#define WIDTH 1024
#define HEIGHT 768

#define FONT_SIZE 20
#define SMALL_FONT_SIZE 16

#define INITIAL_LIVES 3
#define MAX_LIVES 9

#define BAR_HEIGHT 20
#define BAR_WIDTH 150
#define WIDE_BAR_WIDTH 240
#define BAR_SPEED 1000.0f        // px/s
#define BAR_RESIZE_SPEED 600.0f // px/s
#define INITIAL_BAR_Y (HEIGHT - (HEIGHT * 0.1f))

#define MAX_BALLS 12
#define BALL_RADIUS 10
// Ball speeds are in px/s. MAX_BALL_SPEED * TICK must stay below BALL_RADIUS,
// otherwise the ball can tunnel through bricks.
#define BALL_SPEED 500.0f
#define SPEED_INCREMENT 50.0f
#define MAX_BALL_SPEED 1000.0f
#define SLOW_FACTOR 0.65f
#define MAX_BOUNCE_ANGLE (60.0f * DEG2RAD)
// Minimum vertical share of the speed, so the ball never flies horizontally
#define MIN_VERTICAL 0.25f
// A ball that hits neither the bar nor a breakable brick for this long is
// trapped between solid bricks and gets its direction nudged
#define STALL_TIME 6.0f

#define TRAIL_LENGTH 12
#define TRAIL_INTERVAL 0.0125f

#define INITIAL_BALL_Y (INITIAL_BAR_Y - BALL_RADIUS)

// Physics runs at a fixed rate, independent of the rendering frame rate
#define TICK (1.0f / 240.0f)
#define MAX_FRAME_TIME 0.1f

// ROWS_COUNT and COLS_COUNT are defined by the level layouts
#define BRICK_WIDTH 80
#define BRICK_HEIGHT 24
#define BRICK_PADDING 8
#define BRICKS_TOP_PADDING 80
#define BRICKS_LEFT_PADDING                                                    \
  ((WIDTH - (BRICK_WIDTH + BRICK_PADDING) * COLS_COUNT + BRICK_PADDING) / 2.0f)
#define BRICK_FADE_TIME 1.0f
#define BRICK_FLASH_TIME 0.15f

#define BRICK_SCORE 10
#define MAX_COMBO 10

#define HUD_PADDING 35
#define HUD_GAP 30

#define MAX_PARTICLES 400
#define PARTICLE_LIFESPAN 1.0f
#define PARTICLE_RADIUS 3.0f
#define PARTICLE_GRAVITY 72.0f // px/s^2

#define MAX_POPUPS 16
#define POPUP_LIFESPAN 0.8f
#define POPUP_SPEED 50.0f // px/s

#define MAX_BONUSES 8
#define BONUS_CHANCE 15 // percent
#define BONUS_WIDTH 44
#define BONUS_HEIGHT 20
#define BONUS_SPEED 180.0f // px/s
#define WIDE_TIME 15.0f
#define SLOW_TIME 10.0f

#define MAX_SHAKE 12.0f   // px
#define SHAKE_DECAY 30.0f // px/s

#define DESTROY_VOICES 6

#define HIGH_SCORE_FILE ".arkanoid_highscore"

// Messages
#define INIT_MESSAGE "Press Space or Click to Start"
#define PAUSE_MESSAGE "Paused. Press P to Continue"
#define GAME_OVER_MESSAGE "Game Over! Press Space to Restart"
#define NEW_RECORD_MESSAGE "New Record!"

typedef struct {
  Vector2 position;
  Vector2 velocity;
  Color color;
  float radius;
  float lifespan;
  float fade;
  bool active;
} Particle;

typedef struct {
  Vector2 position;
  int points;
  float lifespan;
} Popup;

enum GameState {
  GameOver,
  Running,
  Paused,
  Init,
};

typedef struct {
  Vector2 position;
  Vector2 velocity;
  Vector2 trail[TRAIL_LENGTH];
  float trailTimer;
  float stallTime;
  bool active;
} Ball;

typedef struct {
  Rectangle rect;
  Color color;
  float fade;
  float flash;
  int hits;
  bool solid;
  bool active;
} Brick;

enum BonusType {
  BonusWide,
  BonusMultiBall,
  BonusSlow,
  BonusLife,
  BONUS_TYPES_COUNT,
};

typedef struct {
  Rectangle rect;
  enum BonusType type;
  bool active;
} Bonus;

static enum GameState gameState = Init;

static Particle particles[MAX_PARTICLES];
static Popup popups[MAX_POPUPS];
static Brick bricks[ROWS_COUNT][COLS_COUNT];
static Bonus bonuses[MAX_BONUSES];
static Ball balls[MAX_BALLS];
static Rectangle bar = {0};

static int score = 0;
static int highScore = 0;
static bool newRecord = false;
static int combo = 0;
static int level = 1;
static int bricksLeft = 0;
static int lives = INITIAL_LIVES;

// Remaining time of the active bonuses, in seconds
static float wideTime = 0.0f;
static float slowTime = 0.0f;

static float shake = 0.0f;

// Sounds
static Sound hitBarSound;
static Sound destroyBrickSound;
static Sound destroyBrickVoices[DESTROY_VOICES];
static Sound looseSound;
static Sound resetSound;

static void InitGame(void);
static void UnloadGame(void);
static void UpdateGameFrame(void);
static void DrawGame(void);

int main(void) {
  InitGame();

  while (!WindowShouldClose()) {
    UpdateGameFrame();
    DrawGame();
  }

  UnloadGame();

  return 0;
}

// --- Helpers ---

static float Clamp(float value, float min, float max) {
  return fmaxf(min, fminf(value, max));
}

static float RandomFloat(float min, float max) {
  return min + (max - min) * (float)GetRandomValue(0, 10000) / 10000.0f;
}

static Color LerpColor(Color startColor, Color endColor, float t) {
  return (Color){(int)(startColor.r + t * (endColor.r - startColor.r)),
                 (int)(startColor.g + t * (endColor.g - startColor.g)),
                 (int)(startColor.b + t * (endColor.b - startColor.b)),
                 (int)(startColor.a + t * (endColor.a - startColor.a))};
}

// --- High score ---

static const char *GetHighScorePath(void) {
  const char *home = getenv("HOME");

  if (home == NULL) {
    home = getenv("USERPROFILE");
  }

  return TextFormat("%s/%s", home != NULL ? home : ".", HIGH_SCORE_FILE);
}

static void LoadHighScore(void) {
  FILE *file = fopen(GetHighScorePath(), "r");

  if (file == NULL) {
    return;
  }

  if (fscanf(file, "%d", &highScore) != 1 || highScore < 0) {
    highScore = 0;
  }

  fclose(file);
}

static void SaveHighScore(void) {
  if (score <= highScore) {
    return;
  }

  highScore = score;
  newRecord = true;

  FILE *file = fopen(GetHighScorePath(), "w");

  if (file == NULL) {
    TraceLog(LOG_WARNING, "Failed to save the high score");
    return;
  }

  fprintf(file, "%d\n", highScore);
  fclose(file);
}

// --- Effects ---

static void AddShake(float amount) { shake = fminf(shake + amount, MAX_SHAKE); }

static void SpawnParticles(Vector2 position, int count, Color color) {
  for (int i = 0; i < MAX_PARTICLES && count > 0; i++) {
    Particle *particle = &particles[i];

    if (particle->active) {
      continue;
    }

    *particle = (Particle){
        .position = position,
        .velocity = {RandomFloat(-300, 300), RandomFloat(-300, 300)},
        .color = color,
        .radius = PARTICLE_RADIUS,
        .lifespan = PARTICLE_LIFESPAN,
        .fade = 1.0f,
        .active = true,
    };
    count--;
  }
}

static void SpawnPopup(Vector2 position, int points) {
  for (int i = 0; i < MAX_POPUPS; i++) {
    if (popups[i].lifespan <= 0) {
      popups[i] = (Popup){position, points, POPUP_LIFESPAN};
      return;
    }
  }
}

static void UpdateEffects(void) {
  shake = fmaxf(0.0f, shake - SHAKE_DECAY * TICK);

  for (int i = 0; i < MAX_PARTICLES; i++) {
    Particle *particle = &particles[i];

    if (!particle->active) {
      continue;
    }

    particle->position.x += particle->velocity.x * TICK;
    particle->position.y += particle->velocity.y * TICK;
    particle->velocity.y += PARTICLE_GRAVITY * TICK;

    particle->lifespan -= TICK;
    particle->fade = fmaxf(0.0f, particle->lifespan / PARTICLE_LIFESPAN);

    if (particle->lifespan <= 0) {
      particle->active = false;
    }
  }

  for (int i = 0; i < MAX_POPUPS; i++) {
    if (popups[i].lifespan > 0) {
      popups[i].lifespan -= TICK;
      popups[i].position.y -= POPUP_SPEED * TICK;
    }
  }

  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];
      brick->fade = fminf(brick->fade + TICK / BRICK_FADE_TIME, 1.0f);
      brick->flash = fmaxf(0.0f, brick->flash - TICK);
    }
  }
}

// --- Balls ---

static float GetBallSpeed(void) {
  float speed = fminf(BALL_SPEED + (level - 1) * SPEED_INCREMENT, MAX_BALL_SPEED);

  return slowTime > 0 ? speed * SLOW_FACTOR : speed;
}

// Scale the velocity to the current ball speed, keeping the direction unless it
// is too close to horizontal
static void NormalizeVelocity(Ball *ball) {
  float speed = GetBallSpeed();
  float length = hypotf(ball->velocity.x, ball->velocity.y);
  float x = ball->velocity.x / length;
  float y = ball->velocity.y / length;

  if (fabsf(y) < MIN_VERTICAL) {
    y = copysignf(MIN_VERTICAL, y);
    x = copysignf(sqrtf(1.0f - MIN_VERTICAL * MIN_VERTICAL), x);
  }

  ball->velocity = (Vector2){x * speed, y * speed};
}

static void RotateVelocity(Ball *ball, float angle) {
  Vector2 velocity = ball->velocity;

  ball->velocity.x = velocity.x * cosf(angle) - velocity.y * sinf(angle);
  ball->velocity.y = velocity.x * sinf(angle) + velocity.y * cosf(angle);
  NormalizeVelocity(ball);
}

static void ResetTrail(Ball *ball) {
  for (int i = 0; i < TRAIL_LENGTH; i++) {
    ball->trail[i] = ball->position;
  }
}

static void UpdateTrail(Ball *ball) {
  ball->trailTimer += TICK;

  if (ball->trailTimer < TRAIL_INTERVAL) {
    return;
  }

  ball->trailTimer = 0.0f;

  for (int i = TRAIL_LENGTH - 1; i > 0; i--) {
    ball->trail[i] = ball->trail[i - 1];
  }

  ball->trail[0] = ball->position;
}

// Leave a single ball on the bar, ready to be launched straight up
static void ResetBalls(void) {
  for (int i = 0; i < MAX_BALLS; i++) {
    balls[i].active = false;
  }

  balls[0] = (Ball){
      .position = {bar.x + bar.width / 2.0f, INITIAL_BALL_Y},
      .velocity = {0.0f, -GetBallSpeed()},
      .active = true,
  };
  ResetTrail(&balls[0]);
}

static void SplitBalls(void) {
  bool original[MAX_BALLS];

  for (int i = 0; i < MAX_BALLS; i++) {
    original[i] = balls[i].active;
  }

  for (int i = 0; i < MAX_BALLS; i++) {
    float angle = 20.0f * DEG2RAD;

    for (int j = 0, added = 0; original[i] && j < MAX_BALLS && added < 2; j++) {
      if (balls[j].active) {
        continue;
      }

      balls[j] = balls[i];
      RotateVelocity(&balls[j], angle);
      angle = -angle;
      added++;
    }
  }
}

// --- Rounds and levels ---

static void LoadLevel(void) {
  const char *const *layout = LEVELS[(level - 1) % LEVELS_COUNT];

  bricksLeft = 0;

  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      char cell = layout[i][j];
      bool solid = cell == '#';

      // Interpolate the color based on brick's row and column
      Color start = LerpColor(RED, GREEN, (float)i / (ROWS_COUNT - 1));
      Color end = LerpColor(RED, GREEN, (float)j / (COLS_COUNT - 1));

      bricks[i][j] = (Brick){
          .rect =
              {
                  .x = j * (BRICK_WIDTH + BRICK_PADDING) + BRICKS_LEFT_PADDING,
                  .y = i * (BRICK_HEIGHT + BRICK_PADDING) + BRICKS_TOP_PADDING,
                  .width = BRICK_WIDTH,
                  .height = BRICK_HEIGHT,
              },
          .color = solid ? GRAY : LerpColor(start, end, 0.2f),
          .hits = solid ? 0 : cell - '0',
          .solid = solid,
          .active = cell != '.',
      };

      if (bricks[i][j].active && !solid) {
        bricksLeft++;
      }
    }
  }
}

static void StartRound(void) {
  gameState = Init;
  combo = 0;
  wideTime = 0.0f;
  slowTime = 0.0f;

  for (int i = 0; i < MAX_BONUSES; i++) {
    bonuses[i].active = false;
  }

  ResetBalls();
}

static void StartLevel(void) {
  LoadLevel();
  PlaySound(resetSound);
  StartRound();
}

static void StartGame(void) {
  score = 0;
  newRecord = false;
  level = 1;
  lives = INITIAL_LIVES;
  StartLevel();
}

static void LoseLife(void) {
  PlaySound(looseSound);
  AddShake(MAX_SHAKE);
  lives--;

  if (lives > 0) {
    // Destroyed bricks stay destroyed
    StartRound();
    return;
  }

  SaveHighScore();
  gameState = GameOver;
}

// --- Bonuses ---

static void SpawnBonus(Vector2 position) {
  for (int i = 0; i < MAX_BONUSES; i++) {
    if (bonuses[i].active) {
      continue;
    }

    // An extra life is rarer than the other bonuses
    int roll = GetRandomValue(0, 99);
    enum BonusType type = roll < 35   ? BonusWide
                          : roll < 65 ? BonusMultiBall
                          : roll < 90 ? BonusSlow
                                      : BonusLife;

    bonuses[i] = (Bonus){
        .rect = {position.x - BONUS_WIDTH / 2.0f,
                 position.y - BONUS_HEIGHT / 2.0f, BONUS_WIDTH, BONUS_HEIGHT},
        .type = type,
        .active = true,
    };
    return;
  }
}

static void ApplyBonus(enum BonusType type) {
  switch (type) {
  case BonusWide:
    wideTime = WIDE_TIME;
    break;
  case BonusMultiBall:
    SplitBalls();
    break;
  case BonusSlow:
    slowTime = SLOW_TIME;
    break;
  case BonusLife:
    lives = lives < MAX_LIVES ? lives + 1 : MAX_LIVES;
    break;
  default:
    break;
  }
}

static Color GetBonusColor(enum BonusType type) {
  static const Color colors[BONUS_TYPES_COUNT] = {
      [BonusWide] = BLUE,
      [BonusMultiBall] = ORANGE,
      [BonusSlow] = PURPLE,
      [BonusLife] = LIME,
  };

  return colors[type];
}

static void UpdateBonuses(void) {
  wideTime = fmaxf(0.0f, wideTime - TICK);
  slowTime = fmaxf(0.0f, slowTime - TICK);

  for (int i = 0; i < MAX_BONUSES; i++) {
    Bonus *bonus = &bonuses[i];

    if (!bonus->active) {
      continue;
    }

    bonus->rect.y += BONUS_SPEED * TICK;

    if (CheckCollisionRecs(bonus->rect, bar)) {
      bonus->active = false;
      ApplyBonus(bonus->type);
      SpawnParticles((Vector2){bonus->rect.x + BONUS_WIDTH / 2.0f, bar.y}, 15,
                     GetBonusColor(bonus->type));
      PlaySound(hitBarSound);
    } else if (bonus->rect.y > HEIGHT) {
      bonus->active = false;
    }
  }
}

// --- Collisions ---

static void DamageBrick(Brick *brick) {
  static int voice = 0;

  Vector2 center = {brick->rect.x + brick->rect.width / 2,
                    brick->rect.y + brick->rect.height / 2};

  brick->flash = BRICK_FLASH_TIME;

  if (brick->solid || --brick->hits > 0) {
    SetSoundPitch(hitBarSound, RandomFloat(1.3f, 1.5f));
    PlaySound(hitBarSound);
    SpawnParticles(center, 4, brick->color);
    return;
  }

  brick->active = false;
  bricksLeft--;

  // Every brick destroyed without touching the bar is worth more
  combo = combo < MAX_COMBO ? combo + 1 : MAX_COMBO;
  int points = BRICK_SCORE * combo;
  score += points;

  SpawnPopup(center, points);
  SpawnParticles(center, 20, brick->color);
  AddShake(2.0f);

  if (GetRandomValue(0, 99) < BONUS_CHANCE) {
    SpawnBonus(center);
  }

  Sound sound = destroyBrickVoices[voice];
  voice = (voice + 1) % DESTROY_VOICES;
  SetSoundPitch(sound, 0.9f + 0.05f * combo + RandomFloat(-0.03f, 0.03f));
  PlaySound(sound);
}

static void HandleBarCollision(Ball *ball) {
  // Only a ball falling onto the upper half of the bar bounces
  if (ball->velocity.y <= 0 || ball->position.y > bar.y + bar.height / 2.0f ||
      !CheckCollisionCircleRec(ball->position, BALL_RADIUS, bar)) {
    return;
  }

  // Move ball back to prevent sticking
  ball->position.y = INITIAL_BALL_Y;

  // Bounce angle depends on where the ball hits the bar, speed stays constant
  float barCenter = bar.x + (bar.width / 2.0f);
  float offset = (ball->position.x - barCenter) / (bar.width / 2.0f);
  float angle = Clamp(offset, -1.0f, 1.0f) * MAX_BOUNCE_ANGLE;

  ball->velocity = (Vector2){sinf(angle), -cosf(angle)};
  NormalizeVelocity(ball);

  ball->stallTime = 0.0f;
  combo = 0;

  SetSoundPitch(hitBarSound, RandomFloat(0.95f, 1.05f));
  PlaySound(hitBarSound);
}

static void HandleBricksCollision(Ball *ball) {
  Brick *hit = NULL;
  Vector2 normal = {0};
  float distance = BALL_RADIUS;

  // The ball is wider than the gap between bricks, so it can touch several of
  // them. Bounce off the closest one, otherwise it would catch on the corners
  // of a flat row.
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];

      if (!brick->active) {
        continue;
      }

      Rectangle rect = brick->rect;
      float dx =
          ball->position.x - Clamp(ball->position.x, rect.x, rect.x + rect.width);
      float dy = ball->position.y -
                 Clamp(ball->position.y, rect.y, rect.y + rect.height);
      float length = hypotf(dx, dy);

      // Skip bricks the ball is already moving away from
      if (length >= distance || length == 0 ||
          dx * ball->velocity.x + dy * ball->velocity.y >= 0) {
        continue;
      }

      hit = brick;
      distance = length;
      normal = (Vector2){dx / length, dy / length};
    }
  }

  if (hit == NULL) {
    return;
  }

  // Push the ball out of the brick and reflect the velocity about the normal
  ball->position.x += normal.x * (BALL_RADIUS - distance);
  ball->position.y += normal.y * (BALL_RADIUS - distance);

  float dot = ball->velocity.x * normal.x + ball->velocity.y * normal.y;
  ball->velocity.x -= 2 * dot * normal.x;
  ball->velocity.y -= 2 * dot * normal.y;
  NormalizeVelocity(ball);

  if (!hit->solid) {
    ball->stallTime = 0.0f;
  }

  DamageBrick(hit);
}

static void HandleBordersCollision(Ball *ball) {
  if (ball->position.x > WIDTH - BALL_RADIUS) {
    ball->position.x = WIDTH - BALL_RADIUS;
    ball->velocity.x = -fabsf(ball->velocity.x);
  }

  if (ball->position.x < BALL_RADIUS) {
    ball->position.x = BALL_RADIUS;
    ball->velocity.x = fabsf(ball->velocity.x);
  }

  if (ball->position.y < BALL_RADIUS) {
    ball->position.y = BALL_RADIUS;
    ball->velocity.y = fabsf(ball->velocity.y);
  }

  if (ball->position.y > HEIGHT + BALL_RADIUS) {
    ball->active = false;
  }
}

// --- Update ---

static void UpdateBar(void) {
  float targetWidth = wideTime > 0 ? WIDE_BAR_WIDTH : BAR_WIDTH;
  float step = BAR_RESIZE_SPEED * TICK;
  float resize = Clamp(targetWidth - bar.width, -step, step);

  // Grow and shrink around the center
  bar.width += resize;
  bar.x -= resize / 2.0f;

  if (IsKeyDown(KEY_LEFT)) {
    bar.x -= BAR_SPEED * TICK;
  }

  if (IsKeyDown(KEY_RIGHT)) {
    bar.x += BAR_SPEED * TICK;
  }

  bar.x = Clamp(bar.x, 0.0f, WIDTH - bar.width);
}

static void UpdateBall(Ball *ball) {
  // Bonuses change the ball speed in flight
  NormalizeVelocity(ball);

  ball->position.x += ball->velocity.x * TICK;
  ball->position.y += ball->velocity.y * TICK;
  ball->stallTime += TICK;

  if (ball->stallTime > STALL_TIME) {
    ball->stallTime = 0.0f;
    RotateVelocity(ball, RandomFloat(-30.0f, 30.0f) * DEG2RAD);
  }

  HandleBordersCollision(ball);
  HandleBarCollision(ball);
  HandleBricksCollision(ball);
  UpdateTrail(ball);
}

static void UpdateTick(void) {
  UpdateEffects();

  if (gameState == GameOver) {
    return;
  }

  UpdateBar();

  if (gameState == Init) {
    ResetBalls();
    return;
  }

  UpdateBonuses();

  int ballsLeft = 0;

  for (int i = 0; i < MAX_BALLS; i++) {
    if (balls[i].active) {
      UpdateBall(&balls[i]);
      ballsLeft += balls[i].active;
    }
  }

  if (bricksLeft == 0) {
    level++;
    StartLevel();
  } else if (ballsLeft == 0) {
    LoseLife();
  }
}

static void HandleInput(void) {
  bool action =
      IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

  switch (gameState) {
  case Init:
    if (action) {
      gameState = Running;
    }
    break;
  case Running:
    if (IsKeyPressed(KEY_P) || !IsWindowFocused()) {
      gameState = Paused;
    }
    break;
  case Paused:
    if (IsKeyPressed(KEY_P) || action) {
      gameState = Running;
    }
    break;
  case GameOver:
    // No mouse here: a late click must not skip the final score
    if (IsKeyPressed(KEY_SPACE)) {
      StartGame();
    }
    break;
  }

  // The mouse takes over only when it moves, so it doesn't fight the keyboard
  if ((gameState == Init || gameState == Running) && GetMouseDelta().x != 0) {
    bar.x = Clamp(GetMouseX() - bar.width / 2.0f, 0.0f, WIDTH - bar.width);
  }
}

void UpdateGameFrame(void) {
  static float accumulator = 0.0f;

  HandleInput();

  if (gameState == Paused) {
    return;
  }

  // Cap the frame time so a long stall doesn't cause a burst of ticks
  accumulator += fminf(GetFrameTime(), MAX_FRAME_TIME);

  while (accumulator >= TICK) {
    UpdateTick();
    accumulator -= TICK;
  }
}

// --- Drawing ---

static void DrawCenteredText(const char *text, int y, Color color) {
  DrawText(text, (WIDTH - MeasureText(text, FONT_SIZE)) / 2, y, FONT_SIZE,
           color);
}

// Draws the text to the left of x and returns the x for the next item
static int DrawHudItem(const char *text, int x) {
  x -= MeasureText(text, FONT_SIZE);
  DrawText(text, x, HUD_PADDING, FONT_SIZE, WHITE);

  return x - HUD_GAP;
}

static void DrawHud(void) {
  int x = WIDTH - HUD_PADDING;
  x = DrawHudItem(TextFormat("Score: %d", score), x);
  x = DrawHudItem(TextFormat("Level: %d", level), x);
  DrawHudItem(TextFormat("Lives: %d", lives), x);

  int best = score > highScore ? score : highScore;
  DrawText(TextFormat("Best: %d", best), HUD_PADDING, HUD_PADDING, FONT_SIZE,
           WHITE);

  if (combo > 1) {
    DrawCenteredText(TextFormat("Combo x%d", combo), HUD_PADDING, GOLD);
  }

  int y = HEIGHT - HUD_PADDING;

  if (wideTime > 0) {
    DrawText(TextFormat("Wide: %.0f", ceilf(wideTime)), HUD_PADDING, y,
             FONT_SIZE, GetBonusColor(BonusWide));
  }

  if (slowTime > 0) {
    DrawText(TextFormat("Slow: %.0f", ceilf(slowTime)), HUD_PADDING + 120, y,
             FONT_SIZE, GetBonusColor(BonusSlow));
  }
}

static void DrawBricks(void) {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick brick = bricks[i][j];

      if (!brick.active) {
        continue;
      }

      Color color =
          LerpColor(brick.color, WHITE, brick.flash / BRICK_FLASH_TIME);
      DrawRectangleRec(brick.rect, Fade(color, brick.fade));

      if (brick.solid) {
        DrawRectangleLinesEx(brick.rect, 3, Fade(LIGHTGRAY, brick.fade));
      }

      // One dot per hit left, single-hit bricks stay plain
      for (int k = 0; brick.hits > 1 && k < brick.hits; k++) {
        Vector2 dot = {brick.rect.x + BRICK_WIDTH / 2.0f +
                           (k - (brick.hits - 1) / 2.0f) * 14,
                       brick.rect.y + BRICK_HEIGHT / 2.0f};
        DrawCircleV(dot, 4, Fade(WHITE, brick.fade));
      }
    }
  }
}

static void DrawBalls(void) {
  for (int i = 0; i < MAX_BALLS; i++) {
    if (!balls[i].active) {
      continue;
    }

    for (int j = TRAIL_LENGTH - 1; j >= 0; j--) {
      float t = 1.0f - (float)(j + 1) / (TRAIL_LENGTH + 1);
      DrawCircleV(balls[i].trail[j], BALL_RADIUS * t, Fade(RED, 0.35f * t));
    }

    DrawCircleV(balls[i].position, BALL_RADIUS, RED);
  }
}

static void DrawBonuses(void) {
  static const char *const labels[BONUS_TYPES_COUNT] = {
      [BonusWide] = "W",
      [BonusMultiBall] = "M",
      [BonusSlow] = "S",
      [BonusLife] = "+1",
  };

  for (int i = 0; i < MAX_BONUSES; i++) {
    Bonus bonus = bonuses[i];

    if (!bonus.active) {
      continue;
    }

    const char *label = labels[bonus.type];
    int textWidth = MeasureText(label, SMALL_FONT_SIZE);

    DrawRectangleRounded(bonus.rect, 1.0f, 8, GetBonusColor(bonus.type));
    DrawText(label, bonus.rect.x + (BONUS_WIDTH - textWidth) / 2.0f,
             bonus.rect.y + (BONUS_HEIGHT - SMALL_FONT_SIZE) / 2.0f + 1,
             SMALL_FONT_SIZE, WHITE);
  }
}

static void DrawEffects(void) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    if (particles[i].active) {
      DrawCircleV(particles[i].position, particles[i].radius,
                  Fade(particles[i].color, particles[i].fade));
    }
  }

  for (int i = 0; i < MAX_POPUPS; i++) {
    if (popups[i].lifespan > 0) {
      const char *text = TextFormat("+%d", popups[i].points);
      DrawText(text,
               popups[i].position.x - MeasureText(text, SMALL_FONT_SIZE) / 2.0f,
               popups[i].position.y, SMALL_FONT_SIZE,
               Fade(WHITE, popups[i].lifespan / POPUP_LIFESPAN));
    }
  }
}

void DrawGame(void) {
  Camera2D camera = {.zoom = 1.0f};

  if (gameState != Paused) {
    camera.offset =
        (Vector2){RandomFloat(-shake, shake), RandomFloat(-shake, shake)};
  }

  BeginDrawing();
  ClearBackground(BLACK);

  BeginMode2D(camera);
  DrawBricks();
  DrawBonuses();
  DrawBalls();
  DrawRectangleRec(bar, BLUE);
  DrawEffects();
  EndMode2D();

  DrawHud();

  int y = HEIGHT / 2 + 40;

  switch (gameState) {
  case Init:
    DrawCenteredText(INIT_MESSAGE, y, WHITE);
    break;
  case Paused:
    DrawCenteredText(PAUSE_MESSAGE, y, WHITE);
    break;
  case GameOver:
    DrawCenteredText(GAME_OVER_MESSAGE, y, WHITE);

    if (newRecord) {
      DrawCenteredText(NEW_RECORD_MESSAGE, y + 35, GOLD);
    }
    break;
  case Running:
    break;
  }

  EndDrawing();
}

// --- Setup ---

static void InitSounds(void) {
  hitBarSound = LoadSoundFromWave((Wave){
      .frameCount = HIT_FRAME_COUNT,
      .sampleSize = HIT_SAMPLE_SIZE,
      .sampleRate = HIT_SAMPLE_RATE,
      .channels = HIT_CHANNELS,
      .data = HIT_DATA,
  });

  destroyBrickSound = LoadSoundFromWave((Wave){
      .frameCount = DESTROY_FRAME_COUNT,
      .sampleSize = DESTROY_SAMPLE_SIZE,
      .sampleRate = DESTROY_SAMPLE_RATE,
      .channels = DESTROY_CHANNELS,
      .data = DESTROY_DATA,
  });

  looseSound = LoadSoundFromWave((Wave){
      .frameCount = LOOSE_FRAME_COUNT,
      .sampleSize = LOOSE_SAMPLE_SIZE,
      .sampleRate = LOOSE_SAMPLE_RATE,
      .channels = LOOSE_CHANNELS,
      .data = LOOSE_DATA,
  });

  resetSound = LoadSoundFromWave((Wave){
      .frameCount = RESET_FRAME_COUNT,
      .sampleSize = RESET_SAMPLE_SIZE,
      .sampleRate = RESET_SAMPLE_RATE,
      .channels = RESET_CHANNELS,
      .data = RESET_DATA,
  });
  // Aliases share the sample data but let several explosions overlap
  for (int i = 0; i < DESTROY_VOICES; i++) {
    destroyBrickVoices[i] = LoadSoundAlias(destroyBrickSound);
  }
}

static void UnloadSounds(void) {
  for (int i = 0; i < DESTROY_VOICES; i++) {
    UnloadSoundAlias(destroyBrickVoices[i]);
  }

  UnloadSound(hitBarSound);
  UnloadSound(destroyBrickSound);
  UnloadSound(looseSound);
  UnloadSound(resetSound);
}

static void InitBar(void) {
  bar = (Rectangle){
      .x = (WIDTH - BAR_WIDTH) / 2.0f,
      .y = INITIAL_BAR_Y,
      .width = BAR_WIDTH,
      .height = BAR_HEIGHT,
  };
}

void InitGame(void) {
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_VSYNC_HINT);
  InitWindow(WIDTH, HEIGHT, "Arkanoid");
  // Fallback limit in case the driver ignores vsync
  SetTargetFPS(240);
  HideCursor();
  InitAudioDevice();
  InitSounds();
  LoadHighScore();
  InitBar();
  StartGame();
}

void UnloadGame(void) {
  SaveHighScore();
  UnloadSounds();
  CloseAudioDevice();
  CloseWindow();
}
