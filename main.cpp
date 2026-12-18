// FLIGHT GAME - STEP 8: two players (pilot + gunner), split screen
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/glut.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

// Everything we need to know about the plane
float px = 0, py = 5, pz = 0;   // position
float yaw = 0;                  // turned left/right, in degrees
float pitch = 0;                // nose up/down, in degrees
float roll = 0;                // leaning left/right (looks only, does not steer)
float speed = 8;                // units per second

float camX = 0, camY = 9, camZ = 14;   // where the camera is now
bool snapCamera = false;               // jump the camera (after wrapping around)

// ---- game state ----
enum State { PLAYING, CRASHED, WON };
State state = PLAYING;
int   score = 0;                // rings collected
float playTime = 0;             // seconds since the game started
int   winW = 1200, winH = 650;  // window size (we need it to draw the score)

const int NUM_RINGS = 12;
struct Ring {
    float x, y, z;              // where the centre of the ring is
    float angle;                // which way the ring faces (degrees around Y)
    bool  taken;                // already collected?
    float prevD;                // which side of the ring were we on last frame?
};
Ring rings[NUM_RINGS];

// ---- battle ----
const float PLANE_SCALE = 0.5f;     // the plane is drawn at half its size
const float GRAV = 25;              // how fast bombs fall
const float BULLET_SPEED = 45;
const int   SHIP_HP = 30;           // a bomb does 10 damage, a gun bullet does 1

float health = 100;                 // plane life: 0 = shot down
const char *endMsg = "CRASHED!";    // text shown when the game ends
float bombCooldown = 0;             // seconds until the next bomb is allowed
float hitFlash = 0;                 // red flash on screen after being hit
bool  dropKey = false;              // is SPACE held?

// ---- two players ----
bool  twoPlayer = false;            // press 1 = pilot only, 2 = pilot + gunner (split screen)
float gunYaw = 180, gunPitch = 0;   // where the gunner aims, relative to the plane (180 = backwards)
bool  gunLeft, gunRight, gunUp, gunDown, gunFire;   // gunner keys: J L I K F
float gunCooldown = 0;              // seconds until the next gun shot
float eyeX = 0, eyeY = 0, eyeZ = 0; // position of the camera that is being drawn right now
const float GUN_SPEED = 90;

const int NUM_SHIPS = 6;
struct Ship { float x, z, heading; int hp; float sink; float fireTimer; };
Ship ships[NUM_SHIPS];
int shipsTotal = 0, shipsDestroyed = 0;

struct Bomb   { float x, y, z, vx, vy, vz; bool alive; };
const int MAX_BOMBS = 20;
Bomb bombs[MAX_BOMBS];

struct Bullet { float x, y, z, vx, vy, vz, life; bool alive; };
const int MAX_BULLETS = 80;
Bullet bullets[MAX_BULLETS];            // enemy bullets (ships -> plane)
const int MAX_GUN_BULLETS = 100;
Bullet gunBullets[MAX_GUN_BULLETS];        // our bullets (gunner -> ships)

struct Particle { float x, y, z, vx, vy, vz, life, maxLife, size, grow, r, g, b; bool alive; };
const int MAX_PARTICLES = 800;
Particle particles[MAX_PARTICLES];

bool up, down, left_, right_, faster, slower;   // is this key held right now?
int lastTime = 0;               // time of the previous update, in ms

void buildWorld();    // defined further down; init() needs to know it exists
void getForward(float &dx, float &dy, float &dz);
void dirFromAngles(float yawDeg, float pitchDeg, float &dx, float &dy, float &dz);
void drawPart(float x, float y, float z, float w, float h, float l,
              float r, float g, float b);

// One-time settings
void init() {
    glClearColor(0.53f, 0.81f, 0.92f, 1.0f);   // sky blue background
    glEnable(GL_DEPTH_TEST);                   // near things hide far things
    buildWorld();                              // make the world once
}

// ---------------------------------------------------------------
//  THE WORLD
// ---------------------------------------------------------------
const float WORLD = 200;        // the world goes from -200 to +200
GLuint worldList;               // the whole world, recorded once

// Height of the ground at (x, z). Sines make smooth hills.
// K makes every wave fit the 400-wide world exactly, so the edges match.
float getHeight(float x, float z) {
    const float K = 6.28318f / 400.0f;
    float h = 14 * sin(2*K*x + 1) * cos(3*K*z)    // big hills
            +  8 * sin(5*K*x + 2*K*z)             // medium hills
            +  4 * sin(9*K*z - 4*K*x)             // small bumps
            +  3;
    return h;
}

// Colour of the ground at a given height
void setGroundColor(float h) {
    if      (h <  1.5f) glColor3f(0.90f, 0.84f, 0.55f);   // sand
    else if (h < 12.0f) glColor3f(0.25f, 0.62f - h * 0.015f, 0.22f);   // grass
    else if (h < 20.0f) glColor3f(0.45f, 0.40f, 0.35f);   // rock
    else                glColor3f(0.95f, 0.95f, 1.00f);   // snow
}

void drawTree(float x, float z, float size) {
    float h = getHeight(x, z);
    glPushMatrix();
        glTranslatef(x, h, z);
        glScalef(size, size, size);
        glColor3f(0.45f, 0.28f, 0.12f);                   // trunk
        glPushMatrix();
            glTranslatef(0, 1, 0);
            glScalef(0.6f, 2.0f, 0.6f);
            glutSolidCube(1);
        glPopMatrix();
        glColor3f(0.10f, 0.45f, 0.15f);                   // leaves: a cone
        glPushMatrix();
            glTranslatef(0, 2, 0);
            glRotatef(-90, 1, 0, 0);                      // cones point along z, turn it up
            glutSolidCone(1.8, 5, 10, 1);
        glPopMatrix();
    glPopMatrix();
}

