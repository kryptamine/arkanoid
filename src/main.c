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

#define BAR_HEIGHT 20
#define BAR_WIDTH 150
#define BAR_SPEED 1000.0f // px/s
#define INITIAL_BAR_Y (HEIGHT - (HEIGHT * 0.1f))

#define BALL_RADIUS 10
// Ball speeds are in px/s. MAX_BALL_SPEED * TICK must stay below BALL_RADIUS,
// otherwise the ball can tunnel through bricks.
#define BALL_SPEED 500.0f
#define SPEED_INCREMENT 100.0f
#define MAX_BALL_SPEED 1200.0f
#define MAX_BOUNCE_ANGLE (60.0f * DEG2RAD)

#define INITIAL_BALL_Y (INITIAL_BAR_Y - BALL_RADIUS)

// Physics runs at a fixed rate, independent of the rendering frame rate
#define TICK (1.0f / 240.0f)
#define MAX_FRAME_TIME 0.1f

#define ROWS_COUNT 5
#define COLS_COUNT 5
#define BRICK_WIDTH 100
#define BRICK_HEIGHT 20
#define BRICK_PADDING 25
#define BRICKS_TOP_PADDING 80
#define BRICKS_LEFT_PADDING                                                    \
  ((WIDTH - (BRICK_WIDTH + BRICK_PADDING) * COLS_COUNT + BRICK_PADDING) / 2.0f)

#define SCORE_PADDING 35.0f
#define MAX_PARTICLES 200

#define PARTICLE_LIFESPAN 1.0f
#define PARTICLE_RADIUS 3.0f
#define PARTICLE_GRAVITY 72.0f // px/s^2

#define BRICK_FADE_TIME 1.0f

// Messages
#define INIT_MESSAGE "Press Space to Start"
#define GAME_OVER_MESSAGE "Game Over! Press Space to Restart."

typedef struct {
  Vector2 position;
  Vector2 velocity;
  Color color;
  float radius;
  float lifespan;
  float fade;
  bool active;
} Particle;

enum GameState {
  GameOver,
  Running,
  Init,
};

typedef struct {
  struct Vector2 position;
  struct Vector2 velocity;
  float radius;
  bool active;
} Ball;

typedef struct {
  Rectangle rect;
  Color color;
  float fade;
  bool active;
} Brick;

enum GameState gameState = Init;

static Particle particles[MAX_PARTICLES];
static Brick bricks[ROWS_COUNT][COLS_COUNT];
static Rectangle bar = {0};
static Ball ball = {0};

static int score = 0;
static int level = 1;
static int bricksLeft = ROWS_COUNT * COLS_COUNT;
static int lives = 3;

// Sounds
static Sound hitBarSound;
static Sound destroyBrickSound;
static Sound looseSound;
static Sound resetSound;

static void DrawGame(void);
static void DrawScore(void);
static void DrawBricks(void);
static void DrawParticles(void);
static void UpdateGameFrame(void);
static void StartRound(void);
static void StartLevel(void);
static void UpdateTick(void);
static void ResetBall(void);
static float GetBallSpeed(void);
static void ResetBricks(void);
static void HandleBricksFade(void);
static void HandleBricksCollision(void);
static bool HandleBordersCollision(void);
static void HandleSpaceKeyPressed(void);
static void HandleArrowKeysPressed(void);
static void UnloadSounds(void);
static void InitGame(void);
static void HandleBarCollision(void);
static void SpawnParticles(Vector2, int, Color);
static void UpdateParticles(void);
static void UnloadGame(void);
static void FadeInBricks(void);
static void CheckForNextLevel(void);

int main(void) {
  InitGame();

  while (!WindowShouldClose()) {
    UpdateGameFrame();
    DrawGame();
  }

  UnloadGame();

  return 0;
}

void UnloadGame(void) {
  UnloadSounds();
  CloseAudioDevice();
  CloseWindow();
}

float GetCenter(float textWidth) { return WIDTH / 2.0f - textWidth / 2.0f; }

void DrawInitMessage() {
  float textWidth = MeasureText(INIT_MESSAGE, FONT_SIZE);
  float center = GetCenter(textWidth);

  DrawText(INIT_MESSAGE, center, HEIGHT / 2.0f, FONT_SIZE, WHITE);
}

