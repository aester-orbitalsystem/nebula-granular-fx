#pragma once

// GLSL 1.50 for OpenGL 3.2 Core. Generated from the web prototype, matter.js, so both stay identical.
namespace nebula::visual::shaders
{

inline constexpr const char* vertex = R"glsl(#version 150
out vec2 uv;
void main()
{
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    uv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)glsl";

// In front of every fragment shader. World units: the view is 1 high and A wide, centred on 0.
inline constexpr const char* common = R"glsl(#version 150
in vec2 uv;
uniform float A, dt, T;
vec2 world(vec2 u) { return (u - 0.5) * vec2(A, 1.0); }
vec2 tex(vec2 w) { return w / vec2(A, 1.0) + 0.5; }
)glsl";

// Moves any field along the flow.
inline constexpr const char* advect = R"glsl(
uniform sampler2D F,V;
uniform vec4 keep;
out vec4 o;
void main()
{
    vec2 v=texture(V,uv).xy;
    o=texture(F,uv-v*dt/vec2(A,1.))*keep;
}
)glsl";

// The same move for matter, which thins out exactly where the volume grows.
inline constexpr const char* carry = R"glsl(
uniform sampler2D F,V;
uniform sampler3D N;
uniform vec4 keep,B[6];
uniform float breathe;
out vec4 o;
float push(vec2 w,float low)
{
    float s=breathe*min(1.,low);
    for(int i=0;i<6;i++)
    {
        vec2 e=w-B[i].xy;
        s+=B[i].w*exp(-dot(e,e)/(B[i].z*B[i].z))*clamp(texture(N,vec3(e*2.3+B[i].xy,T*.05)).r*3.4-1.,.0,1.7);
    }
    return s;
}
void main()
{
    vec2 v=texture(V,uv).xy;
    vec4 m=texture(F,uv-v*dt/vec2(A,1.));
    o=m*keep*exp(-max(0.,push(world(uv),m.r))*dt);
}
)glsl";

// Where the matter came from, so fine detail stretches with the flow instead of sliding over it.
inline constexpr const char* origin = R"glsl(
uniform sampler2D F,V;
uniform float relax;
out vec4 o;
void main()
{
    vec2 v=texture(V,uv).xy;
    o=vec4((texture(F,uv-v*dt/vec2(A,1.)).xy+v*dt)*relax,0,1);
}
)glsl";

// Matter dropped by grains and by the dry sound. S = place and size, C = low, mid, high, heat, D = direction, stretch, push.
inline constexpr const char* emit = R"glsl(
uniform sampler2D F;
uniform vec4 S[48],C[48],D[48];
uniform int n;
out vec4 o;
void main()
{
    vec2 w=world(uv);
    vec4 a=vec4(0);
    for(int i=0;i<48;i++)
    {
        if(i>=n)break;
        vec2 d=w-S[i].xy;
        vec2 t=D[i].xy;
        float l=dot(d,t),c=dot(d,vec2(-t.y,t.x));
        float s=D[i].z;
        float q=(l*l/(s*s)+c*c*s*s)/(S[i].z*S[i].z);
        if(q<7.)a+=C[i]*exp(-q);
    }
    vec4 m=texture(F,uv);
    o=min(m+a*(1.-clamp(m*.42,0.,1.)),vec4(6.));
}
)glsl";

// Pushes from new matter, slow drift, the vortex, drag, and a soft return to the frame.
inline constexpr const char* force = R"glsl(
uniform sampler2D V,M;
uniform sampler3D N;
uniform vec4 S[48],D[48],K;
uniform int n;
uniform vec4 W;
uniform vec2 eye;
out vec4 o;
uniform vec2 at;
float psi(vec2 p,float k,float z)
{
    return texture(N,vec3(p*k+at*k,z)).a;
}
void main()
{
    vec2 w=world(uv);
    vec2 v=texture(V,uv).xy;
    for(int i=0;i<48;i++)
    {
        if(i>=n)break;
        vec2 d=w-S[i].xy;
        float r=S[i].z*1.6;
        float q=dot(d,d)/(r*r);
        if(q<6.)v+=D[i].xy*D[i].w*exp(-q);
    }
    vec4 m=texture(M,uv);
    float mass=min(1.,dot(m.rgb,vec3(.5)));
    float e=.02;
    vec2 a=vec2(psi(w+vec2(0,e),.42,T*.013)-psi(w-vec2(0,e),.42,T*.013),-psi(w+vec2(e,0),.42,T*.013)+psi(w-vec2(e,0),.42,T*.013))*.42;
    a+=vec2(psi(w+vec2(0,e),1.1,T*.03+.5)-psi(w-vec2(0,e),1.1,T*.03+.5),-psi(w+vec2(e,0),1.1,T*.03+.5)+psi(w-vec2(e,0),1.1,T*.03+.5))*K.y*.13;
    v+=a*dt*K.x*(.35+mass)*1.7;
    vec2 c=w-eye;
    float r=length(c*vec2(.62,1.));
    v+=vec2(-c.y,c.x*.45)*W.x*dt*exp(-r*r*7.);
    v-=vec2(w.x*.010,w.y*.20)*dt*(.4+mass)*smoothstep(.20,.5,abs(w.y));
    float wx=smoothstep(A*.5,A*.40,abs(w.x)),wy=smoothstep(.5,.40,abs(w.y));
    o=vec4(v*exp(-dt*K.z)*mix(.94,1.,wx*wy),0,1);
}
)glsl";

