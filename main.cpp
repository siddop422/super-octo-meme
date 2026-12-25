// Lighthouse Keeper: raylib 5.5, single file.
// WASD walk, mouse/arrows look, Shift run, Space jump, E splash, V view, Esc quit
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <vector>
#include <cstring>
#include <string>
#include <cmath>
#include <algorithm>
using V = Vector3;

const float TOP = 22, FLOOR = 2, OFF = 0.6f, TAU = 2 * PI;
static float Ro(float y) { return 5.6f - (y - FLOOR) * 0.06f; }
static float Ri(float y) { return Ro(y) - 0.5f; }
static float Island(float x, float z) {
    float r = sqrtf(x * x + z * z);
    return r < 13 ? FLOOR : FLOOR - (r - 13) * 0.45f;
}
static float Frac(float x, float z) {
    float f = fmodf(atan2f(x, z) - OFF + 2 * TAU, TAU);
    return f / TAU;
}

// ---------- geometry batching: material id is stored in texcoord.x ----------
struct Builder {
    std::vector<float> p, n, t; std::vector<unsigned char> c;
    void tri(V a, V b, V d, Color col, int m) {
        V nn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a)));
        for (V v : {a, b, d}) {
            p.insert(p.end(), {v.x, v.y, v.z}); n.insert(n.end(), {nn.x, nn.y, nn.z});
            t.insert(t.end(), {(float)m, 0}); c.insert(c.end(), {col.r, col.g, col.b, col.a});
        }
    }
    void quad(V a, V b, V d, V e, Color col, int m) { tri(a, b, d, col, m); tri(a, d, e, col, m); }
    void box(V o, V s, Color col, int m = 0, float yaw = 0) {
        V q[8];
        for (int i = 0; i < 8; i++) {
            V l = {(i & 1 ? .5f : -.5f) * s.x, (i & 2 ? .5f : -.5f) * s.y, (i & 4 ? .5f : -.5f) * s.z};
            q[i] = Vector3Add(o, Vector3RotateByAxisAngle(l, {0, 1, 0}, yaw));
        }
        int f[6][4] = {{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{2,6,7,3},{0,1,5,4}};
        for (auto &k : f) quad(q[k[0]], q[k[1]], q[k[2]], q[k[3]], col, m);
    }
    static V polar(float a, float r, float y) { return {sinf(a) * r, y, cosf(a) * r}; }
    // tapered wall; inward flips the normals; 'gap' leaves a doorway at angle 0
    void wall(float y0, float y1, float r0, float r1, Color col, int m, bool inward = false, float gap = 0, int seg = 64) {
        float step = (TAU - 2 * gap) / seg;
        for (int i = 0; i < seg; i++) {
            float a = gap + i * step, b = a + step;
            V A = polar(a, r0, y0), B = polar(b, r0, y0), C = polar(b, r1, y1), D = polar(a, r1, y1);
            if (inward) quad(A, D, C, B, col, m); else quad(A, B, C, D, col, m);
        }
    }
    void cyl(V o, float r, float h, Color col, int m = 0, int seg = 10) {
        for (int i = 0; i < seg; i++) {
            float a = i * TAU / seg, b = (i + 1) * TAU / seg;
            V A = Vector3Add(o, polar(a, r, 0)), B = Vector3Add(o, polar(b, r, 0)), U = {0, h, 0};
            quad(A, B, Vector3Add(B, U), Vector3Add(A, U), col, m);
            tri(Vector3Add(o, U), Vector3Add(A, U), Vector3Add(B, U), col, m);
        }
    }
    void ring(float y, float r0, float r1, float a0, float a1, Color col, int m) {
        int seg = 48; float s = (a1 - a0) / seg;
        for (int i = 0; i < seg; i++) {
            float a = a0 + i * s, b = a + s;
            quad(polar(a, r0, y), polar(a, r1, y), polar(b, r1, y), polar(b, r0, y), col, m);
        }
    }
    Mesh make() {
        Mesh m = {0};
        m.vertexCount = (int)p.size() / 3; m.triangleCount = m.vertexCount / 3;
        auto copy = [](const auto &v) {
            void *d = MemAlloc(v.size() * sizeof(v[0])); memcpy(d, v.data(), v.size() * sizeof(v[0])); return d;
        };
        m.vertices = (float *)copy(p); m.normals = (float *)copy(n);
        m.texcoords = (float *)copy(t); m.colors = (unsigned char *)copy(c);
        UploadMesh(&m, false);
        return m;
    }
};