void DrawGameOverMessage() {
  float textWidth = MeasureText(GAME_OVER_MESSAGE, FONT_SIZE);
  float center = GetCenter(textWidth);

  DrawText(GAME_OVER_MESSAGE, center, HEIGHT / 2.0f, FONT_SIZE, WHITE);
}

void DrawLevel() {
  char levelText[50];
  snprintf(levelText, sizeof(levelText), "Level: %d", level);
  int textWidth = MeasureText(levelText, FONT_SIZE);
  int posX = WIDTH - 160;

  DrawText(levelText, posX - textWidth, SCORE_PADDING, FONT_SIZE, WHITE);
}

void DrawScore() {
  char scoreText[50];
  snprintf(scoreText, sizeof(scoreText), "Score: %d", score);

  int textWidth = MeasureText(scoreText, FONT_SIZE);
  int posX = WIDTH - SCORE_PADDING;

  DrawText(scoreText, posX - textWidth, SCORE_PADDING, FONT_SIZE, WHITE);
}

void DrawLives() {
  char livesText[50];
  snprintf(livesText, sizeof(livesText), "Lives: %d", lives);

  int textWidth = MeasureText(livesText, FONT_SIZE);
  int posX = WIDTH - 265;

  DrawText(livesText, posX - textWidth, SCORE_PADDING, FONT_SIZE, WHITE);
}

void CheckForNextLevel() {
  if (bricksLeft == 0) {
    level++;
    StartLevel();
  }
}

void DrawBall(void) {
  if (!ball.active) {
    return;
  }

  DrawCircleV(ball.position, BALL_RADIUS, RED);
}

void DrawGame(void) {
  BeginDrawing();
  ClearBackground(BLACK);
  DrawScore();
  DrawLives();
  DrawLevel();
  DrawBricks();
  DrawBall();
  DrawRectangleRec(bar, BLUE);
  DrawParticles();

  if (gameState == Init) {
    DrawInitMessage();
  }

  if (gameState == GameOver) {
    DrawGameOverMessage();
  }

  EndDrawing();
}

void UpdateGameFrame(void) {
  static float accumulator = 0.0f;

  HandleSpaceKeyPressed();

  // Cap the frame time so a long stall doesn't cause a burst of ticks
  accumulator += fminf(GetFrameTime(), MAX_FRAME_TIME);

  while (accumulator >= TICK) {
    UpdateTick();
    accumulator -= TICK;
  }
}

void UpdateTick(void) {
  HandleArrowKeysPressed();
  UpdateParticles();

  if (gameState == Init) {
    HandleBricksFade();
    ResetBall();
  }

  if (gameState == Running) {
    ball.position.x += ball.velocity.x * TICK;
    ball.position.y += ball.velocity.y * TICK;

    if (HandleBordersCollision()) {
      return;
    }

    HandleBarCollision();
    HandleBricksCollision();
    CheckForNextLevel();
  }
}

void DrawParticles(void) {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    Particle particle = particles[i];

    if (particle.active) {
      Color fadedColor = Fade(particle.color, particle.fade);
      DrawCircleV(particle.position, particle.radius, fadedColor);
    }
  }
}

void SpawnParticles(Vector2 position, int count, Color color) {
  for (int i = 0; i < count; i++) {
    for (int j = 0; j < MAX_PARTICLES; j++) {
      Particle *particle = &particles[j];

      if (particle->active) {
        continue;
      }

      particle->position = position;
      particle->velocity = (Vector2){(float)GetRandomValue(-300, 300),
                                     (float)GetRandomValue(-300, 300)};
      particle->color = color;
      particle->radius = PARTICLE_RADIUS;
      particle->lifespan = PARTICLE_LIFESPAN;
      particle->active = true;
      particle->fade = 1.0f;
      break;
    }
  }
}

void ResetBricks() {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      bricks[i][j].active = true;
    }
  }
}

void HandleBricksFade(void) {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];

      if (!brick->active || brick->fade >= 1.0f) {
        continue;
      }

      brick->fade = fminf(brick->fade + TICK / BRICK_FADE_TIME, 1.0f);
    }
  }
}