// Rotation of the flow.
inline constexpr const char* curl = R"glsl(
uniform sampler2D V;
uniform vec2 px;
out vec4 o;
void main()
{
    o=vec4(texture(V,uv+vec2(px.x,0)).y-texture(V,uv-vec2(px.x,0)).y-texture(V,uv+vec2(0,px.y)).x+texture(V,uv-vec2(0,px.y)).x,0,0,1);
}
)glsl";

// Vorticity confinement: gives small eddies back.
inline constexpr const char* swirl = R"glsl(
uniform sampler2D V,Q;
uniform vec2 px;
uniform float k;
out vec4 o;
void main()
{
    float c=texture(Q,uv).x;
    vec2 g=vec2(abs(texture(Q,uv+vec2(0,px.y)).x)-abs(texture(Q,uv-vec2(0,px.y)).x),abs(texture(Q,uv-vec2(px.x,0)).x)-abs(texture(Q,uv+vec2(px.x,0)).x));
    g/=length(g)+1e-4;
    o=vec4(texture(V,uv).xy+g*c*k*dt,0,1);
}
)glsl";

// Divergence, less the volume added by attacks and by low-frequency swells.
inline constexpr const char* divergence = R"glsl(
uniform sampler2D V,M;
uniform sampler3D N;
uniform vec2 px;
uniform vec4 B[6];
uniform float breathe;
out vec4 o;
float push(vec2 w,float low)
{
    float s=breathe*min(1.,low);
    for(int i=0;i<6;i++)
    {
        vec2 e=w-B[i].xy;
        s+=B[i].w*exp(-dot(e,e)/(B[i].z*B[i].z))*clamp(texture(N,vec3(e*2.3+B[i].xy,T*.05)).r*3.4-1.,.0,1.7);
    }
    return s;
}
void main()
{
    float d=.5*(texture(V,uv+vec2(px.x,0)).x-texture(V,uv-vec2(px.x,0)).x+texture(V,uv+vec2(0,px.y)).y-texture(V,uv-vec2(0,px.y)).y);
    float s=push(world(uv),texture(M,uv).r);
    o=vec4(d-s*px.y,0,0,1);
}
)glsl";

// One Jacobi iteration for the pressure.
inline constexpr const char* solve = R"glsl(
uniform sampler2D P,Q;
uniform vec2 px;
out vec4 o;
void main()
{
    o=vec4((texture(P,uv+vec2(px.x,0)).x+texture(P,uv-vec2(px.x,0)).x+texture(P,uv+vec2(0,px.y)).x+texture(P,uv-vec2(0,px.y)).x-texture(Q,uv).x)*.25,0,0,1);
}
)glsl";

// Removes the pressure gradient.
inline constexpr const char* project = R"glsl(
uniform sampler2D V,P;
uniform vec2 px;
out vec4 o;
void main()
{
    o=vec4(texture(V,uv).xy-.5*vec2(texture(P,uv+vec2(px.x,0)).x-texture(P,uv-vec2(px.x,0)).x,texture(P,uv+vec2(0,px.y)).x-texture(P,uv-vec2(0,px.y)).x),0,1);
}
)glsl";