void drawCloud(float x, float y, float z) {
    glColor3f(1, 1, 1);
    for (int i = 0; i < 5; i++) {                         // 5 flat cubes = 1 cloud
        glPushMatrix();
            glTranslatef(x + (rand() % 14) - 7, y + (rand() % 3), z + (rand() % 14) - 7);
            glScalef(8 + rand() % 6, 3, 8 + rand() % 6);
            glutSolidCube(1);
        glPopMatrix();
    }
}

// Builds the whole world ONCE and stores it in a "display list"
void buildWorld() {
    worldList = glGenLists(1);
    glNewList(worldList, GL_COMPILE);

    // water: one big blue square at height 0
    glColor3f(0.15f, 0.40f, 0.75f);
    glBegin(GL_QUADS);
        glVertex3f(-WORLD, 0, -WORLD);  glVertex3f(-WORLD, 0, WORLD);
        glVertex3f( WORLD, 0,  WORLD);  glVertex3f( WORLD, 0, -WORLD);
    glEnd();

    // ground: rows of triangles, every 5 units we ask getHeight()
    const float cell = 5;
    for (float z = -WORLD; z < WORLD; z += cell) {
        glBegin(GL_TRIANGLE_STRIP);
        for (float x = -WORLD; x <= WORLD; x += cell) {
            float h1 = getHeight(x, z);
            float h2 = getHeight(x, z + cell);
            setGroundColor(h1);  glVertex3f(x, h1, z);
            setGroundColor(h2);  glVertex3f(x, h2, z + cell);
        }
        glEnd();
    }

    // trees: random spots, but only on grass
    srand(7);                                    // same random numbers every run
    for (int i = 0; i < 500; i++) {
        float x = (rand() % 400) - 200;
        float z = (rand() % 400) - 200;
        float h = getHeight(x, z);
        if (h > 2 && h < 12)
            drawTree(x, z, 0.8f + (rand() % 10) / 10.0f);
    }

    // clouds
    for (int i = 0; i < 40; i++)
        drawCloud((rand() % 400) - 200, 55 + rand() % 20, (rand() % 400) - 200);

    glEndList();
}

// ---------------------------------------------------------------
//  BATTLE: ships, bombs, bullets, smoke
// ---------------------------------------------------------------
float randf(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }

// Create one particle (a puff of smoke or a spark) in the first free slot
void spawnParticle(float x, float y, float z, float vx, float vy, float vz,
                   float life, float size, float grow, float r, float g, float b) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (particles[i].alive) continue;
        Particle &p = particles[i];
        p.x = x;  p.y = y;  p.z = z;
        p.vx = vx;  p.vy = vy;  p.vz = vz;
        p.life = life;  p.maxLife = life;
        p.size = size;  p.grow = grow;
        p.r = r;  p.g = g;  p.b = b;
        p.alive = true;
        return;
    }
}

// grey smoke that rises slowly and grows
void emitSmoke(float x, float y, float z, float scale) {
    float c = randf(0.12f, 0.3f);
    spawnParticle(x, y, z, randf(-0.8f, 0.8f), randf(3, 5), randf(-0.8f, 0.8f),
                  randf(2.5f, 4.0f), 1.0f * scale, 0.9f * scale, c, c, c);
}

// fire: orange sparks flying out in all directions
void emitBurst(float x, float y, float z, int count, float power) {
    for (int i = 0; i < count; i++)
        spawnParticle(x, y, z,
                      randf(-1, 1) * power, randf(0.2f, 1) * power, randf(-1, 1) * power,
                      randf(0.4f, 0.9f), 1.0f, -0.6f, 1.0f, randf(0.3f, 0.8f), 0.1f);
}

// Put the ships in deep water, far from each other and from the start
void placeShips() {
    srand(21);
    int n = 0;
    for (int tries = 0; tries < 5000 && n < NUM_SHIPS; tries++) {
        float x = randf(-180, 180);
        float z = randf(-180, 180);
        bool ok = getHeight(x, z) < -4 && getHeight(x + 12, z) < -2 && getHeight(x - 12, z) < -2
               && getHeight(x, z + 12) < -2 && getHeight(x, z - 12) < -2;     // deep water all around
        for (int j = 0; j < n; j++)
            if (fabs(x - ships[j].x) + fabs(z - ships[j].z) < 60) ok = false;  // not too close together
        if (fabs(x + 28) + fabs(z + 106) < 70) ok = false;                     // not at the start
        if (!ok) continue;
        ships[n].x = x;
        ships[n].z = z;
        ships[n].heading = randf(0, 360);
        ships[n].hp = SHIP_HP;
        ships[n].sink = 0;
        ships[n].fireTimer = randf(1, 3);
        n++;
    }
    shipsTotal = n;
    for (; n < NUM_SHIPS; n++) {                 // unused slots: already sunk, hidden
        ships[n].x = ships[n].z = 0;  ships[n].hp = 0;  ships[n].sink = 10;
    }
    srand(glutGet(GLUT_ELAPSED_TIME));           // from now on, truly random numbers
}

void damageShip(int i, int amount) {
    if (ships[i].hp <= 0) return;                 // already sunk
    ships[i].hp -= amount;
    emitBurst(ships[i].x, 3, ships[i].z, amount * 5 / 2 + 1, 8);
    if (ships[i].hp <= 0) {
        shipsDestroyed++;
        emitBurst(ships[i].x, 3, ships[i].z, 60, 12);
    }
}