void DestroyBrick(Brick *brick) {
  // Set the brick to inactive
  brick->active = false;
  brick->fade = 0.0f;

  // Increase score and decrease remaining brick count
  score += 10;
  bricksLeft--;

  Vector2 collisionPoint = {brick->rect.x + brick->rect.width / 2,
                            brick->rect.y + brick->rect.height / 2};
  SpawnParticles(collisionPoint, 20, brick->color);
  PlaySound(destroyBrickSound);
}

void HandleBarCollision() {
  // Only a ball falling onto the upper half of the bar bounces
  if (ball.velocity.y <= 0 || ball.position.y > bar.y + bar.height / 2.0f ||
      !CheckCollisionCircleRec(ball.position, ball.radius, bar)) {
    return;
  }

  // Move ball back to prevent sticking
  ball.position.y = INITIAL_BALL_Y;

  // Bounce angle depends on where the ball hits the bar, speed stays constant
  float barCenter = bar.x + (bar.width / 2.0f);
  float offset = (ball.position.x - barCenter) / (bar.width / 2.0f);
  float angle = fmaxf(-1.0f, fminf(offset, 1.0f)) * MAX_BOUNCE_ANGLE;
  float speed = GetBallSpeed();

  ball.velocity.x = speed * sinf(angle);
  ball.velocity.y = -speed * cosf(angle);

  PlaySound(hitBarSound);
}

void BounceOffRect(Rectangle rect) {
  // Vector from the closest point of the rectangle to the ball center
  float dx = ball.position.x -
             fmaxf(rect.x, fminf(ball.position.x, rect.x + rect.width));
  float dy = ball.position.y -
             fmaxf(rect.y, fminf(ball.position.y, rect.y + rect.height));

  bool approachingX = dx * ball.velocity.x < 0;
  bool approachingY = dy * ball.velocity.y < 0;

  // Only flip an axis along which the ball is actually approaching. On a corner
  // hit where both qualify, take the one facing the ball the most.
  if (approachingX && (!approachingY || fabsf(dx) > fabsf(dy))) {
    ball.velocity.x *= -1;
  } else if (approachingY) {
    ball.velocity.y *= -1;
  }
}

void HandleBricksCollision(void) {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];

      if (!brick->active ||
          !CheckCollisionCircleRec(ball.position, ball.radius, brick->rect)) {
        continue;
      }

      BounceOffRect(brick->rect);
      DestroyBrick(brick);
      return;
    }
  }
}

void HandleBottomCollision(void) {
  PlaySound(looseSound);
  lives--;

  if (lives > 0) {
    // Destroyed bricks stay destroyed
    StartRound();
    return;
  }

  ball.active = false;
  gameState = GameOver;
}

bool HandleBordersCollision(void) {
  if (ball.position.x > WIDTH - BALL_RADIUS) {
    ball.position.x = WIDTH - BALL_RADIUS;
    ball.velocity.x *= -1;
  }

  if (ball.position.x < BALL_RADIUS) {
    ball.position.x = BALL_RADIUS;
    ball.velocity.x *= -1;
  }

  if (ball.position.y < BALL_RADIUS) {
    ball.position.y = BALL_RADIUS;
    ball.velocity.y *= -1;
  }

  if (ball.position.y > HEIGHT - BALL_RADIUS) {
    HandleBottomCollision();
    return true;
  }

  return false;
}

void UpdateParticles() {
  for (int i = 0; i < MAX_PARTICLES; i++) {
    Particle *particle = &particles[i];

    if (!particle->active) {
      continue;
    }

    particle->position.x += particle->velocity.x * TICK;
    particle->position.y += particle->velocity.y * TICK;
    particle->velocity.y += PARTICLE_GRAVITY * TICK;

    particle->lifespan -= TICK;
    particle->fade = particle->lifespan / PARTICLE_LIFESPAN;

    if (particle->lifespan <= 0) {
      particle->active = false;
    }
  }
}

float GetBallSpeed(void) {
  return fminf(BALL_SPEED + (level - 1) * SPEED_INCREMENT, MAX_BALL_SPEED);
}