// ---------- world ----------
static Mesh BuildWorld() {
    Builder b;
    Color white{225,220,208,255}, red{165,40,35,255}, stone{105,100,95,255}, wood{120,78,42,255},
          dark{40,40,46,255}, brass{190,145,60,255}, plaster{185,165,135,255}, glow{255,190,90,255},
          rock{75,74,78,255}, grass{60,85,48,255}, cloth{60,80,130,255};
    // island
    float rad[] = {0, 5, 9, 13, 15, 17, 19, 22, 28};
    for (int i = 0; i < 8; i++) for (int j = 0; j < 72; j++) {
        float a = j * TAU / 72, d = (j + 1) * TAU / 72, r = rad[i], s = rad[i + 1];
        float y = Island(0, r), z = Island(0, s);
        b.quad(Builder::polar(a, r, y), Builder::polar(a, s, z), Builder::polar(d, s, z), Builder::polar(d, r, y),
               i < 3 ? grass : rock, 1);
    }
    for (int i = 0; i < 160; i++) { // boulders
        float a = i * 2.39996f, r = 13.5f + (i * 7 % 50) * 0.13f, s = 0.4f + (i * 13 % 11) * 0.11f;
        if (fabsf(sinf(a)) * r < 2.5f && cosf(a) > 0) continue; // keep the jetty path clear
        b.box(Builder::polar(a, r, Island(0, r) - s * .25f), {s * 1.4f, s * .8f, s}, rock, 1, a * 3);
    }
    for (int i = 0; i < 40; i++) // jetty
        b.box({0, 1.5f, 13 + i * .36f}, {2.8f, .18f, .32f}, wood, 2);
    for (int i = 0; i < 6; i++) for (float x : {-1.35f, 1.35f})
        b.cyl({x, -2, 14 + i * 2.6f}, .13f, 4.3f, wood, 2);

    // tower: striped outside, plaster inside, doorway at the bottom
    for (int i = 0; i < 10; i++) {
        float y0 = FLOOR + i * 2.0f, y1 = y0 + 2, gap = i < 2 ? .25f : 0;
        b.wall(y0, y1, Ro(y0), Ro(y1), (i / 2) % 2 ? red : white, 3, false, gap);
        b.wall(y0, y1, Ri(y0), Ri(y1), plaster, 3, true, gap);
    }
    for (float s : {-1.f, 1.f}) { // door jambs
        float a = s * .26f;
        b.box(Builder::polar(a, 5.3f, 4), {.25f, 4, .85f}, stone, 1, a);
    }
    b.box({0, 6.1f, 5.15f}, {3, .35f, .9f}, stone, 1);
    b.ring(FLOOR + .02f, 0, Ri(FLOOR), 0, TAU, stone, 4);

    // spiral staircase: 4 turns, 5m each
    b.cyl({0, FLOOR, 0}, .45f, TOP - FLOOR + 1.6f, dark);
    for (int i = 0; i < 112; i++) {
        float a = OFF + i * TAU / 28, d = a + TAU / 28, y = FLOOR + (i + 1) * 5.0f / 28, R = Ri(y) - .03f;
        b.quad(Builder::polar(a, 2.2f, y), Builder::polar(a, R, y), Builder::polar(d, R, y), Builder::polar(d, 2.2f, y), wood, 2);
        b.quad(Builder::polar(a, 2.2f, y - .2f), Builder::polar(a, R, y - .2f), Builder::polar(a, R, y), Builder::polar(a, 2.2f, y), dark, 0);
        b.quad(Builder::polar(a, 2.2f, y - .2f), Builder::polar(d, 2.2f, y - .2f), Builder::polar(d, R, y - .2f), Builder::polar(a, R, y - .2f), dark, 0);
        if (i % 2 == 0) b.cyl(Builder::polar(a, 2.25f, y), .035f, 1, brass, 0, 6);
        V h0 = Builder::polar(a, 2.25f, y + 1), h1 = Builder::polar(d, 2.25f, y + 1.18f);
        b.quad(h0, h1, Vector3Add(h1, {0, .08f, 0}), Vector3Add(h0, {0, .08f, 0}), brass, 0);
    }
    // windows and wall lamps up the tower
    for (int i = 0; i < 6; i++) {
        float a = 1.3f + i * 2.1f, y = 5.5f + i * 2.8f;
        b.box(Builder::polar(a, Ro(y) + .02f, y), {1, 1.5f, .12f}, stone, 1, a);
        b.box(Builder::polar(a, Ro(y) + .06f, y), {.7f, 1.2f, .12f}, glow, 7, a);
        b.box(Builder::polar(a, Ri(y) - .03f, y), {.7f, 1.2f, .08f}, {70,100,150,255}, 7, a);
        b.box(Builder::polar(a + 1, Ri(y) - .15f, y), {.2f, .3f, .2f}, glow, 7, a);
    }
    // keeper's room: table, chair, bed, stove, shelves, barrels, rug
    b.ring(FLOOR + .04f, 0.5f, 1.8f, 0, TAU, red, 0);
    b.box({1.2f, 2.9f, -.8f}, {1.3f, .1f, .9f}, wood, 2);
    for (float x : {.65f, 1.75f}) for (float z : {-1.15f, -.45f}) b.box({x, 2.45f, z}, {.1f, .9f, .1f}, wood, 2);
    b.box({1.2f, 3.0f, -.8f}, {.5f, .04f, .35f}, white, 0, .4f);   // log book
    b.cyl({1.65f, 2.95f, -1}, .09f, .22f, brass);
    b.cyl({.7f, 2.95f, -.6f}, .08f, .25f, glow, 7);                // candle
    b.box({1.2f, 2.5f, .15f}, {.55f, .1f, .55f}, wood, 2);
    b.box({1.2f, 2.95f, .42f}, {.55f, .8f, .08f}, wood, 2);
    b.box({1.2f, 2.22f, .15f}, {.45f, .45f, .45f}, dark);
    b.box({-3.4f, 2.4f, -1.6f}, {1.3f, .55f, 2.6f}, wood, 2, .44f);
    b.box({-3.4f, 2.75f, -1.6f}, {1.2f, .2f, 2.5f}, cloth, 0, .44f);
    b.box({-3.85f, 2.92f, -2.55f}, {.8f, .18f, .5f}, white, 0, .44f);
    b.cyl({-.6f, 2, -3.9f}, .55f, 1.1f, dark); b.cyl({-.6f, 3.1f, -3.9f}, .14f, 1.6f, dark);
    b.box({-.6f, 2.5f, -3.34f}, {.45f, .35f, .08f}, {255,110,30,255}, 7);
    for (int i = 0; i < 3; i++) {
        float y = 3.2f + i * .55f;
        b.box(Builder::polar(2.0f, 4.6f, y), {1.8f, .07f, .4f}, wood, 2, 2.0f);
        for (int k = 0; k < 11; k++)
            b.box(Vector3Add(Builder::polar(2.0f, 4.55f, y + .22f), Builder::polar(2.0f + PI / 2, (k - 5) * .14f, 0)),
                  {.11f, .3f + (k % 3) * .05f, .28f}, k % 3 ? (k % 2 ? cloth : red) : brass, 0, 2.0f);
    }
    for (int i = 0; i < 4; i++) {
        V o = Builder::polar(3.5f + i * .26f, 4.2f, 2);
        b.cyl(o, .38f, .95f, wood, 2); b.cyl(Vector3Add(o, {0, .2f, 0}), .4f, .08f, dark); b.cyl(Vector3Add(o, {0, .7f, 0}), .4f, .08f, dark);
    }
    // top: floor with stairwell, gallery, lamp room, lens, roof
    float R = Ri(TOP);
    b.ring(TOP, 0, 2.2f, 0, TAU, wood, 2);
    b.ring(TOP, 2.2f, R, OFF, OFF + .6f * TAU, wood, 2);
    b.ring(TOP, R, Ro(TOP) + 1.8f, 0, TAU, stone, 4);
    b.wall(TOP - .4f, TOP, Ro(TOP) + 1.3f, Ro(TOP) + 1.8f, dark, 0);
    float rail = Ro(TOP) + 1.7f;
    for (int i = 0; i < 40; i++) b.cyl(Builder::polar(i * TAU / 40, rail, TOP), .05f, 1.1f, dark, 0, 6);
    b.wall(TOP + 1.05f, TOP + 1.15f, rail, rail, dark, 0);
    for (int i = 0; i < 12; i++) b.cyl(Builder::polar((i + .5f) * TAU / 12, R + .2f, TOP), .09f, 4, dark, 0, 6);
    b.wall(TOP, TOP + .5f, R + .2f, R + .2f, red, 0, false, .3f);
    b.wall(TOP + 3.8f, TOP + 4.1f, R + .4f, R + .4f, dark, 0);
    b.wall(TOP + 4, TOP + 6.5f, Ro(TOP) + .5f, .2f, red, 0);
    b.cyl({0, TOP + 6.4f, 0}, .12f, 1.5f, brass);
    b.cyl({0, TOP + 1.6f, 0}, .7f, .25f, brass, 0, 20);
    for (int i = 0; i < 6; i++) b.cyl({0, TOP + 1.9f + i * .2f, 0}, .45f + .12f * sinf(i * .6f), .12f, {255,235,170,255}, 7, 20);
    return b.make();
}