// SPACE: drop a bomb. It starts with the plane's own velocity.
void dropBomb() {
    if (bombCooldown > 0 || state != PLAYING) return;
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (bombs[i].alive) continue;
        float fx, fy, fz;
        getForward(fx, fy, fz);
        bombs[i].x = px;  bombs[i].y = py - 0.6f;  bombs[i].z = pz;
        bombs[i].vx = fx * speed;
        bombs[i].vy = fy * speed;
        bombs[i].vz = fz * speed;
        bombs[i].alive = true;
        bombCooldown = 0.5f;
        return;
    }
}

void updateBombs(float dt) {
    for (int i = 0; i < MAX_BOMBS; i++) {
        Bomb &b = bombs[i];
        if (!b.alive) continue;
        b.vy -= GRAV * dt;                       // gravity pulls it down
        b.x += b.vx * dt;  b.y += b.vy * dt;  b.z += b.vz * dt;

        bool done = false;
        if (b.y < 3.5f) {                        // low enough to hit a deck?
            for (int k = 0; k < NUM_SHIPS; k++) {
                if (ships[k].hp <= 0) continue;
                float dx = b.x - ships[k].x, dz = b.z - ships[k].z;
                if (sqrt(dx * dx + dz * dz) < 7.5f) {
                    damageShip(k, 10);
                    done = true;
                    break;
                }
            }
        }
        if (!done) {                             // or the ground / sea?
            float g = getHeight(b.x, b.z);
            if (g < 0) g = 0;
            if (b.y <= g) {
                emitBurst(b.x, g + 0.3f, b.z, 6, 3);
                done = true;
            }
        }
        if (done) b.alive = false;
    }
}

// A ship shoots at where it thinks the plane will be
void fireBullet(Ship &s) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].alive) continue;
        float mx = s.x, my = 4.0f, mz = s.z;                 // gun position
        float fx, fy, fz;
        getForward(fx, fy, fz);
        float dist = sqrt((px - mx) * (px - mx) + (py - my) * (py - my) + (pz - mz) * (pz - mz));
        float t = dist / BULLET_SPEED;                       // time the bullet needs to arrive
        float tx = px + fx * speed * t * 0.8f + randf(-4, 4);   // aim ahead of the plane, not perfectly
        float ty = py + fy * speed * t * 0.8f + randf(-4, 4);
        float tz = pz + fz * speed * t * 0.8f + randf(-4, 4);
        float len = sqrt((tx - mx) * (tx - mx) + (ty - my) * (ty - my) + (tz - mz) * (tz - mz));
        bullets[i].x = mx;  bullets[i].y = my;  bullets[i].z = mz;
        bullets[i].vx = (tx - mx) / len * BULLET_SPEED;
        bullets[i].vy = (ty - my) / len * BULLET_SPEED;
        bullets[i].vz = (tz - mz) / len * BULLET_SPEED;
        bullets[i].life = 4;
        bullets[i].alive = true;
        emitBurst(mx, my, mz, 4, 3);                         // muzzle flash
        return;
    }
}

void updateShips(float dt) {
    for (int i = 0; i < NUM_SHIPS; i++) {
        Ship &s = ships[i];
        if (s.hp <= 0 && s.sink < 8) s.sink += 1.2f * dt;    // sunk ships slowly go down

        int damage = (SHIP_HP - s.hp + 9) / 10;              // 0 = fine ... 3 = destroyed
        if (damage > 3) damage = 3;
        if (damage > 0 && s.sink < 6) {                      // damaged: smoke from the funnel
            if (randf(0, 1) < damage * 10 * dt) {
                float h = s.heading * 3.14159f / 180;
                emitSmoke(s.x - 1.5f * sin(h), 3.6f - s.sink, s.z - 1.5f * cos(h), 1.0f + 0.3f * damage);
            }
        }
        if (s.hp <= 0) continue;

        s.fireTimer -= dt;                                   // alive: shoot if the plane is near
        float dx = px - s.x, dy = py - 4, dz = pz - s.z;
        if (state == PLAYING && s.fireTimer <= 0 && sqrt(dx*dx + dy*dy + dz*dz) < 100) {
            fireBullet(s);
            s.fireTimer = 1.2f + randf(0, 0.6f);
        }
    }
}

void updateBullets(float dt) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet &b = bullets[i];
        if (!b.alive) continue;
        b.x += b.vx * dt;  b.y += b.vy * dt;  b.z += b.vz * dt;
        b.life -= dt;
        float g = getHeight(b.x, b.z);
        if (g < 0) g = 0;
        if (b.life <= 0 || b.y < g) { b.alive = false; continue; }

        float dx = b.x - px, dy = b.y - py, dz = b.z - pz;   // did it hit the plane?
        if (state == PLAYING && sqrt(dx*dx + dy*dy + dz*dz) < 2.0f) {
            b.alive = false;
            health -= 10;
            hitFlash = 0.3f;
            emitBurst(px, py, pz, 12, 5);
            if (health <= 0) {
                health = 0;
                state = CRASHED;
                endMsg = "SHOT DOWN!";
            }
        }
    }
}

// ---- the gunner ----
float gunnerYaw()   { return yaw + gunYaw; }                 // the turret turns together with the plane
float gunnerPitch() {
    float p = pitch + gunPitch;
    if (p >  85) p =  85;
    if (p < -85) p = -85;
    return p;
}

// Where the gunner's eyes are: in a rear turret, just behind the tail
void getGunnerEye(float &x, float &y, float &z) {
    float yr = yaw * 3.14159f / 180;
    x = px + sin(yr) * 1.8f;               // 1.8 units behind the plane's centre (the tail ends at 1.3)
    y = py + 1.0f;
    z = pz + cos(yr) * 1.8f;
}