// Put the ball on the bar, ready to be launched straight up
void ResetBall() {
  ball.position.x = bar.x + bar.width / 2.0f;
  ball.position.y = INITIAL_BALL_Y;
  ball.velocity.x = 0.0f;
  ball.velocity.y = -GetBallSpeed();
}

Color LerpColor(Color startColor, Color endColor, float t) {
  return (Color){(int)(startColor.r + t * (endColor.r - startColor.r)),
                 (int)(startColor.g + t * (endColor.g - startColor.g)),
                 (int)(startColor.b + t * (endColor.b - startColor.b)),
                 (int)(startColor.a + t * (endColor.a - startColor.a))};
}

void DrawBricks() {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick brick = bricks[i][j];

      if (!brick.active) {
        continue;
      }

      DrawRectangleRec(brick.rect, Fade(brick.color, brick.fade));
    }
  }
}

void StartRound() {
  gameState = Init;
  ball.active = true;
  ResetBall();
}

void StartLevel() {
  ResetBricks();
  bricksLeft = ROWS_COUNT * COLS_COUNT;
  PlaySound(resetSound);
  StartRound();
}

void UnloadSounds() {
  UnloadSound(hitBarSound);
  UnloadSound(destroyBrickSound);
  UnloadSound(looseSound);
  UnloadSound(resetSound);
}

void HandleArrowKeysPressed() {
  if (IsKeyDown(KEY_LEFT)) {
    bar.x -= BAR_SPEED * TICK;
  }

  if (IsKeyDown(KEY_RIGHT)) {
    bar.x += BAR_SPEED * TICK;
  }

  bar.x = fmaxf(0.0f, fminf(bar.x, WIDTH - bar.width));
}

void FadeInBricks(void) {
  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];

      if (!brick->active) {
        continue;
      }

      brick->fade = 1.0f;
    }
  }
}

void HandleSpaceKeyPressed() {
  if (IsKeyPressed(KEY_SPACE)) {
    switch (gameState) {
    case Init:
      FadeInBricks();
      gameState = Running;
      break;
    case Running:
      break;
    case GameOver:
      score = 0;
      level = 1;
      lives = 3;
      StartLevel();
      break;
    }
  }
}

void InitBricks() {
  Color startColor = RED;
  Color endColor = GREEN;

  for (int i = 0; i < ROWS_COUNT; i++) {
    for (int j = 0; j < COLS_COUNT; j++) {
      Brick *brick = &bricks[i][j];

      // Calculate interpolation factors based on brick's row and column
      float rowFactor = (float)i / (ROWS_COUNT - 1);
      float colFactor = (float)j / (COLS_COUNT - 1);

      Color start = LerpColor(startColor, endColor, rowFactor);
      Color end = LerpColor(startColor, endColor, colFactor);
      Color brickColor = LerpColor(start, end, 0.2f);

      Rectangle rect = {
          .x = j * (BRICK_WIDTH + BRICK_PADDING) + BRICKS_LEFT_PADDING,
          .y = i * (BRICK_HEIGHT + BRICK_PADDING) + BRICKS_TOP_PADDING,
          .width = BRICK_WIDTH,
          .height = BRICK_HEIGHT,
      };

      brick->active = true;
      brick->fade = 0.0f;
      brick->color = brickColor;
      brick->rect = rect;
    }
  }
}

void InitSounds() {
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
}

void InitGame() {
  SetConfigFlags(FLAG_VSYNC_HINT);
  InitWindow(WIDTH, HEIGHT, "Arkanoid");
  // Fallback limit in case the driver ignores vsync
  SetTargetFPS(240);
  InitAudioDevice();
  InitSounds();
  InitBricks();

  for (int i = 0; i < MAX_PARTICLES; i++) {
    particles[i].active = false;
  }

  bar.x = (WIDTH / 2.0f) - (BAR_WIDTH / 2.0f);
  bar.y = INITIAL_BAR_Y;
  bar.width = BAR_WIDTH;
  bar.height = BAR_HEIGHT;

  ball.radius = BALL_RADIUS;
  StartRound();
}