// ---------- shaders ----------
static const char *COMMON = R"(#version 330
uniform float uTime, uBeam; uniform vec3 uCam, uLantern;
const vec3 MOON = normalize(vec3(-.55,.5,-.65));
float hash(vec3 p){ return fract(sin(dot(p,vec3(12.99,78.23,37.72)))*43758.55); }
float noise(vec3 p){ vec3 i=floor(p), f=fract(p); f=f*f*(3.-2.*f);
 return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
            mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+1.),f.x),f.y),f.z); }
vec3 sky(vec3 d){ float h=max(d.y,0.);
 vec3 c=mix(vec3(.13,.17,.27),vec3(.01,.02,.06),pow(h,.5));
 float m=max(dot(d,MOON),0.);
 c+=vec3(.9,.92,1.)*smoothstep(.9993,.9996,m)+vec3(.25,.3,.45)*pow(m,60.);
 c+=step(.9975,hash(floor(d*260.)))*h;
 c=mix(c,vec3(.2,.23,.32),smoothstep(.45,.8,noise(d*vec3(3,9,3)+uTime*.02))*.4*(1.-h));
 return c; }
vec3 finish(vec3 c, vec3 w){
 float f=1.-exp(-length(w-uCam)*.0055);
 c=mix(c,vec3(.11,.14,.22),f);
 c=c*(2.51*c+.03)/(c*(2.43*c+.59)+.14);
 return pow(c,vec3(1./2.2)); }
)";