void fireGun() {
    for (int i = 0; i < MAX_GUN_BULLETS; i++) {
        if (gunBullets[i].alive) continue;
        float ex, ey, ez;
        getGunnerEye(ex, ey, ez);
        float dx, dy, dz;
        dirFromAngles(gunnerYaw(), gunnerPitch(), dx, dy, dz);
        dx += randf(-0.015f, 0.015f);      // a tiny bit of shake
        dy += randf(-0.015f, 0.015f);
        dz += randf(-0.015f, 0.015f);
        float len = sqrt(dx * dx + dy * dy + dz * dz);
        gunBullets[i].x = ex;  gunBullets[i].y = ey;  gunBullets[i].z = ez;
        gunBullets[i].vx = dx / len * GUN_SPEED;
        gunBullets[i].vy = dy / len * GUN_SPEED;
        gunBullets[i].vz = dz / len * GUN_SPEED;
        gunBullets[i].life = 2;
        gunBullets[i].alive = true;
        gunCooldown = 0.1f;                // 10 shots per second
        return;
    }
}

void updateGunBullets(float dt) {
    for (int i = 0; i < MAX_GUN_BULLETS; i++) {
        Bullet &b = gunBullets[i];
        if (!b.alive) continue;
        b.x += b.vx * dt;  b.y += b.vy * dt;  b.z += b.vz * dt;
        b.life -= dt;
        float g = getHeight(b.x, b.z);
        if (g < 0) g = 0;
        if (b.life <= 0 || b.y < g) { b.alive = false; continue; }

        for (int k = 0; k < NUM_SHIPS; k++) {                // did it hit a ship?
            if (ships[k].hp <= 0) continue;
            float dx = b.x - ships[k].x, dz = b.z - ships[k].z;
            if (sqrt(dx * dx + dz * dz) < 7.5f && b.y > -1 && b.y < 6.5f) {
                damageShip(k, 1);
                b.alive = false;
                break;
            }
        }
    }
}

void updateParticles(float dt) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle &p = particles[i];
        if (!p.alive) continue;
        p.life -= dt;
        if (p.life <= 0) { p.alive = false; continue; }
        p.x += p.vx * dt;  p.y += p.vy * dt;  p.z += p.vz * dt;
        p.size += p.grow * dt;
        if (p.size < 0.1f) p.size = 0.1f;
    }
}

// Start (or restart) the whole game
void resetGame() {
    const float R = 110;                          // the rings sit on a circle of radius 110
    for (int i = 0; i < NUM_RINGS; i++) {
        float t = i * 30 * 3.14159f / 180;        // 12 rings, 30 degrees apart
        float x = R * sin(t);
        float z = -R * cos(t);
        float ground = getHeight(x, z);
        if (ground < 0) ground = 0;
        rings[i].x = x;
        rings[i].z = z;
        rings[i].y = ground + 14 + 6 * sin(i * 1.7f);   // a bit different height each time
        rings[i].angle = 90 - i * 30;                   // face along the circle
        rings[i].taken = false;
    }

    // the plane starts on the same circle, 15 degrees before ring 0, flying along it
    float t = -15 * 3.14159f / 180;
    px = R * sin(t);
    pz = -R * cos(t);
    float g = getHeight(px, pz);
    if (g < 0) g = 0;
    py = g + 18;
    yaw = atan2(-cos(t), -sin(t)) * 180 / 3.14159f;
    pitch = 0;  roll = 0;  speed = 14;
    up = down = left_ = right_ = faster = slower = false;

    // remember which side of each ring we are on
    for (int i = 0; i < NUM_RINGS; i++) {
        float a = rings[i].angle * 3.14159f / 180;
        rings[i].prevD = (px - rings[i].x) * sin(a) + (pz - rings[i].z) * cos(a);
    }

    state = PLAYING;
    score = 0;
    playTime = 0;
    snapCamera = true;

    // battle
    health = 100;
    endMsg = "CRASHED!";
    bombCooldown = 0;
    hitFlash = 0;
    dropKey = false;
    shipsDestroyed = 0;
    for (int i = 0; i < MAX_BOMBS; i++)     bombs[i].alive = false;
    for (int i = 0; i < MAX_BULLETS; i++)   bullets[i].alive = false;
    for (int i = 0; i < MAX_PARTICLES; i++) particles[i].alive = false;
    placeShips();

    // gunner
    gunYaw = 180;  gunPitch = 0;  gunCooldown = 0;
    gunLeft = gunRight = gunUp = gunDown = gunFire = false;
    for (int i = 0; i < MAX_GUN_BULLETS; i++) gunBullets[i].alive = false;
}

// Draw all rings that are not collected yet
void drawRings() {
    for (int i = 0; i < NUM_RINGS; i++) {
        if (rings[i].taken) continue;
        glPushMatrix();
            glTranslatef(rings[i].x, rings[i].y, rings[i].z);
            glRotatef(rings[i].angle, 0, 1, 0);       // a torus faces +z, turn it
            glColor3f(1.0f, 0.8f, 0.1f);
            glutSolidTorus(0.6, 6.5, 10, 24);         // tube radius, ring radius
            glColor3f(0.8f, 0.4f, 0.0f);
            glutWireTorus(0.62, 6.5, 10, 24);         // dark outline
        glPopMatrix();
    }
}

// Write text at pixel position (x, y)
void drawText(float x, float y, const char *text) {
    glRasterPos2f(x, y);
    for (const char *c = text; *c; c++)
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_18, *c);
}

