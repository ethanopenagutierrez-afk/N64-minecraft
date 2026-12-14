// BLOCKLAND 64 - sandbox de bloques 3D original para Nintendo 64 (libdragon)
//
// Controles:
//   Stick        : moverte (adelante/atrás/lados)
//   C o Cruz     : mirar alrededor (izq/der = girar, arriba/abajo = inclinar)
//   A            : saltar
//   B            : romper el bloque que miras
//   Z o START    : colocar el bloque seleccionado
//   L / R        : cambiar de bloque

#include <libdragon.h>
#include <GL/gl.h>
#include <GL/gl_integration.h>
#include <math.h>
#include <stdint.h>

#define WX 32
#define WY 16
#define WZ 32
#define CH 8
#define NCX (WX / CH)
#define NCZ (WZ / CH)
#define NCH (NCX * NCZ)
#define MAX_FACES 9000
#define MAX_VERTS (MAX_FACES * 6)

#define DEG 0.0174533f
#define EYE 1.55f

enum { AIR, GRASS, DIRT, STONE, WOOD, LEAVES, PLANKS, NBLOCKS };

static const uint8_t block_col[NBLOCKS][3] = {
    {0, 0, 0},       // aire
    {60, 170, 60},   // hierba
    {121, 85, 48},   // tierra
    {128, 128, 132}, // piedra
    {110, 75, 40},   // madera
    {40, 135, 45},   // hojas
    {185, 140, 80},  // tablones
};

// ---------- Mundo y malla ----------
static uint8_t world[WX][WY][WZ];
static float vpos[MAX_VERTS * 3];
static uint8_t vcol[MAX_VERTS * 4];
static int chunk_start[NCH], chunk_count[NCH];
static int nverts;

static const int8_t fv[6][4][3] = {
    {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}}, // +X
    {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}, // -X
    {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}}, // +Y
    {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, // -Y
    {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}, // +Z
    {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}}, // -Z
};
static const int ndx[6] = {1, -1, 0, 0, 0, 0};
static const int ndy[6] = {0, 0, 1, -1, 0, 0};
static const int ndz[6] = {0, 0, 0, 0, 1, -1};
static const float shade[6] = {0.80f, 0.80f, 1.00f, 0.50f, 0.65f, 0.65f};

static uint32_t seed = 12345;
static uint32_t rnd(void) {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 16;
}

static int get_block(int x, int y, int z) {
    if (x < 0 || x >= WX || z < 0 || z >= WZ || y >= WY) return AIR;
    if (y < 0) return STONE;
    return world[x][y][z];
}

static int top_y(int x, int z) {
    int y;
    for (y = WY - 1; y >= 0; y--)
        if (world[x][y][z] != AIR) return y;
    return 0;
}

static void gen_world(void) {
    int x, y, z, i, h, dx, dz, dy;
    float ph1, ph2, hf;

    seed = get_ticks() ^ 0x5eed1234u;
    ph1 = (rnd() % 628) / 100.0f;
    ph2 = (rnd() % 628) / 100.0f;

    for (x = 0; x < WX; x++) {
        for (z = 0; z < WZ; z++) {
            hf = 6.0f + 2.5f * sinf(x * 0.25f + ph1) + 2.0f * sinf(z * 0.20f + ph2) +
                 1.0f * sinf((x + z) * 0.5f);
            h = (int)hf;
            if (h < 3) h = 3;
            if (h > 11) h = 11;
            for (y = 0; y < WY; y++) {
                world[x][y][z] = (y < h - 3) ? STONE : (y < h) ? DIRT : (y == h) ? GRASS : AIR;
            }
        }
    }

    // árboles
    for (i = 0; i < 14; i++) {
        x = 2 + (int)(rnd() % (WX - 4));
        z = 2 + (int)(rnd() % (WZ - 4));
        if (abs(x - 16) + abs(z - 16) < 5) continue;
        h = top_y(x, z);
        if (world[x][h][z] != GRASS || h + 6 >= WY) continue;
        for (dy = 1; dy <= 3; dy++) world[x][h + dy][z] = WOOD;
        for (dy = 3; dy <= 4; dy++)
            for (dx = -1; dx <= 1; dx++)
                for (dz = -1; dz <= 1; dz++)
                    if (world[x + dx][h + dy][z + dz] == AIR) world[x + dx][h + dy][z + dz] = LEAVES;
    }
}