static const char *VS = R"(#version 330
in vec3 vertexPosition, vertexNormal; in vec2 vertexTexCoord; in vec4 vertexColor;
uniform mat4 mvp, matModel; out vec3 w, n; out vec4 col; flat out int m;
void main(){ w=(matModel*vec4(vertexPosition,1)).xyz; n=normalize(mat3(matModel)*vertexNormal);
 col=vertexColor; m=int(vertexTexCoord.x+.5); gl_Position=mvp*vec4(vertexPosition,1); }
)";

static const char *FS = R"(
in vec3 w, n; in vec4 col; flat in int m; out vec4 o;
vec3 lamp(vec3 p, vec3 c, float k, vec3 N){ vec3 L=p-w; float d=length(L);
 return c*k*max(dot(N,L/d)*.8+.2,0.)/(1.+d*d*.18); }
void main(){
 if(m==8){ o=vec4(pow(sky(normalize(w-uCam)),vec3(1./2.2)),1); return; }
 vec3 base=pow(col.rgb/255.*255.,vec3(2.2)), N=normalize(n);
 if(!gl_FrontFacing && m!=7) N=-N;
 if(m==9){ o=vec4(1.,.9,.6, .11*col.a*(1.-smoothstep(5.,90.,length(w.xz)))); return; }
 if(m==7){ o=vec4(finish(base*2.2,w),1); return; }
 float tex=noise(w*3.)*.5+noise(w*14.)*.25+.62;
 if(m==2) tex=.75+.35*noise(w*vec3(2,30,2))+.1*noise(w*20.);
 if(m==3 || m==4){ float a=atan(w.x,w.z)*5.3, row=floor(w.y*2.5);
   vec2 g = m==4 ? fract(w.xz*1.4) : fract(vec2(a*1.8+mod(row,2.)*.5, w.y*2.5));
   tex*=mix(.65,1., step(.04,g.x)*step(.08,g.y)); }
 base*=tex;
 float r=length(w.xz);
 bool inside = r < 5.6-(w.y-2.)*.06-.4 && w.y>1.9 && w.y<21.9;
 vec3 light = inside ? vec3(.07,.055,.045) : vec3(.05,.07,.12)*(.6+.4*N.y);
 if(!inside){ // analytic moon shadow cast by the tower
   vec2 d=normalize(MOON.xz); float t=max(dot(-w.xz,d),0.);
   float hy=w.y+t*MOON.y/length(MOON.xz);
   float s=(t>0. && hy<28.) ? smoothstep(4.6,5.8,length(w.xz+d*t)) : 1.;
   if(r<6. && dot(N.xz,d)>0.) s=1.;
   light+=vec3(.28,.34,.52)*max(dot(N,MOON),0.)*s; }
 else for(int i=0;i<4;i++){ float y=4.8+float(i)*5.;
   light+=lamp(vec3(sin(float(i)*2.2)*3.,y,cos(float(i)*2.2)*3.),vec3(1,.55,.22),1.6,N); }
 float fl=.9+.1*noise(vec3(uTime*9.));
 light+=lamp(uLantern,vec3(1,.6,.25),5.*fl,N);
 light+=lamp(vec3(0,24.6,0),vec3(1,.85,.55),9.,N)*step(19.,w.y);
 vec2 bd=vec2(sin(uBeam),cos(uBeam));
 if(!inside && r>7.) light+=vec3(1,.9,.65)*pow(abs(dot(w.xz/r,bd)),90.)*.35;
 float spec=pow(max(dot(N,normalize(MOON+normalize(uCam-w))),0.),40.)*(m==1?.25:.05);
 o=vec4(finish(base*light+(inside?0.:spec),w),1); }
)";