// Sixteen slices front to back. Low sound gives mass, mids carve filaments, highs add threads.
// W and Y are the six formation weights: filament, cloud, vortex, cluster, then branch, wave.
inline constexpr const char* light = R"glsl(
uniform sampler2D M,O;
uniform sampler3D N;
uniform vec4 X,W;
uniform vec2 Y,eye;
uniform vec3 seed;
uniform float hue;
out vec4 o;
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
float body(vec4 m)
{
    return m.r+.8*m.g+.6*m.b;
}
void main()
{
    vec2 w=world(uv);
    vec3 sum=vec3(0);
    float tr=1.;
    const int L=16;
    float j=h(gl_FragCoord.xy);
    float grain=mix(2.1,.55,smoothstep(0.,.8,X.y));
    vec2 sq=vec2(1.-.45*W.x-.35*Y.y,1.+.55*W.x+.35*Y.y);
    vec4 far=texture(M,tex(w+normalize(eye+vec2(0,.12)-w+1e-4)*.07));
    float shade=exp(-body(far)*.55);
    for(int i=0;i<L;i++)
    {
        float z=(float(i)+j)/float(L)*2.-1.;
        vec2 p=w*(1.+z*.05);
        vec2 r=(p-texture(O,tex(p)).xy)*sq;
        vec4 a=texture(N,vec3(r*.55*grain+seed.xy,z*.17+seed.z+T*.004));
        vec2 b=a.ra-.5;
        vec4 m=texture(M,tex(p+b*vec2(.15,.13)*(.5+1.7*X.w+.5*W.y+.5*W.w)));
        float bd=body(m);
        if(bd<.004)continue;
        vec4 f=texture(N,vec3(r*1.45*grain+b*.42+seed.yx,z*.34+T*.007+.37));
        vec4 g=texture(N,vec3(r*3.7*grain+(f.ra-.5)*.34+seed.xy*2.,z*.6+T*.011+.71));
        float prof=1.-z*z*.85,er=(1.-a.r)*(.95-.25*W.y+.35*W.w)+(1.-f.r)*.62+(1.-g.r)*.30;
        float cloud=max(0.,min(1.5,m.r*1.15+m.g*.55+m.b*.2)*prof-er*+.24+(X.x-.57)*.85);
        float net=pow(f.g,mix(10.,5.5,min(1.,X.z*.5+.5*(W.x+Y.x))))*(m.g*1.7+m.r*.4)*prof;
        float fine=pow(g.g,6.)*(m.b*2.4+m.g*.7)*prof*smoothstep(.30,.75,a.r+.2*f.g);
        float veil=bd*prof*.045*a.r;
        float lane=smoothstep(.52,.80,f.b*.6+g.b*.4)*min(1.,bd);
        float d=cloud*.75+net*1.1+fine*.9+veil+lane*.9;
        float t=clamp(.34+(m.g-m.r*.5)*.30/(bd+.15)+(a.a-.5)*1.1+cloud*.16-hue,0.,1.);
        vec3 c=mix(vec3(.07,.10,.62),vec3(.31,.13,.88),smoothstep(.12,.55,t));
        c=mix(c,vec3(.70,.17,.78),smoothstep(.72,1.05,t));
        c=mix(c,vec3(.20,.36,.98),clamp(m.b*.9/(bd+.25),0.,.55));
        c=mix(c,vec3(.95,.40,.86),clamp(m.a*.5,0.,.55));
        float lit=(.16+1.35*shade*smoothstep(.0,.9,cloud+.35*bd))*mix(.38,1.5,smoothstep(.34,.68,a.g*.45+a.r*.55));
        vec3 em=c*(cloud*.56*lit+veil*1.2)+mix(c,vec3(.72,.70,1.),.30)*(net*1.35+fine*1.7)*(.35+.9*lit);
        em+=vec3(.86,.78,1.)*pow(1.4*(1.-exp(-(cloud*lit*.9+net*.7)/1.4)),3.)*.07;
        sum+=tr*em*(1.-.80*lane)*(1.+m.a*.9)*(5./float(L));
        tr*=exp(-d*1.25*(4./float(L)));
    }
    float ed=smoothstep(A*.5,A*.36,abs(w.x))*smoothstep(.5,.37,abs(w.y));
    o=vec4(sum*ed,1.);
}
)glsl";

// Tone mapping onto the interface background, #100C1A.
inline constexpr const char* show = R"glsl(
uniform sampler2D F;
uniform float gain;
out vec4 o;
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
void main()
{
    vec3 c=texture(F,uv).rgb*gain;
    float l=max(c.r,max(c.g,c.b));
    c*=(1.-exp(-l*1.15))/max(l,1e-4);
    c=mix(c,vec3(max(c.r,max(c.g,c.b))),smoothstep(.78,1.,l*.42)*.25);
    vec3 bg=vec3(16.,12.,26.)/255.;
    c=bg+c*(1.-bg);
    o=vec4(c+(h(gl_FragCoord.xy)-.5)/255.,1);
}
)glsl";

}