// The score, timer and messages, drawn flat on top of the 3D scene
void drawHUD(int w, int h) {
    // switch to 2D: (0,0) = bottom-left corner, 1 unit = 1 pixel
    glMatrixMode(GL_PROJECTION);  glPushMatrix();  glLoadIdentity();
    gluOrtho2D(0, w, 0, h);
    glMatrixMode(GL_MODELVIEW);   glPushMatrix();  glLoadIdentity();
    glDisable(GL_DEPTH_TEST);                     // the text must be on top of everything

    if (hitFlash > 0) {                           // red flash when we are hit
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1, 0, 0, hitFlash * 1.2f);
        glBegin(GL_QUADS);
            glVertex2f(0, 0);  glVertex2f(w, 0);  glVertex2f(w, h);  glVertex2f(0, h);
        glEnd();
        glDisable(GL_BLEND);
    }

    float ground = getHeight(px, pz);
    if (ground < 0) ground = 0;

    char buf[100];
    glColor3f(1, 1, 1);
    sprintf(buf, "Rings: %d / %d", score, NUM_RINGS);   drawText(20, h - 30, buf);
    sprintf(buf, "Time: %.1f s", playTime);             drawText(20, h - 55, buf);
    sprintf(buf, "Speed: %.0f", speed);                 drawText(20, h - 80, buf);
    sprintf(buf, "Height: %.0f", py - ground);          drawText(20, h - 105, buf);
    sprintf(buf, "Ships: %d / %d", shipsDestroyed, shipsTotal);   drawText(20, h - 130, buf);
    sprintf(buf, "Health: %.0f", health);               drawText(20, h - 155, buf);

    // health bar: grey background, coloured fill (green -> red)
    glColor3f(0.2f, 0.2f, 0.2f);
    glBegin(GL_QUADS);
        glVertex2f(20, h - 180);  glVertex2f(220, h - 180);
        glVertex2f(220, h - 166); glVertex2f(20, h - 166);
    glEnd();
    glColor3f(1 - health / 100, health / 100, 0.1f);
    glBegin(GL_QUADS);
        glVertex2f(20, h - 180);  glVertex2f(20 + 2 * health, h - 180);
        glVertex2f(20 + 2 * health, h - 166); glVertex2f(20, h - 166);
    glEnd();

    glColor3f(0.9f, 0.9f, 0.9f);
    drawText(20, 40, "SPACE = bomb   Arrows = steer   W/S = speed");
    drawText(20, 20, "R = restart   1 = solo   2 = two players");

    if (state == CRASHED) {
        glColor3f(1.0f, 0.2f, 0.2f);
        sprintf(buf, "%s  Press R to restart", endMsg);
        drawText(w / 2 - 140, h / 2 + 20, buf);
    }
    if (state == WON) {
        glColor3f(1.0f, 0.9f, 0.1f);
        sprintf(buf, "ALL RINGS!  Time %.1f s.  Press R to play again", playTime);
        drawText(w / 2 - 200, h / 2 + 20, buf);
    }

    // back to 3D
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);  glPopMatrix();
    glMatrixMode(GL_MODELVIEW);   glPopMatrix();
}

// Which way is the nose pointing? Fills dx, dy, dz (a vector of length 1)
// Turn two angles into a direction arrow of length 1 (the maths from Step 3)
void dirFromAngles(float yawDeg, float pitchDeg, float &dx, float &dy, float &dz) {
    float y = yawDeg   * 3.14159f / 180;     // sin and cos need radians
    float p = pitchDeg * 3.14159f / 180;
    dx = -sin(y) * cos(p);
    dy =  sin(p);
    dz = -cos(y) * cos(p);
}

void getForward(float &dx, float &dy, float &dz) {
    dirFromAngles(yaw, pitch, dx, dy, dz);
}

// Draws one box: (x,y,z) = where it goes, (w,h,l) = width, height, length
void drawPart(float x, float y, float z, float w, float h, float l,
              float r, float g, float b) {
    glPushMatrix();
        glTranslatef(x, y, z);      // 2nd: move it into place
        glScalef(w, h, l);          // 1st: stretch the cube
        glColor3f(r, g, b);
        glutSolidCube(1);
        glColor3f(0, 0, 0);
        glutWireCube(1.01);         // black outline
    glPopMatrix();
}

// The whole plane, built around its own center. Its nose points to -z.
void drawPlane() {
    //         x      y      z      w     h     l      color
    drawPart(  0,     0,     0,     0.8,  0.8,  5.0,   0.95, 0.95, 0.95); // body
    drawPart(  0,     0,    -2.9,   0.6,  0.6,  0.8,   0.9,  0.2,  0.2 ); // nose
    drawPart(  0,     0.5,  -1.5,   0.6,  0.4,  1.0,   0.2,  0.3,  0.6 ); // cockpit
    drawPart( -2.4,   0,    -0.3,   4.0,  0.15, 1.4,   0.9,  0.2,  0.2 ); // left wing
    drawPart(  2.4,   0,    -0.3,   4.0,  0.15, 1.4,   0.9,  0.2,  0.2 ); // right wing
    drawPart( -1.1,   0,     2.1,   1.4,  0.12, 0.8,   0.9,  0.2,  0.2 ); // left tail wing
    drawPart(  1.1,   0,     2.1,   1.4,  0.12, 0.8,   0.9,  0.2,  0.2 ); // right tail wing
    drawPart(  0,     1.0,   2.1,   0.15, 1.3,  0.8,   0.9,  0.2,  0.2 ); // tail fin
}