static const char *WAVE = R"(
uniform sampler2D texture0;
float ripple(vec2 p){ vec2 uv=p/80.+.5;
 if(uv.x<0.||uv.x>1.||uv.y<0.||uv.y>1.) return 0.; return texture(texture0,uv).r; }
float swell(vec2 p){ float h=0., a=.22, k=.22; vec2 d=vec2(1,.3);
 for(int i=0;i<6;i++){ float s=sin(dot(normalize(d),p)*k+uTime*sqrt(9.8*k))*.5+.5;
   h+=a*(pow(s,1.7)*2.-.8); a*=.68; k*=1.55; d=mat2(.36,.93,-.93,.36)*d; }
 return h*(.25+.75*smoothstep(16.,30.,length(p))); }
float H(vec2 p){ return swell(p)+ripple(p); }
)";

static const char *WVS = R"(
in vec3 vertexPosition; uniform mat4 mvp; out vec3 w;
void main(){ w=vertexPosition; w.y=H(w.xz); gl_Position=mvp*vec4(w,1); }
)";

static const char *WFS = R"(
in vec3 w; out vec4 o;
void main(){ vec2 p=w.xz; float e=.25, h=H(p);
 vec3 N=vec3(h-H(p+vec2(e,0)), e, h-H(p+vec2(0,e)));
 float fade=1./(1.+length(w-uCam)*.04);
 N.xz+=(vec2(noise(vec3(p*2.2,uTime)),noise(vec3(p.yx*2.2,uTime+7.)))-.5)*.09*fade;
 N=normalize(N); vec3 V=normalize(uCam-w), R=reflect(-V,N); R.y=abs(R.y);
 float F=.02+.98*pow(1.-max(dot(N,V),0.),5.);
 vec3 c=mix(vec3(.004,.022,.035),sky(R),F);
 c+=vec3(.7,.75,1.)*pow(max(dot(R,MOON),0.),300.)*2.;
 vec3 L=uLantern-w; float d=length(L); L/=d;
 c+=vec3(1,.55,.2)*(pow(max(dot(R,L),0.),80.)*3.+.03)/(1.+d*d*.05);
 float r=length(p);
 float foam=smoothstep(3.,0.,abs(r-17.5-sin(uTime*1.3+atan(p.x,p.y)*9.)*.5))*noise(vec3(p*3.,uTime));
 foam+=smoothstep(.04,.14,ripple(p))*.5;
 c=mix(c,vec3(.35,.4,.48),clamp(foam,0.,1.));
 o=vec4(finish(c,w),1); }
)";