static void add_face(int x, int y, int z, int d, int blk) {
    static const int tri[6] = {0, 1, 2, 0, 2, 3};
    int k, r, g, b, var;
    float sh = shade[d];

    if (nverts + 6 > MAX_VERTS) return;
    var = ((x + y + z) & 1) ? 7 : 0;
    r = (int)(block_col[blk][0] * sh) - var;
    g = (int)(block_col[blk][1] * sh) - var;
    b = (int)(block_col[blk][2] * sh) - var;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;

    for (k = 0; k < 6; k++) {
        const int8_t *c = fv[d][tri[k]];
        vpos[nverts * 3 + 0] = (float)(x + c[0]);
        vpos[nverts * 3 + 1] = (float)(y + c[1]);
        vpos[nverts * 3 + 2] = (float)(z + c[2]);
        vcol[nverts * 4 + 0] = (uint8_t)r;
        vcol[nverts * 4 + 1] = (uint8_t)g;
        vcol[nverts * 4 + 2] = (uint8_t)b;
        vcol[nverts * 4 + 3] = 255;
        nverts++;
    }
}

static void build_mesh(void) {
    int cx, cz, c, x, y, z, d, blk;
    nverts = 0;
    for (cz = 0; cz < NCZ; cz++) {
        for (cx = 0; cx < NCX; cx++) {
            c = cz * NCX + cx;
            chunk_start[c] = nverts;
            for (x = cx * CH; x < cx * CH + CH; x++) {
                for (z = cz * CH; z < cz * CH + CH; z++) {
                    for (y = 0; y < WY; y++) {
                        blk = world[x][y][z];
                        if (blk == AIR) continue;
                        for (d = 0; d < 6; d++) {
                            if (get_block(x + ndx[d], y + ndy[d], z + ndz[d]) == AIR)
                                add_face(x, y, z, d, blk);
                        }
                    }
                }
            }
            chunk_count[c] = nverts - chunk_start[c];
        }
    }
}

// ---------- Jugador ----------
static float px = 16.5f, py = 12.0f, pz = 16.5f;
static float vy = 0.0f, yaw = 0.0f, pitch = 0.0f;
static int on_ground = 0;
static int sel = 0;

static int solid_at(float x, float y, float z) {
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    if (ix < 0 || ix >= WX || iz < 0 || iz >= WZ) return 1; // muros invisibles
    if (iy < 0) return 1;
    if (iy >= WY) return 0;
    return world[ix][iy][iz] != AIR;
}

static int collides(float x, float y, float z) {
    static const float sx[2] = {-0.3f, 0.3f};
    static const float hh[3] = {0.0f, 0.9f, 1.7f};
    int a, b, c;
    for (a = 0; a < 2; a++)
        for (b = 0; b < 2; b++)
            for (c = 0; c < 3; c++)
                if (solid_at(x + sx[a], y + hh[c], z + sx[b])) return 1;
    return 0;
}

static int raycast(int hit[3], int prev[3]) {
    float cp = cosf(pitch * DEG), sp = sinf(pitch * DEG);
    float dx = -sinf(yaw * DEG) * cp, dy = sp, dz = -cosf(yaw * DEG) * cp;
    float ex = px, ey = py + EYE, ez = pz, t;
    int lx = (int)floorf(ex), ly = (int)floorf(ey), lz = (int)floorf(ez);
    int ix, iy, iz;

    for (t = 0.0f; t < 5.0f; t += 0.04f) {
        ix = (int)floorf(ex + dx * t);
        iy = (int)floorf(ey + dy * t);
        iz = (int)floorf(ez + dz * t);
        if (ix == lx && iy == ly && iz == lz) continue;
        if (ix < 0 || ix >= WX || iz < 0 || iz >= WZ || iy < 0 || iy >= WY) return 0;
        if (world[ix][iy][iz] != AIR) {
            hit[0] = ix; hit[1] = iy; hit[2] = iz;
            prev[0] = lx; prev[1] = ly; prev[2] = lz;
            return 1;
        }
        lx = ix; ly = iy; lz = iz;
    }
    return 0;
}

static int overlaps_player(int cx, int cy, int cz) {
    return (px + 0.3f > cx && px - 0.3f < cx + 1 && py + 1.8f > cy && py < cy + 1 &&
            pz + 0.3f > cz && pz - 0.3f < cz + 1);
}

static float axis(int v) {
    float f;
    if (v > -10 && v < 10) return 0.0f;
    f = v / 70.0f;
    if (f > 1.0f) f = 1.0f;
    if (f < -1.0f) f = -1.0f;
    return f;
}

// ---------- Dibujo 2D ----------
static void quad2d(float x0, float y0, float x1, float y1) {
    glVertex2f(x0, y0);
    glVertex2f(x1, y0);
    glVertex2f(x1, y1);
    glVertex2f(x0, y1);
}