// A battleship, built from boxes like the plane. It lies along its own z axis.
void drawShip(Ship &s) {
    glPushMatrix();
        glTranslatef(s.x, -s.sink, s.z);
        glRotatef(s.heading, 0, 1, 0);
        //       x    y     z     w    h    l     colour
        drawPart(0,  0.4f,  0,    4.0f, 1.6f, 14,  0.45f, 0.47f, 0.50f);   // hull
        drawPart(0,  0.4f, -8,    2.4f, 1.4f, 2.5f, 0.45f, 0.47f, 0.50f);  // bow
        drawPart(0,  1.35f, 0,    3.4f, 0.2f, 12,  0.30f, 0.32f, 0.35f);   // deck
        drawPart(0,  2.5f,  1.5f, 2.0f, 2.2f, 3.0f, 0.60f, 0.62f, 0.65f);  // bridge
        drawPart(0,  4.0f,  1.5f, 1.2f, 1.0f, 1.6f, 0.60f, 0.62f, 0.65f);  // bridge top
        drawPart(0,  3.6f, -1.5f, 0.9f, 1.6f, 0.9f, 0.20f, 0.20f, 0.20f);  // funnel
        drawPart(0,  1.9f, -4.5f, 1.6f, 0.8f, 1.6f, 0.40f, 0.42f, 0.45f);  // front gun turret
        drawPart(0,  2.0f, -6.0f, 0.25f, 0.25f, 2.6f, 0.20f, 0.20f, 0.20f);// front barrel
        drawPart(0,  1.9f,  5.0f, 1.6f, 0.8f, 1.6f, 0.40f, 0.42f, 0.45f);  // rear gun turret
        drawPart(0,  2.0f,  6.5f, 0.25f, 0.25f, 2.6f, 0.20f, 0.20f, 0.20f);// rear barrel
    glPopMatrix();
}

void drawShips() {
    for (int i = 0; i < NUM_SHIPS; i++)
        if (ships[i].sink < 7) drawShip(ships[i]);
}

void drawBombs() {
    glColor3f(0.1f, 0.1f, 0.1f);
    for (int i = 0; i < MAX_BOMBS; i++) {
        if (!bombs[i].alive) continue;
        glPushMatrix();
            glTranslatef(bombs[i].x, bombs[i].y, bombs[i].z);
            glutSolidSphere(0.4, 8, 6);
        glPopMatrix();
    }
}

void drawBullets() {
    glColor3f(1.0f, 0.9f, 0.2f);
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].alive) continue;
        glPushMatrix();
            glTranslatef(bullets[i].x, bullets[i].y, bullets[i].z);
            glutSolidSphere(0.4, 6, 4);
        glPopMatrix();
    }
}

// Smoke and fire. Drawn last, half transparent (blending).
void drawParticles() {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);                     // transparent things must not hide other things
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle &p = particles[i];
        if (!p.alive) continue;
        float cdx = p.x - eyeX, cdy = p.y - eyeY, cdz = p.z - eyeZ;
        if (cdx * cdx + cdy * cdy + cdz * cdz < 16) continue;   // too close to the camera: skip
        float alpha = p.life / p.maxLife;      // fades out as it gets old
        if (p.r < 0.5f) alpha *= 0.7f;         // smoke is a bit see-through
        glColor4f(p.r, p.g, p.b, alpha);
        glPushMatrix();
            glTranslatef(p.x, p.y, p.z);
            glutSolidSphere(p.size * 0.5f, 10, 8);
        glPopMatrix();
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// Bomb sight: a red circle on the ground where a bomb dropped NOW would land
void drawBombSight() {
    float fx, fy, fz;
    getForward(fx, fy, fz);
    float vx = fx * speed, vy = fy * speed, vz = fz * speed;
    float g = 0, lx = px, lz = pz;
    for (int k = 0; k < 2; k++) {                          // 2 rounds: the ground height depends on the landing spot
        float h = py - 0.6f - g;
        if (h < 0.1f) h = 0.1f;
        float t = (vy + sqrt(vy * vy + 2 * GRAV * h)) / GRAV;   // fall time (from the bomb equation)
        lx = px + vx * t;
        lz = pz + vz * t;
        g = getHeight(lx, lz);
        if (g < 0) g = 0;
    }
    glColor3f(1.0f, 0.1f, 0.1f);
    glLineWidth(2);
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 24; i++) {
        float a = i * 3.14159f * 2 / 24;
        glVertex3f(lx + 4 * cos(a), g + 0.4f, lz + 4 * sin(a));
    }
    glEnd();
    glBegin(GL_LINES);
        glVertex3f(lx - 2, g + 0.4f, lz);  glVertex3f(lx + 2, g + 0.4f, lz);
        glVertex3f(lx, g + 0.4f, lz - 2);  glVertex3f(lx, g + 0.4f, lz + 2);
    glEnd();
    glLineWidth(1);
}

void drawGunBullets() {
    glColor3f(0.3f, 1.0f, 0.3f);                     // our tracers are green
    for (int i = 0; i < MAX_GUN_BULLETS; i++) {
        if (!gunBullets[i].alive) continue;
        float cdx = gunBullets[i].x - eyeX, cdy = gunBullets[i].y - eyeY, cdz = gunBullets[i].z - eyeZ;
        if (cdx * cdx + cdy * cdy + cdz * cdz < 25) continue;   // too close to the camera: skip
        glPushMatrix();
            glTranslatef(gunBullets[i].x, gunBullets[i].y, gunBullets[i].z);
            glutSolidSphere(0.25, 6, 4);
        glPopMatrix();
    }
}

