// FLIGHT GAME - STEP 6: rings, score, crash and restart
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
int   winW = 1000, winH = 650;  // window size (we need it to draw the score)

const int NUM_RINGS = 12;
struct Ring {
    float x, y, z;              // where the centre of the ring is
    float angle;                // which way the ring faces (degrees around Y)
    bool  taken;                // already collected?
    float prevD;                // which side of the ring were we on last frame?
};
Ring rings[NUM_RINGS];

bool up, down, left_, right_, faster, slower;   // is this key held right now?
int lastTime = 0;               // time of the previous update, in ms

void buildWorld();    // defined further down; init() needs to know it exists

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
    pitch = 0;  roll = 0;  speed = 8;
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
void drawHUD() {
    // switch to 2D: (0,0) = bottom-left corner, 1 unit = 1 pixel
    glMatrixMode(GL_PROJECTION);  glPushMatrix();  glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);   glPushMatrix();  glLoadIdentity();
    glDisable(GL_DEPTH_TEST);                     // the text must be on top of everything

    float ground = getHeight(px, pz);
    if (ground < 0) ground = 0;

    char buf[100];
    glColor3f(1, 1, 1);
    sprintf(buf, "Rings: %d / %d", score, NUM_RINGS);   drawText(20, winH - 30, buf);
    sprintf(buf, "Time: %.1f s", playTime);             drawText(20, winH - 55, buf);
    sprintf(buf, "Speed: %.0f", speed);                 drawText(20, winH - 80, buf);
    sprintf(buf, "Height: %.0f", py - ground);          drawText(20, winH - 105, buf);

    if (state == CRASHED) {
        glColor3f(1.0f, 0.2f, 0.2f);
        drawText(winW / 2 - 140, winH / 2 + 20, "CRASHED!  Press R to restart");
    }
    if (state == WON) {
        glColor3f(1.0f, 0.9f, 0.1f);
        sprintf(buf, "ALL RINGS!  Time %.1f s.  Press R to play again", playTime);
        drawText(winW / 2 - 200, winH / 2 + 20, buf);
    }

    // back to 3D
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);  glPopMatrix();
    glMatrixMode(GL_MODELVIEW);   glPopMatrix();
}

// Which way is the nose pointing? Fills dx, dy, dz (a vector of length 1)
void getForward(float &dx, float &dy, float &dz) {
    float y = yaw   * 3.14159f / 180;        // sin and cos need radians
    float p = pitch * 3.14159f / 180;
    dx = -sin(y) * cos(p);
    dy =  sin(p);
    dz = -cos(y) * cos(p);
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

// Draws one frame
void display() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glLoadIdentity();

    // chase camera: sits behind the plane, looks a little ahead of it
    float fx, fy, fz;
    getForward(fx, fy, fz);
    gluLookAt(camX, camY, camZ,                          // eye
              px + fx * 6, py + fy * 6, pz + fz * 6,     // target
              0, 1, 0);                                  // up

    // the whole world: one call replays everything recorded in buildWorld()
    glCallList(worldList);
    drawRings();

    // the plane
    glPushMatrix();
        glTranslatef(px, py, pz);       // 4th: move it to its position
        glRotatef(yaw,   0, 1, 0);      // 3rd: turn it left or right
        glRotatef(pitch, 1, 0, 0);      // 2nd: tilt the nose up or down
        glRotatef(roll,  0, 0, 1);      // 1st: lean the wings
        drawPlane();
    glPopMatrix();

    drawHUD();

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
    if (speed > 25) speed = 25;
    if (speed <  3) speed =  3;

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
    if (py < ground + 1.0f) {
        if (state == PLAYING) {
            state = CRASHED;                 // we touched the ground: game over
            py = ground + 1.0f;
        } else {
            py = ground + 1.5f;              // after winning, just glide over the hills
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

    // 6. lean into the turn (smoothly move roll toward the wanted value)
    float wantedRoll = 0;
    if (left_)  wantedRoll =  45;
    if (right_) wantedRoll = -45;
    roll += (wantedRoll - roll) * 5 * dt;

    // 7. chase camera: wanted spot = behind the plane and a bit above
    float wantX = px - dx * 14;
    float wantY = py - dy * 14 + 4;
    float wantZ = pz - dz * 14;
    float camGround = getHeight(wantX, wantZ);
    if (camGround < 0) camGround = 0;
    if (wantY < camGround + 2) wantY = camGround + 2;   // camera stays above the hills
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
}
void keyboard(unsigned char key, int x, int y) {
    if (key == 27) exit(0);   // 27 = Esc
    if (key == 'r' || key == 'R') resetGame();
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
    glutInitWindowSize(1000, 650);
    glutCreateWindow("Flight Game - Step 6");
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