int main(void) {
    surface_t zbuffer;
    uint32_t last, now;
    int w, h, i, c;
    float dt, aspect, near_p = 0.25f, far_p = 40.0f, t;
    float fx, fz, rx, rz, fi, si, dx, dz, ny, vx, vz, dot;
    int hit[3], prev[3];

    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 3, GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    gl_init();
    joypad_init();

    w = display_get_width();
    h = display_get_height();
    zbuffer = surface_alloc(FMT_RGBA16, w, h);
    aspect = (float)w / (float)h;

    gen_world();
    build_mesh();
    py = (float)top_y(16, 16) + 1.01f;

    last = get_ticks_ms();

    while (1) {
        joypad_poll();
        joypad_inputs_t in = joypad_get_inputs(JOYPAD_PORT_1);
        joypad_buttons_t held = joypad_get_buttons_held(JOYPAD_PORT_1);
        joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);

        now = get_ticks_ms();
        dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.001f) dt = 0.001f;

        // mirar
        if (held.c_left || held.d_left) yaw += 110.0f * dt;
        if (held.c_right || held.d_right) yaw -= 110.0f * dt;
        if (held.c_up || held.d_up) pitch += 70.0f * dt;
        if (held.c_down || held.d_down) pitch -= 70.0f * dt;
        if (pitch > 85.0f) pitch = 85.0f;
        if (pitch < -85.0f) pitch = -85.0f;

        // mover
        fx = -sinf(yaw * DEG);
        fz = -cosf(yaw * DEG);
        rx = cosf(yaw * DEG);
        rz = -sinf(yaw * DEG);
        fi = axis(in.stick_y);
        si = axis(in.stick_x);
        dx = (fx * fi + rx * si) * 4.0f * dt;
        dz = (fz * fi + rz * si) * 4.0f * dt;
        if (!collides(px + dx, py, pz)) px += dx;
        if (!collides(px, py, pz + dz)) pz += dz;

        // salto y gravedad
        if (pressed.a && on_ground) vy = 7.5f;
        vy -= 22.0f * dt;
        if (vy < -30.0f) vy = -30.0f;
        ny = py + vy * dt;
        if (collides(px, ny, pz)) {
            if (vy < 0.0f) {
                py = floorf(ny) + 1.0f;
                on_ground = 1;
            }
            vy = 0.0f;
        } else {
            py = ny;
            on_ground = 0;
        }

        // bloques
        if (pressed.l) sel = (sel + NBLOCKS - 2) % (NBLOCKS - 1);
        if (pressed.r) sel = (sel + 1) % (NBLOCKS - 1);
        if (pressed.b || pressed.z || pressed.start) {
            if (raycast(hit, prev)) {
                if (pressed.b) {
                    if (hit[1] > 0) {
                        world[hit[0]][hit[1]][hit[2]] = AIR;
                        build_mesh();
                    }
                } else if (!overlaps_player(prev[0], prev[1], prev[2])) {
                    world[prev[0]][prev[1]][prev[2]] = (uint8_t)(sel + 1);
                    build_mesh();
                }
            }
        }

        // ---------- render ----------
        surface_t *disp = display_get();
        rdpq_attach(disp, &zbuffer);
        gl_context_begin();

        glClearColor(0.5f, 0.75f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glViewport(0, 0, w, h);

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        t = near_p * 0.6f;
        glFrustum(-t * aspect, t * aspect, -t, t, near_p, far_p);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glRotatef(-pitch, 1.0f, 0.0f, 0.0f);
        glRotatef(-yaw, 0.0f, 1.0f, 0.0f);
        glTranslatef(-px, -(py + EYE), -pz);

        glEnable(GL_DEPTH_TEST);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, vpos);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, vcol);
        for (c = 0; c < NCH; c++) {
            if (chunk_count[c] == 0) continue;
            vx = (float)((c % NCX) * CH + CH / 2) - px;
            vz = (float)((c / NCX) * CH + CH / 2) - pz;
            dot = vx * fx + vz * fz;
            if (dot < -6.0f) continue; // chunk a tus espaldas
            glDrawArrays(GL_TRIANGLES, chunk_start[c], chunk_count[c]);
        }
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);

        // HUD
        glDisable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, w, h, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        glBegin(GL_QUADS);
        glColor3f(1.0f, 1.0f, 1.0f); // mira
        quad2d(w / 2 - 6, h / 2 - 1, w / 2 + 6, h / 2 + 1);
        quad2d(w / 2 - 1, h / 2 - 6, w / 2 + 1, h / 2 + 6);
        for (i = 0; i < NBLOCKS - 1; i++) {
            float x0 = 100.0f + i * 24.0f, y0 = 210.0f;
            if (i == sel) {
                glColor3f(1.0f, 1.0f, 1.0f);
                quad2d(x0 - 2, y0 - 2, x0 + 22, y0 + 22);
            }
            glColor3f(block_col[i + 1][0] / 255.0f, block_col[i + 1][1] / 255.0f,
                      block_col[i + 1][2] / 255.0f);
            quad2d(x0, y0, x0 + 20, y0 + 20);
        }
        glEnd();

        gl_context_end();
        rdpq_detach_show();
    }

    return 0;
}