// The gunner's screen: crosshair + a few numbers
void drawGunnerHUD(int w, int h) {
    glMatrixMode(GL_PROJECTION);  glPushMatrix();  glLoadIdentity();
    gluOrtho2D(0, w, 0, h);
    glMatrixMode(GL_MODELVIEW);   glPushMatrix();  glLoadIdentity();
    glDisable(GL_DEPTH_TEST);

    if (hitFlash > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1, 0, 0, hitFlash * 1.2f);
        glBegin(GL_QUADS);
            glVertex2f(0, 0);  glVertex2f(w, 0);  glVertex2f(w, h);  glVertex2f(0, h);
        glEnd();
        glDisable(GL_BLEND);
    }

    float cx = w / 2.0f, cy = h / 2.0f;              // crosshair in the middle
    glColor3f(0.3f, 1.0f, 0.3f);
    glLineWidth(2);
    glBegin(GL_LINES);
        glVertex2f(cx - 20, cy);  glVertex2f(cx - 7, cy);
        glVertex2f(cx + 7, cy);   glVertex2f(cx + 20, cy);
        glVertex2f(cx, cy - 20);  glVertex2f(cx, cy - 7);
        glVertex2f(cx, cy + 7);   glVertex2f(cx, cy + 20);
    glEnd();
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 24; i++) {
        float a = i * 3.14159f * 2 / 24;
        glVertex2f(cx + 28 * cos(a), cy + 28 * sin(a));
    }
    glEnd();
    glLineWidth(1);

    char buf[100];
    glColor3f(1, 1, 1);
    drawText(20, h - 30, "GUNNER");
    sprintf(buf, "Ships: %d / %d", shipsDestroyed, shipsTotal);   drawText(20, h - 55, buf);
    sprintf(buf, "Health: %.0f", health);                         drawText(20, h - 80, buf);
    drawText(20, 20, "I/J/K/L = aim turret   F = fire");

    if (state == CRASHED) {
        glColor3f(1.0f, 0.2f, 0.2f);
        drawText(w / 2 - 70, h / 2 + 60, endMsg);
    }

    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);  glPopMatrix();
    glMatrixMode(GL_MODELVIEW);   glPopMatrix();
}

// A white line between the two halves of the window
void drawDivider() {
    glViewport(0, 0, winW, winH);
    glMatrixMode(GL_PROJECTION);  glPushMatrix();  glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);   glPushMatrix();  glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glColor3f(1, 1, 1);
    glLineWidth(3);
    glBegin(GL_LINES);
        glVertex2f(winW / 2, 0);  glVertex2f(winW / 2, winH);
    glEnd();
    glLineWidth(1);
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);  glPopMatrix();
    glMatrixMode(GL_MODELVIEW);   glPopMatrix();
}

// Draw the whole 3D world as seen from ONE camera
void drawScene(float ex, float ey, float ez, float tx, float ty, float tz, bool pilot) {
    eyeX = ex;  eyeY = ey;  eyeZ = ez;
    glLoadIdentity();
    gluLookAt(ex, ey, ez,        // eye
              tx, ty, tz,        // target
              0, 1, 0);          // up

    glCallList(worldList);
    drawRings();
    drawShips();
    drawBombs();
    drawBullets();
    drawGunBullets();
    if (pilot && state == PLAYING) drawBombSight();   // only the pilot needs the bomb sight

    // the plane
    glPushMatrix();
        glTranslatef(px, py, pz);       // 4th: move it to its position
        glRotatef(yaw,   0, 1, 0);      // 3rd: turn it left or right
        glRotatef(pitch, 1, 0, 0);      // 2nd: tilt the nose up or down
        glRotatef(roll,  0, 0, 1);      // 2nd: lean the wings
        glScalef(PLANE_SCALE, PLANE_SCALE, PLANE_SCALE);   // 1st: make it half size
        drawPlane();
    glPopMatrix();

    drawParticles();
}

// Choose the part of the window to draw into, and the lens for it
void setView(int x, int y, int w, int h) {
    glViewport(x, y, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60, (float)w / h, 0.1, 500);
    glMatrixMode(GL_MODELVIEW);
}

// Draws one frame: once for the pilot, and once more for the gunner
void display() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float fx, fy, fz;
    getForward(fx, fy, fz);
    int pilotW = twoPlayer ? winW / 2 : winW;

    // 1. pilot: chase camera. Left half in two-player mode, the whole window in solo mode.
    setView(0, 0, pilotW, winH);
    drawScene(camX, camY, camZ,
              px + fx * 3.5f, py + fy * 3.5f, pz + fz * 3.5f, true);
    drawHUD(pilotW, winH);

    // 2. gunner: camera in the back seat, looking where the turret points. Right half.
    if (twoPlayer) {
        int gx = winW / 2;
        setView(gx, 0, winW - gx, winH);
        float ex, ey, ez, dx, dy, dz;
        getGunnerEye(ex, ey, ez);
        dirFromAngles(gunnerYaw(), gunnerPitch(), dx, dy, dz);
        drawScene(ex, ey, ez, ex + dx * 10, ey + dy * 10, ez + dz * 10, false);
        drawGunnerHUD(winW - gx, winH);
        drawDivider();
    }

    glutSwapBuffers();
}

// Runs when the window opens or is resized
void reshape(int w, int h) {
    if (h == 0) h = 1;
    winW = w;  winH = h;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(60, (float)w / h, 0.1, 500);
    glMatrixMode(GL_MODELVIEW);
}