// ---------- interactive ripple simulation (2D wave equation) ----------
const int N = 160;
static float h0[N * N], h1[N * N];
static void Disturb(float x, float z, float amt) {
    int i = (int)((x + 40) * 2), j = (int)((z + 40) * 2);
    if (i < 2 || j < 2 || i > N - 3 || j > N - 3) return;
    for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++)
        h0[(j + dj) * N + i + di] += amt * (di || dj ? .5f : 1);
}
static void StepWater() {
    for (int j = 1; j < N - 1; j++) for (int i = 1; i < N - 1; i++) {
        int k = j * N + i;
        if (Island(i * .5f - 40, j * .5f - 40) > .3f) { h1[k] = 0; continue; } // waves reflect off land
        h1[k] = ((h0[k - 1] + h0[k + 1] + h0[k - N] + h0[k + N]) * .5f - h1[k]) * .985f;
    }
    std::swap_ranges(h0, h0 + N * N, h1);
}

// ---------- walking ----------
static float Ground(float x, float z, float y) {
    float r = sqrtf(x * x + z * z), g = Island(x, z);
    if (fabsf(x) < 1.4f && z > 12.8f && z < 27) g = std::max(g, 1.6f);
    if (r < Ri(y)) {
        g = FLOOR;
        if (r >= 2.2f) {
            float f = Frac(x, z);
            for (int k = 0; k < 4; k++) {
                float s = FLOOR + (k + f) * 5;
                if (s <= y + .6f) g = std::max(g, s);
            }
        }
        if (y > TOP - .5f && (r < 2.2f || Frac(x, z) < .6f)) g = TOP;
    } else if (y > TOP - .5f && r < Ro(TOP) + 1.8f) g = TOP;
    return g;
}
static bool CanStand(V from, float x, float z) {
    float r = sqrtf(x * x + z * z), y = from.y, door = fabsf(atan2f(x, z));
    if (r < .75f && y < TOP + 2) return false;
    bool doorway = door < .2f && (y < 3 || y > TOP - .5f);
    if (y < TOP + 3 && r > Ri(y) - .3f && r < Ro(y) + .35f && !doorway) return false;
    float g = Ground(x, z, y);
    if (y > TOP - .5f && r > Ro(TOP) + 1.5f) return false;       // gallery rail
    if (y > 2.5f && r < 6 && g < y - .8f) return false;          // stair rails
    return g < y + .6f && g > -1.3f;
}

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Lighthouse Keeper");
    DisableCursor();

    std::string c = COMMON;
    Shader lit = LoadShaderFromMemory(VS, (c + FS).c_str());
    Shader sea = LoadShaderFromMemory((c + WAVE + WVS).c_str(), (c + WAVE + WFS).c_str());
    lit.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(lit, "matModel");

    Material mat = LoadMaterialDefault(); mat.shader = lit;
    Material wm = LoadMaterialDefault(); wm.shader = sea;
    Image img = {h0, N, N, 1, PIXELFORMAT_UNCOMPRESSED_R32};
    Texture2D rip = LoadTextureFromImage(img);
    SetTextureFilter(rip, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(rip, TEXTURE_WRAP_CLAMP);
    wm.maps[MATERIAL_MAP_DIFFUSE].texture = rip;

    Mesh world = BuildWorld();

    // water grid: dense near the island, sparse toward the horizon
    Builder wb; const int G = 240;
    auto g = [=](int i) { float t = i * 2.f / G - 1; return t * (45 + 455 * t * t * t * t); };
    for (int j = 0; j < G; j++) for (int i = 0; i < G; i++)
        wb.quad({g(i), 0, g(j)}, {g(i), 0, g(j + 1)}, {g(i + 1), 0, g(j + 1)}, {g(i + 1), 0, g(j)}, WHITE, 0);
    Mesh water = wb.make();

    Builder sb;
    for (int i = 0; i < 6; i++) {
        float a = i * PI / 6 - PI / 2, d = a + PI / 6;
        sb.wall(600 * sinf(a), 600 * sinf(d), 600 * cosf(a), 600 * cosf(d), WHITE, 8, true, 0, 32);
    }
    Mesh dome = sb.make();

    Builder beam; // two opposite light cones
    for (float s : {-1.f, 1.f}) for (int i = 0; i < 16; i++) {
        float a = i * TAU / 16, d = (i + 1) * TAU / 16;
        beam.tri({0, 0, 0}, {cosf(a) * 7, sinf(a) * 7, s * 90}, {cosf(d) * 7, sinf(d) * 7, s * 90}, WHITE, 9);
    }
    Mesh beamMesh = beam.make();

    // robot parts
    Color steel{150,160,175,255}, joint{55,58,65,255}, eye{80,220,255,255}, flame{255,170,60,255}, orange{200,110,40,255};
    Builder bb, lb, ab, nb;
    bb.box({0, 1.15f, 0}, {.62f, .66f, .42f}, steel, 1); bb.box({0, 1.2f, .22f}, {.36f, .3f, .04f}, orange);
    bb.box({0, 1.2f, .25f}, {.1f, .1f, .03f}, eye, 7);   bb.box({0, .78f, 0}, {.46f, .14f, .34f}, joint);
    bb.box({0, 1.15f, -.28f}, {.4f, .45f, .16f}, joint); bb.cyl({0, 1.47f, 0}, .1f, .1f, joint);
    bb.box({0, 1.75f, 0}, {.5f, .36f, .42f}, steel, 1);  bb.box({0, 1.76f, .22f}, {.4f, .18f, .03f}, joint);
    for (float x : {-.1f, .1f}) bb.box({x, 1.76f, .24f}, {.09f, .07f, .02f}, eye, 7);
    bb.cyl({.15f, 1.93f, 0}, .015f, .22f, joint);        bb.box({.15f, 2.17f, 0}, {.06f, .06f, .06f}, flame, 7);
    lb.box({0, -.2f, 0}, {.18f, .36f, .2f}, steel, 1);   lb.box({0, -.42f, 0}, {.14f, .12f, .14f}, joint);
    lb.box({0, -.58f, 0}, {.16f, .26f, .18f}, steel, 1); lb.box({0, -.74f, .07f}, {.24f, .1f, .36f}, joint);
    ab.box({0, -.18f, 0}, {.15f, .36f, .16f}, steel, 1); ab.box({0, -.44f, 0}, {.12f, .24f, .12f}, joint);
    ab.box({0, -.6f, 0}, {.14f, .12f, .14f}, steel, 1);
    nb.box({0, -.06f, 0}, {.03f, .16f, .03f}, joint);    nb.box({0, -.15f, 0}, {.22f, .05f, .22f}, joint);
    nb.box({0, -.29f, 0}, {.12f, .2f, .12f}, flame, 7);  nb.box({0, -.43f, 0}, {.22f, .05f, .22f}, joint);
    for (float x : {-.09f, .09f}) for (float z : {-.09f, .09f}) nb.box({x, -.29f, z}, {.02f, .26f, .02f}, joint);
    Mesh body = bb.make(), leg = lb.make(), arm = ab.make(), lantern = nb.make();

    V pos = {0, FLOOR, 11};
    float yaw = PI, camYaw = PI, pitch = .2f, vy = 0, walk = 0, acc = 0, t = 0;
    bool first = false;

    while (!WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), .033f); t += dt;
        Vector2 md = GetMouseDelta();
        camYaw -= md.x * .003f + (IsKeyDown(KEY_RIGHT) - IsKeyDown(KEY_LEFT)) * dt * 2;
        pitch = Clamp(pitch + md.y * .003f + (IsKeyDown(KEY_DOWN) - IsKeyDown(KEY_UP)) * dt * 1.5f, -1.1f, 1.2f);
        if (IsKeyPressed(KEY_V)) first = !first;

        V f = {sinf(camYaw), 0, cosf(camYaw)}, rt = {-f.z, 0, f.x};
        V mv = Vector3Add(Vector3Scale(f, (float)(IsKeyDown(KEY_W) - IsKeyDown(KEY_S))),
                          Vector3Scale(rt, (float)(IsKeyDown(KEY_D) - IsKeyDown(KEY_A))));
        bool moving = Vector3Length(mv) > .1f;
        float speed = IsKeyDown(KEY_LEFT_SHIFT) ? 6.f : 3.2f;
        if (moving) {
            mv = Vector3Scale(Vector3Normalize(mv), speed * dt);
            if (CanStand(pos, pos.x + mv.x, pos.z)) pos.x += mv.x;
            if (CanStand(pos, pos.x, pos.z + mv.z)) pos.z += mv.z;
            float d = atan2f(mv.x, mv.z) - yaw;
            yaw += atan2f(sinf(d), cosf(d)) * std::min(1.f, dt * 12);
            walk += dt * speed * 2.6f;
        }
        float gy = Ground(pos.x, pos.z, pos.y);
        bool grounded = pos.y <= gy + .05f;
        if (grounded && IsKeyPressed(KEY_SPACE)) { vy = 4; grounded = false; }
        if (!grounded || vy > 0) { vy -= 12 * dt; pos.y += vy * dt; }
        if (pos.y <= gy || (grounded && vy <= 0)) { pos.y = gy; vy = 0; }

        // water interaction
        if (moving && pos.y < .2f) Disturb(pos.x, pos.z, -.07f);
        if (IsKeyPressed(KEY_E)) Disturb(pos.x + f.x * 9, pos.z + f.z * 9, -.8f);
        for (acc += dt; acc > 1 / 60.f; acc -= 1 / 60.f) {
            float a = GetRandomValue(0, 6283) * .001f, r = GetRandomValue(180, 390) * .1f;
            Disturb(sinf(a) * r, cosf(a) * r, -.06f);
            StepWater();
        }
        UpdateTexture(rip, h0);

        // camera with wall-aware boom
        V head = {pos.x, pos.y + 1.75f, pos.z};
        V look = {f.x * cosf(pitch), -sinf(pitch), f.z * cosf(pitch)};
        V eyePos = head;
        if (first) eyePos = Vector3Add(head, Vector3Scale(f, .27f));
        else for (float d = .2f; d <= 5; d += .2f) {
            V q = Vector3Subtract(head, Vector3Scale(look, d));
            float qr = sqrtf(q.x * q.x + q.z * q.z), hr = sqrtf(head.x * head.x + head.z * head.z);
            bool in = hr < Ri(pos.y) && pos.y < TOP - .5f;
            if ((in && qr > Ri(q.y) - .2f) || (!in && q.y < 26 && qr < Ro(q.y) + .25f && hr > Ro(pos.y))) break;
            if (q.y < std::max(Island(q.x, q.z), 0.f) + .4f) break;
            eyePos = q;
        }
        Camera3D cam = {eyePos, Vector3Add(eyePos, look), {0, 1, 0}, 70, CAMERA_PERSPECTIVE};

        // robot transforms
        Matrix root = MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(pos.x, pos.y, pos.z));
        auto part = [&](float x, float y, float rx) {
            return MatrixMultiply(MatrixMultiply(MatrixRotateX(rx), MatrixTranslate(x, y, 0)), root);
        };
        float sw = moving ? sinf(walk) * .6f : 0;
        Matrix hand = part(-.41f, 1.42f, -1.15f);
        V grip = Vector3Transform({0, -.64f, 0}, hand);
        V lp = {grip.x, grip.y - .29f, grip.z};
        float beamA = t * .5f;

        for (Shader s : {lit, sea}) {
            SetShaderValue(s, GetShaderLocation(s, "uTime"), &t, SHADER_UNIFORM_FLOAT);
            SetShaderValue(s, GetShaderLocation(s, "uBeam"), &beamA, SHADER_UNIFORM_FLOAT);
            SetShaderValue(s, GetShaderLocation(s, "uCam"), &eyePos, SHADER_UNIFORM_VEC3);
            SetShaderValue(s, GetShaderLocation(s, "uLantern"), &lp, SHADER_UNIFORM_VEC3);
        }

        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(cam);
        rlDisableBackfaceCulling();
        rlDisableDepthMask();
        DrawMesh(dome, mat, MatrixTranslate(eyePos.x, eyePos.y, eyePos.z));
        rlEnableDepthMask();
        DrawMesh(world, mat, MatrixIdentity());
        DrawMesh(water, wm, MatrixIdentity());
        if (!first) {
            DrawMesh(body, mat, root);
            DrawMesh(leg, mat, part(-.18f, .78f, sw));
            DrawMesh(leg, mat, part(.18f, .78f, -sw));
            DrawMesh(arm, mat, part(.41f, 1.42f, -sw * .8f));
        }
        DrawMesh(arm, mat, hand);
        DrawMesh(lantern, mat, MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(grip.x, grip.y, grip.z)));
        BeginBlendMode(BLEND_ADDITIVE);
        rlDisableDepthMask();
        DrawMesh(beamMesh, mat, MatrixMultiply(MatrixRotateY(beamA), MatrixTranslate(0, TOP + 2.4f, 0)));
        EndBlendMode();
        rlEnableDepthMask();
        EndMode3D();
        DrawText("WASD move | Mouse look | Shift run | Space jump | E splash | V view", 14, 14, 18, Fade(RAYWHITE, .7f));
        DrawFPS(14, 40);
        EndDrawing();
    }
    CloseWindow();
}