// Runs about 60 times a second
void update(int value) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now - lastTime) / 1000.0f;   // seconds since last update
    lastTime = now;
    if (dt > 0.05f) dt = 0.05f;              // no huge jumps if the PC lags

    // after a crash nothing moves any more (until R is pressed)
    if (state == CRASHED) {
        if (hitFlash > 0) hitFlash -= dt;    // the red flash must still fade out
        updateParticles(dt);                 // smoke and fire keep moving
        glutPostRedisplay();
        glutTimerFunc(16, update, 0);
        return;
    }

    // 1. keys change the angles and the speed
    if (left_)  yaw   += 90 * dt;
    if (right_) yaw   -= 90 * dt;
    if (up)     pitch += 60 * dt;
    if (down)   pitch -= 60 * dt;
    if (faster) speed += 10 * dt;
    if (slower) speed -= 10 * dt;

    // 2. keep the values sensible
    if (pitch >  60) pitch =  60;
    if (pitch < -60) pitch = -60;
    if (speed > 35) speed = 35;
    if (speed <  5) speed =  5;

    // 3. angles -> direction the nose is pointing
    float dx, dy, dz;
    getForward(dx, dy, dz);

    // 4. move in that direction
    px += dx * speed * dt;
    py += dy * speed * dt;
    pz += dz * speed * dt;

    // 5. stay inside the world
    float ground = getHeight(px, pz);
    if (ground < 0) ground = 0;              // over the sea, the "floor" is the water
    if (py < ground + 0.6f) {
        if (state == PLAYING) {
            state = CRASHED;                 // we touched the ground: game over
            py = ground + 0.6f;
        } else {
            py = ground + 1.0f;              // after winning, just glide over the hills
        }
    }
    if (py > 90) py = 90;

    // did we fly through a ring? (only while playing)
    if (state == PLAYING) {
        playTime += dt;
        for (int i = 0; i < NUM_RINGS; i++) {
            if (rings[i].taken) continue;
            float a  = rings[i].angle * 3.14159f / 180;
            float rx = px - rings[i].x;
            float rz = pz - rings[i].z;
            float d = rx * sin(a) + rz * cos(a);     // in front of (+) or behind (-) the ring
            float u = rx * cos(a) - rz * sin(a);     // sideways, inside the ring plane
            float v = py - rings[i].y;               // up/down, inside the ring plane
            bool crossed = (rings[i].prevD * d <= 0) && (fabs(d - rings[i].prevD) < 15);
            if (crossed && sqrt(u * u + v * v) < 5.9f) {
                rings[i].taken = true;
                score++;
            }
            rings[i].prevD = d;
        }
        if (score == NUM_RINGS) state = WON;
    }
    if (px >  200) { px = -200; snapCamera = true; }
    if (px < -200) { px =  200; snapCamera = true; }
    if (pz >  200) { pz = -200; snapCamera = true; }
    if (pz < -200) { pz =  200; snapCamera = true; }

    // battle: bombs, ships, bullets and smoke
    bombCooldown -= dt;
    if (hitFlash > 0) hitFlash -= dt;
    if (dropKey) dropBomb();
    if (twoPlayer) {                                   // the gunner's turret
        if (gunLeft)  gunYaw   += 120 * dt;
        if (gunRight) gunYaw   -= 120 * dt;
        if (gunUp)    gunPitch +=  80 * dt;
        if (gunDown)  gunPitch -=  80 * dt;
        if (gunPitch >  80) gunPitch =  80;
        if (gunPitch < -80) gunPitch = -80;
        if (gunYaw > 360) gunYaw -= 360;
        if (gunYaw <   0) gunYaw += 360;
        gunCooldown -= dt;
        if (gunFire && gunCooldown <= 0 && state == PLAYING) fireGun();
    }
    updateGunBullets(dt);
    updateBombs(dt);
    updateShips(dt);
    updateBullets(dt);
    if (health < 40 && state == PLAYING && randf(0, 1) < 0.5f)     // a damaged plane smokes
        emitSmoke(px - dx * 1.2f, py, pz - dz * 1.2f, 0.25f);
    updateParticles(dt);

    // 6. lean into the turn (smoothly move roll toward the wanted value)
    float wantedRoll = 0;
    if (left_)  wantedRoll =  45;
    if (right_) wantedRoll = -45;
    roll += (wantedRoll - roll) * 5 * dt;

    // 7. chase camera: wanted spot = behind the plane and a bit above
    float wantX = px - dx * 8;
    float wantY = py - dy * 8 + 2.5f;
    float wantZ = pz - dz * 8;
    float camGround = getHeight(wantX, wantZ);
    if (camGround < 0) camGround = 0;
    if (wantY < camGround + 1.5f) wantY = camGround + 1.5f;   // camera stays above the hills
    if (snapCamera) {
        camX = wantX;  camY = wantY;  camZ = wantZ;
        snapCamera = false;
    } else {
        camX += (wantX - camX) * 4 * dt;     // move 4x per second of the gap
        camY += (wantY - camY) * 4 * dt;
        camZ += (wantZ - camZ) * 4 * dt;
    }

    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

void setKey(unsigned char key, bool held) {
    if (key == 'w' || key == 'W') faster = held;
    if (key == 's' || key == 'S') slower = held;
    if (key == ' ') dropKey = held;
    if (key == 'j' || key == 'J') gunLeft  = held;      // gunner: I J K L aim, F fires
    if (key == 'l' || key == 'L') gunRight = held;
    if (key == 'i' || key == 'I') gunUp    = held;
    if (key == 'k' || key == 'K') gunDown  = held;
    if (key == 'f' || key == 'F') gunFire  = held;
}
void keyboard(unsigned char key, int x, int y) {
    if (key == 27) exit(0);   // 27 = Esc
    if (key == 'r' || key == 'R') resetGame();
    if (key == '1') twoPlayer = false;     // pilot only
    if (key == '2') twoPlayer = true;      // pilot + gunner
    setKey(key, true);
}
void keyboardUp(unsigned char key, int x, int y) { setKey(key, false); }

void setArrow(int key, bool held) {
    if (key == GLUT_KEY_UP)    up     = held;
    if (key == GLUT_KEY_DOWN)  down   = held;
    if (key == GLUT_KEY_LEFT)  left_  = held;
    if (key == GLUT_KEY_RIGHT) right_ = held;
}
void special(int key, int x, int y)   { setArrow(key, true);  }
void specialUp(int key, int x, int y) { setArrow(key, false); }

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(1200, 650);
    glutCreateWindow("Flight Game - Step 8");
    init();
    resetGame();
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(special);
    glutSpecialUpFunc(specialUp);
    glutTimerFunc(16, update, 0);
    glutMainLoop();
    return 0;
}
