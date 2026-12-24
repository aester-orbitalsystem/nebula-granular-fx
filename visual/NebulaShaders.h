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

// The black hole. Each ray is followed as light really bends around one, so the disc behind it shows above and below, and the picture around it is warped.
// place = where it is, its mass, the light of the star in it. live = how loud, last attack, how low the sound is, turning. disc = how far in the gas has come, how much.
inline constexpr const char* hole = R"glsl(
uniform sampler2D F;
uniform sampler3D N;
uniform vec4 place,live;
uniform vec2 disc;
uniform float sky;
out vec4 o;
const mat2 R=mat2(.980,-.199,.199,.980);
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
vec3 heat(float k)
{
    vec3 a=mix(vec3(.10,.09,.62),vec3(.46,.17,.98),smoothstep(0.,.35,k)),b=mix(vec3(.15,.46,.70),vec3(1.05,.56,.68),smoothstep(.10,.40,k));
    a=mix(a,vec3(1.,.42,.86),smoothstep(.32,.62,k));
    a=mix(a,b,sky);
    return mix(a,vec3(1.,.95,1.),smoothstep(.58,.98,k));
}
void main()
{
    vec2 w=world(uv)-place.xy;
    vec3 back=texture(F,uv).rgb;
    float m0=place.z,K=2.6/.132,b=length(w)*K;
    vec3 c=vec3(0.);
    float tr=1.,gone=0.;
    if(b<21.)
    {
        vec3 p=vec3(R*w*K,-17.),v=vec3(0.,0.,1.),n=vec3(0.,.982,-.188);
        vec3 L=cross(p,v);
        float h2=dot(L,L),outer=13.+3.*live.z,side=1.,seen=0.,near=1.;
        p.z+=.12*h(gl_FragCoord.xy);
        for(int i=0;i<170;i++)
        {
            float r2=dot(p,p),r=sqrt(r2);
            if(r<1.02*m0)
            {
                gone=1.;
                break;
            }
            if(p.z>15.||tr<.02||(r>22.&&dot(p,v)>0.))break;
            float y=dot(p,n);
            if(y*side<0.)
            {
                side=-side;
                seen+=1.;
                if(seen>1.5)near=.30;
                if(seen>2.5)near=0.;
            }
            float s=min(.05+.16*max(r-m0,0.),.085+.60*abs(y));
            vec3 q=p-n*y;
            float rho=length(q),thick=.035*rho+.03;
            if(abs(y)<thick*2.6&&rho>disc.x*.6&&rho<outer)
            {
                float a=atan(q.z,q.x)/6.28318,om=1.15*pow(3./rho,1.5),d=0.,hot=0.;
                for(int k=0;k<2;k++)
                {
                    float f=fract(live.w*.11+float(k)*.5),g=1.-abs(2.*f-1.),u=a+om*(f-.5)*1.5+live.w*.055;
                    vec4 m=texture(N,vec3(u*2.,rho*.15,.21+float(k)*.4)),z=texture(N,vec3(u*4.,rho*.41,.63+float(k)*.3));
                    d+=g*(.07+1.9*pow(clamp(m.g*1.02,0.,1.),5.)+.9*pow(clamp(z.g*1.04,0.,1.),6.)+.5*smoothstep(.45,.8,m.r));
                    hot+=g*m.b;
                }
                float in_=smoothstep(disc.x,disc.x*1.35+.1,rho+(hot-.5)*disc.x*.9*step(2.3,disc.x))*pow(1.-smoothstep(3.,outer,rho),1.2)*exp(-y*y/(thick*thick))*disc.y;
                vec3 way=cross(n,q/rho);
                float dop=1./(1.+.30*dot(way,v));
                dop=mix(1.,dop*dop*dop,.25+.75*m0);
                float k=clamp(1.02-.30*(1.-m0)-.085*(rho-2.4)+.30*(hot-.5)+.18*(dop-1.)+.35*live.y*exp(-(rho-2.6)*.5),.03,1.);
                c+=near*tr*heat(k)*d*in_*dop*s*(1.05+2.0*exp(-(rho-2.6)*.6))*(.62+.75*live.x+1.5*live.y*exp(-(rho-2.6)*.45));
                tr*=exp(-d*in_*s*.75);
            }
            if(m0>.001)v+=-1.5*m0*h2*p/(r2*r2*r)*s;
            v=normalize(v);
            p+=v*s;
        }
        vec2 far=(p.xy+v.xy/max(v.z,.12)*(9.-p.z))/K;
        far=(far*R)*1.+place.xy;
        float keep=smoothstep(21.,11.,b);
        vec2 at=mix(world(uv),far,keep);
        back=gone>.5?vec3(0.):vec3(11.,8.,18.)/255.+max(vec3(0.),texture(F,clamp(tex(at),0.,1.)).rgb-vec3(11.,8.,18.)/255.)*mix(1.,.75*smoothstep(.10,.6,v.z),keep);
        if(gone>.5)back=vec3(0.);
    }
    if(place.w>.002)
    {
        vec2 z=abs(w);
        float L=1.15*sqrt(place.w),y=1.-sqrt(z.x/L)-sqrt(z.y/(L*.40));
        c+=vec3(1.,.95,1.)*(pow(max(0.,y),1.7)*7.*place.w+1.5*place.w*exp(-length(w)/(.03+.03*place.w)))*(gone>.5?0.:1.);
    }
    c=1.-exp(-c);
    o=vec4(back*tr+c*(1.-back*tr)+(h(gl_FragCoord.xy)-.5)/255.,1.);
}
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
uniform vec4 fall;
vec2 falling(vec2 w)
{
    vec2 e=w-fall.xy;
    float r=length(e*vec2(.45,1.));
    return -e*fall.z*(.35+.65/(.35+r*r*2.))+vec2(e.y*2.2,-e.x*.45)*fall.w/(.16+r);
}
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
    vec2 v=texture(V,uv).xy+falling(world(uv));
    vec4 m=texture(F,uv-v*dt/vec2(A,1.));
    o=m*keep*exp(-max(0.,push(world(uv),m.r))*dt);
    if(fall.z>0.)o=min(o*exp(fall.z*dt*.9),vec4(6.));
}
)glsl";

// Where the matter came from, so fine detail stretches with the flow instead of sliding over it.
inline constexpr const char* origin = R"glsl(
uniform vec4 fall;
vec2 falling(vec2 w)
{
    vec2 e=w-fall.xy;
    float r=length(e*vec2(.45,1.));
    return -e*fall.z*(.35+.65/(.35+r*r*2.))+vec2(e.y*2.2,-e.x*.45)*fall.w/(.16+r);
}
uniform sampler2D F,V;
uniform float relax;
out vec4 o;
void main()
{
    vec2 v=texture(V,uv).xy+falling(world(uv));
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

// Waves in the gas. Every grain start presses it a little; the wave travels, crosses the others and dies out.
// r = height, g = speed, ba = slope. S = place, size and strength.
inline constexpr const char* wave = R"glsl(
uniform sampler2D F;
uniform sampler3D N;
uniform vec4 S[48];
uniform int n;
uniform vec2 px;
uniform float k,hold,fit;
out vec4 o;
void main()
{
    vec2 w=world(uv),X=vec2(px.x,0),Y=vec2(0,px.y);
    vec4 a=texture(F,uv);
    float e=texture(F,uv+X).r,i=texture(F,uv-X).r,u=texture(F,uv+Y).r,d=texture(F,uv-Y).r;
    float lap=(4.*(e+i+u+d)+texture(F,uv+X+Y).r+texture(F,uv+X-Y).r+texture(F,uv-X+Y).r+texture(F,uv-X-Y).r-20.*a.r)/6.;
    float slow=mix(.22,1.,smoothstep(.30,.72,texture(N,vec3(w*.85,T*.006+.3)).b)),edge=smoothstep(0.,.10,.5-abs(w.y))*smoothstep(0.,.16,A*.5-abs(w.x));
    float v=(a.g*fit+k*slow*lap)*hold*mix(.80,1.,edge),h=(a.r+v)*mix(.96,1.,edge);
    for(int j=0;j<48;j++)
    {
        if(j>=n)break;
        vec2 c=(w-S[j].xy)/S[j].z;
        float q=dot(c,c);
        if(q<8.)h+=S[j].w*(1.-q)*exp(-q);
    }
    o=vec4(h/(1.+max(0.,abs(h)-1.5)*.3),v,vec2(e-i,u-d)*.5/px.y/(1.+abs(lap)*110.));
}
)glsl";

// What the algorithm in use does to the gas, eased in time. r = light in front, g = light behind, b = gas gathers, a = older and colder.
// ORBIT and DRIFT: moving lights. S = place, size and strength, W = how far behind, gathering, colder.
inline constexpr const char* lights = R"glsl(
uniform sampler2D F;
uniform vec4 S[12],W[12];
uniform vec2 wide;
uniform float soft,on;
out vec4 o;
void main()
{
    vec2 w=world(uv);
    vec4 a=vec4(0);
    for(int i=0;i<12;i++)
    {
        vec2 d=(w-S[i].xy)*wide;
        float r=S[i].z,q=dot(d,d)/(r*r),l=S[i].w*(exp(-q)+.22*exp(-q*.16)),f=W[i].x;
        a+=vec4(l*(1.-f),l*f,W[i].y*exp(-q*.55),W[i].z*exp(-q*.55));
    }
    o=mix(a*on,texture(F,uv),soft);
}
)glsl";

// TIDE: a wave from the lows on the left to the highs on the right. b = how loud each region is, K = cycle, waves, SWELL, FLOW.
inline constexpr const char* tide = R"glsl(
uniform sampler2D F;
uniform sampler3D N;
uniform float b[16];
uniform vec4 K;
uniform float soft,on;
out vec4 o;
void main()
{
    vec2 w=world(uv);
    vec4 n=texture(N,vec3(w*vec2(.30,.42),T*.004+.6));
    float p=clamp(.5+w.x/(A*.86)+w.y*.16+(n.r-.5)*.34+(n.a-.5)*.16,0.,1.),i=min(p*15.,14.999);
    float e=mix(b[int(i)],b[int(i)+1],fract(i)),c=.5-.5*cos(6.2832*(K.x-K.y*p));
    float l=e*(K.z*(c*2.2-.95)+K.w*c*.25);
    o=mix(vec4(l,l,e*(K.z*(c-.42)*.42+K.w*c*.04),e*K.w*c)*on,texture(F,uv),soft);
}
)glsl";

// HALO: one direction of a wide, soft measure of the matter. With body, F is the matter itself.
inline constexpr const char* spread = R"glsl(
uniform sampler2D F;
uniform vec2 d;
uniform float body;
out vec4 o;
void main()
{
    vec4 s=vec4(0);
    float t=0.;
    for(int i=-7;i<=7;i++)
    {
        float g=exp(-float(i*i)/14.);
        vec4 v=texture(F,uv+d*float(i));
        s+=g*mix(v,vec4(1.-exp(-(v.r+.8*v.g+.6*v.b)*1.2)),body);
        t+=g;
    }
    o=s/t;
}
)glsl";

// Lets the envelope of HALO or the images of AFTERIMAGE open and die away.
inline constexpr const char* hold = R"glsl(
uniform sampler2D F,J;
uniform float up,down,on;
out vec4 o;
void main()
{
    float a=texture(F,uv).r,b=texture(J,uv).r*on;
    o=vec4(b>a?mix(a,b,up):mix(a,b,down));
}
)glsl";

// AFTERIMAGE: the outline of the matter as it was when the engine took each image. G = place, level, blur and scale.
inline constexpr const char* images = R"glsl(
uniform sampler2D F;
uniform vec4 G[8];
uniform vec2 C;
out vec4 o;
void main()
{
    vec2 w=world(uv);
    float s=0.;
    for(int i=0;i<8;i++)
    {
        if(G[i].y<.002)continue;
        vec2 c=vec2(float(i%4),float(i/4)),e=(w-vec2(G[i].x+C.x,G[i].w*.0+C.y))*G[i].w+C;
        float v=0.;
        for(int j=0;j<9;j++)
        {
            float a=float(j)*2.39996,r=G[i].z*sqrt(float(j)/8.);
            vec2 u=tex(e+r*vec2(cos(a),sin(a)));
            if(u.x>0.&&u.x<1.&&u.y>0.&&u.y<1.)v+=texture(F,(c+clamp(u,.01,.99))/vec2(4.,2.)).r;
        }
        v=(v/9.-.58)/(.075+1.1*G[i].z);
        s=max(s,G[i].y*exp(-v*v));
    }
    o=vec4(s);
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
    a+=vec2(psi(w+vec2(0,e),1.1,T*.03+.5)-psi(w-vec2(0,e),1.1,T*.03+.5),-psi(w+vec2(e,0),1.1,T*.03+.5)+psi(w-vec2(e,0),1.1,T*.03+.5))*K.y*.06;
    v+=a*dt*K.x*(.35+mass)*1.7;
    vec2 c=w-eye;
    float r=length(c*vec2(.62,1.));
    v+=vec2(-c.y,c.x*.45)*W.x*.45*dt*exp(-r*r*7.);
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
uniform vec4 nova,heart,pulse;
uniform vec2 front;
uniform vec3 shell;
uniform vec2 ring;
uniform float sky;
uniform vec4 E;
uniform vec4 I,G;
uniform float I2,old;
uniform sampler2D M,O,U,SG,HA;
uniform sampler3D N;
uniform vec4 X,W;
uniform vec2 Y,eye;
uniform vec3 seed;
uniform float hue;
out vec4 o;
const mat3 R1=mat3(0.7642,0.2964,-0.5729,0.0867,0.8329,0.5466,0.6391,-0.4674,0.6108),R2=mat3(-0.5319,0.7155,-0.4529,-0.5868,0.0742,0.8063,0.6106,0.6946,0.3804),R3=mat3(0.1740,0.6521,-0.7379,0.6143,0.5138,0.5989,0.7696,-0.5575,-0.3112),R4=mat3(-0.3741,-0.2719,-0.8866,0.1079,-0.9623,0.2496,-0.9211,-0.0023,0.3894);
uniform vec2 R[32];
uniform vec4 Z;
vec2 reads(float a)
{
    a=clamp(a,0.,1.)*31.;
    int i=int(min(a,30.));
    return mix(R[i],R[i+1],smoothstep(0.,1.,a-float(i)));
}
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
float body(vec4 m)
{
    return m.r+.8*m.g+.6*m.b;
}
vec4 at(mat3 Q,vec2 p,float f,float z,float c)
{
    return texture(N,Q*vec3(p*f,z)+seed*c+c);
}
void main()
{
    vec2 w=world(uv);
    vec3 sum=vec3(0);
    float tr=1.;
    const int L=16;
    float j=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715)))+h(gl_FragCoord.xy)*.4);
    float dens=X.x,size=X.y,tx=X.w,mid=mix(2.9,-.15,size)+.9*(tx-.25);
    float thread=clamp(.02+.85*tx+.30*(W.x+Y.x)+.25*X.z-.22*W.y,0.,1.),reach=mix(.12,.40,size);
    vec2 og=texture(O,uv).xy,toEye=normalize(eye-w+1e-4);
    float thr=mix(.21,.05,dens),K=6.+4.*dens+4.*tx,gain=mix(3.6,.44,dens)*(1.-dens*(1.-dens)*2.05)*(1.+.5*(1.-size)*(1.-size));
    for(int i=0;i<L;i++)
    {
        float z=(float(i)+j)/float(L)*2.-1.;
        vec2 p=w*(1.+z*.10);
        vec4 wv=texture(U,tex(w*(1.+z*.22)));
        float crest=wv.r/(1.+abs(wv.r));
        vec2 pb=(p-og*.8)*vec2(.85,1.1);
        vec4 a=at(R4,p-og*.8,.23,z*.10+T*.0030+Z.x*.20,.31),b=at(R3,pb,.17,z*.08+T*.0022+Z.x*.26,.43);
        float hold=1.-.88*nova.z;
        vec4 m=texture(M,tex(p-w*z*.07*E.z+((b.ra-.5)*vec2(.95,.5)+(a.ra-.5)*(.30+.20*size)*(1.-.4*W.w)+(a.gb-.5)*.16)*hold));
        float bd=body(m),hz=G.x>.001?G.x*texture(HA,tex(p*(1.+z*.10)+(a.gb-.5)*.22+(b.ra-.5)*.16)).r:0.;
        vec2 en=(p-nova.xy)*vec2(.50,1.);
        float rn=length(en),sh=0.;
        if(shell.y>.001)
        {
            float far=shell.x*(.62+1.05*a.r*.6+.5*(b.g-.5)+.25*(a.b-.5)),wide=.05+.16*shell.x,q=(rn-far)/(rn<far?wide*1.9:wide*.7);
            sh=shell.y*exp(-q*q)*smoothstep(1.04,.50,length(w/vec2(A*.5,.5))+(a.r+b.b-1.)*.35);
        }
        if(nova.z>0.)bd+=(shell.y>0.?.5:3.2)*nova.z*nova.z*exp(-rn*rn/(.0035+.10*(1.-nova.z)*(1.-nova.z)));
        if(bd<.003&&hz<.004&&sh<.004)continue;
        vec4 sg=G.w>.001?texture(SG,tex(w*(1.+z*.10)+(a.ra-.5)*.07)):vec4(0);
        float big=(b.r-.5)*1.5+(a.b-.5)*.9+mix(-.24,.06,dens)+.07*min(bd,2.)+.20*min(m.a,1.);
        vec2 rd=Z.w*reads(.5+p.x/(A*.90)+(b.g-.6)*.30+(a.r-.5)*.34+(a.b-.5)*.16+w.y*(b.r-.5)*.5);
        big+=.20*rd.x-.05*Z.w+sg.b;
        big=big<0.?big:big/(1.+big*1.9);
        float env=1.-exp(-bd*.6);
        env*=mix(env+.35*(1.-env),1.,min(1.,dens*1.4));
        vec2 room=vec2(A*.5-abs(w.x),.5-abs(w.y))+(vec2(a.r+a.b,b.r+a.r)-1.)*vec2(.42,.22);
        float rim=smoothstep(.02,.24,room.y)*smoothstep(.04,.42,room.x);
        if(nova.z>0.)
        {
            float edge=mix(1.7,.075,nova.z);
            env*=1.-smoothstep(edge*.45,edge*1.25,rn+(a.r+b.g-1.1)*.55*(1.-nova.z)*smoothstep(0.,.3,nova.z));
        }
        env*=rim;
        big-=(1.-rim)*.45;
        if((big<-.62&&hz<.004&&sh<.004)||rim<=0.)continue;
        float kind=clamp(thread+(b.a-.5)*2.6-1.1*min(big,.12)+.18*rd.x-.25*rd.y,0.,1.),calm=smoothstep(.35,.7,b.g);
        vec4 k=vec4(0,1,2,3)-mid-(a.g-.62)*2.2;
        k=exp(-k*k*.55)+vec4(.05,.07,.10,.12);
        k/=k.x+k.y+k.z+k.w;
        og*=1.-.65*E.z;
        float bend=reach*(.35+1.1*a.a*(1.-calm))*(1.-.45*E.z),still=1.-.6*E.z;
        vec2 thin=mix(vec2(.55,1.25),vec2(.92,1.06),E.z);
        vec2 q=p-w*z*.09*E.z+(a.ra-.5)*bend;
        vec4 n1=at(R1,q-og*.7,.36,z*.12+T*.005+I.x+Z.x*.10,.17);
        q+=(n1.ra-.5)*bend*.55;
        vec2 u2=vec2(dot(q-og*.4,vec2(.86,.51))*thin.x,dot(q-og*.4,vec2(-.51,.86))*thin.y);
        vec4 n2=at(R2,u2,.83,z*.17+T*.007+I.y,.53);
        q+=(n2.ra-.5)*.10*(.4+tx)*still;
        vec2 u3=vec2(dot(q-og*.2,vec2(.50,-.87))*mix(.6,.94,E.z),dot(q-og*.2,vec2(.87,.50))*mix(1.2,1.05,E.z));
        vec4 n3=at(R3,u3,1.9,z*.13+T*.010+I.z,.71);
        vec4 n4=at(R4,q+(n3.ra-.5)*.03*still-og*.1,4.1,z*.11+T*.014+I.w,.97);
        float n=dot(k,vec4(n1.r,n2.r,n3.r,n4.r))*.82+(n3.r*.10+n4.r*.08)-.5;
        if(E.z>.01)n+=E.z*.30*(at(R1,q,8.3,z*.10+T*.02+I.w*1.4,.29).r-.5);
        n+=E.x*.15*crest;
        kind*=1.-.42*E.z;
        vec4 g=pow(clamp(vec4(n1.g,n2.g,n3.g,n4.g)*1.07,0.,1.),vec4(24.,17.,11.,8.));
        vec4 gate=vec4(1.,smoothstep(.25,.85,n1.g),smoothstep(.25,.85,n2.g),smoothstep(.2,.8,n3.g));
        float fil=dot(k*vec4(1.,1.5,1.8,2.),g*(.2+.8*gate))+.25*g.z*gate.z+.2*g.w*gate.w;
        float prof=exp(-z*z*1.6),mass=exp(K*.62*big);
        float gas=exp(K*(n*(1.05+.35*kind)-thr-.02))*mass;
        gas/=1.+gas*.14;
        float d=env*prof*(gas*(1.-.75*kind)+fil*kind*(.5+dens)*(7.+4.*m.g+5.*m.b)*(.15+gas*.8)*min(1.,.3+mass));
        d+=env*prof*exp(K*.26*(big+n1.r-.5))*mix(.22,.60,dens)*(.5+m.r*.5);
        float was=0.;
        if(Z.z>.01)
        {
            float o=at(R3,pb,.17,z*.08+T*.0022+Z.y*.26,.43).r;
            was=Z.z*env*prof*exp(K*.34*((o-.5)*1.9+n1.r-.5))*(.35+.65*rd.y)*mix(.5,1.,dens);
            d+=was;
        }
        float hal=0.;
        if(hz>.001)
        {
            d*=G.y;
            float hu=(hz/G.x-.30)/.13,arc=exp(-hu*hu);
            hal=(hz*sqrt(hz)*.55+.54*G.x*arc*min(1.,hz*9.))*prof*smoothstep(.03,.34,room.y)*smoothstep(.04,.6,room.x)*(.10+1.9*smoothstep(.32,.74,n1.r*.40+n2.r*.36+n3.r*.24))*(1.-.55*env)*mix(.8,1.05,dens);
            if(old>.5)hal=min(hz,1.4)*prof*rim*(.25+1.3*smoothstep(.34,.70,n2.r*.6+n3.r*.4));
            d+=hal;
        }
        if(sh>.001)
        {
            float torn=pow(clamp(n1.g*.45+n2.g*.55,0.,1.),5.)*2.2+pow(clamp(n3.g*1.05,0.,1.),9.)*1.8+.30*smoothstep(.42,.75,n2.r);
            d+=sh*torn*prof*rim*3.4;
        }
        d/=1.+d*.13;
        float dust=smoothstep(.41,.80,n1.b*.30+n2.b*.45+n3.b*.25)*env*min(1.,mass)*smoothstep(.6,-.5,z);
        float before=texture(N,R1*vec3((p+toEye*.11-og*.7)*.36,z*.12+T*.005+I.x)+seed*.17+.17).r;
        float face=clamp(1.+(n1.r-before)*3.2,.35,2.1);
        vec2 e=(w-eye)*vec2(.62,1.);
        float near=1./(1.+dot(e,e)*3.2),lit=(.24+.85*near)*face*(1.+Z.w*(.85*rd.x+.22*rd.y-.30));
        crest*=clamp(.45+2.6*n,0.,1.4);
        lit*=max(.4,1.+E.y*(crest>0.?1.9:1.1)*crest);
        float sl=mix(sg.r,sg.g,smoothstep(-1.,1.,z));
        sl=sl>0.?sl/(1.+.24*sl):sl;
        lit*=max(.30,1.-I2+sl);
        float cold=clamp(was/(d+.05)+.5*rd.y+.75*sg.a+old*.9*hal/(d+.05),0.,1.);
        float ha=hal/(d+.02);
        lit*=1.+.45*G.z*ha;
        float hot=exp(-rn*rn/(.022+.30*(1.-nova.z)*(1.-nova.z)))*nova.z+shell.z*exp(-rn*(3.+shell.x*3.));
        lit*=1.+(shell.y>0.?2.6:7.)*hot*hot;
        float t=clamp(.04+.27*log(1.+d*1.5)+.13*near+(a.a-.5)*.9+(n1.a-.5)*.4-z*.05-hue+.16*E.y*crest+.07*rd.x-.13*cold+.10*clamp(sl,-.6,1.4)+ha*(.12+.20*G.z)+(shell.y>0.?.42:.62)*hot+.16*min(1.,sh),0.,1.);
        if(pulse.z>.001||front.y>.001)
        {
            // Light inside the gas, so its edge is the gas's own.
            float rh=length((p-pulse.xy)*vec2(.80,1.))+(a.r+b.g-1.)*.16+(n2.r-.5)*.10,far=(rh-front.x)/(.045+.10*front.x);
            float glow=pulse.z*exp(-max(rh,0.)*max(rh,0.)/(pulse.w*pulse.w)),ring=front.y*exp(-far*far);
            lit*=1.+4.*glow+2.6*ring;
            t=clamp(t+.34*min(1.2,glow)+.16*ring,0.,1.);
        }
        vec3 c=mix(vec3(.035,.07,.40),vec3(.16,.12,.78),smoothstep(.0,.38,t));
        c=mix(c,vec3(.46,.17,.86),smoothstep(.34,.72,t));
        c=mix(c,vec3(.86,.42,.86),smoothstep(.78,1.1,t));
        c=mix(c,vec3(.24,.42,.98),clamp(m.b*.8/(bd+.3),0.,.5));
        c=mix(c,vec3(.95,.42,.84),clamp(m.a*.42,0.,.5));
        if(sky>0.)
        {
            float u=clamp(t*1.12+.10*(n2.r-.5)-.06*clamp(m.b*.8/(bd+.3),0.,.5)+.10*clamp(m.a*.42,0.,.5),0.,1.);
            vec3 v=mix(vec3(.16,.50,.74),vec3(.42,1.02,1.36),smoothstep(0.,.24,u));
            v=mix(v,vec3(1.16,.64,.75),smoothstep(.33,.46,u));
            v=mix(v,vec3(1.16,1.14,1.16),smoothstep(.56,.74,u));
            c=mix(c,v*1.15,sky);
        }
        if(heart.z>.001)
        {
            vec2 hv=(p-heart.xy)*vec2(.8,1.);
            float hr=dot(hv,hv)*clamp(1.+2.6*(.6-n2.r*.6-n3.r*.5),.35,2.4),born=heart.z*(exp(-hr/.0032)*.55+exp(-hr/.024)*.50+exp(-hr/.12)*.26)*exp(-z*z*1.2);
            lit*=1.+born*2.3;
            c=mix(c,vec3(1.,.60,.62),min(.75,born*.85));
        }
        if(ring.y>.001)
        {
            vec2 rv=mat2(.94,-.34,.34,.94)*(p-heart.xy)*vec2(1.,1.42)+(a.gb-.5)*.10+(n1.ra-.5)*.10*min(1.,ring.x*4.);
            float rg=(length(rv)-ring.x)/(.012+.050*ring.x),arc=ring.y*exp(-rg*rg)*(.12+1.25*smoothstep(.38,.66,n2.r*.5+n3.r*.5));
            lit*=1.+arc*2.0;
            c=mix(c,vec3(1.,.66,.84),min(.65,arc*.6));
        }
        if(hot>.02)c=mix(c,vec3(1.,.82,1.),min(.7,hot*hot*hot*(shell.y>0.?.16:.45)));
        sum+=tr*c*d*lit*gain*(1.+m.a*.7)*(2.6/float(L));
        tr*=exp(-(d*.20+dust*4.2)*(4./float(L)));
    }
    float ed=smoothstep(A*.5,A*.38,abs(w.x))*smoothstep(.5,.38,abs(w.y));
    o=vec4(sum*ed*(1.-nova.w),1.);
}
)glsl";

// Tone mapping onto the interface background, #0B0812. It must be the window's own colour, or the edges show.
inline constexpr const char* show = R"glsl(
uniform sampler2D F;
uniform vec4 star,way,go,traveller;
uniform float sky;
uniform float gain,soft;
uniform vec4 G,H;
out vec4 o;
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
void main()
{
    vec3 c=texture(F,uv).rgb;
    if(soft>.01)
    {
        vec2 t=.75/vec2(textureSize(F,0));
        c=mix(c,(texture(F,uv+t).rgb+texture(F,uv-t).rgb+texture(F,uv+vec2(t.x,-t.y)).rgb+texture(F,uv+vec2(-t.x,t.y)).rgb)*.25,soft);
    }
    c*=gain;
    float l=max(c.r,max(c.g,c.b));
    float k=(1.-exp(-l*1.05))/max(l,1e-4);
    c=mix(c*k,1.-exp(-c*1.05),.45);
    if(H.w>.002)
    {
        vec2 w=world(uv)-G.xy,e=vec2(w.x*H.x+w.y*H.y,w.y*H.x-w.x*H.y)/G.zw;
        float g=length(e),a=atan(-e.x,-e.y);
        if(a<0.)a+=6.2832;
        float turning=star.x;
        float off=abs(g-1.)*g/max(1e-3,length(e/G.zw)),back=turning>.5?mod(H.z-a,6.2832):H.z-a,near=clamp(.55-.45*e.y,.1,1.);
        vec2 z=vec2(-sin(H.z),-cos(H.z));
        z=(e-z)*G.zw;
        float line=back>0.?exp(-off*off/(.0000045*(.6+near)))*(.16+.84*exp(-back*1.1))*(turning>.5?1.6+star.y*.25:smoothstep(0.,.25,a)):0.,tip=exp(-dot(z,z)/(.00006*(1.+star.y*.6)))+(turning>.5?0.:.22*exp(-dot(z,z)/.0011));
        if(turning>.5)c+=H.w*mix(vec3(.42,.24,.95),vec3(.95,.45,.66),sky)*.30*(1.+star.y*.16)*exp(-dot(z,z)/(.0011*(1.+star.y*.5)));
        c+=H.w*near*(mix(vec3(.50,.32,.98),vec3(.93,.88,1.),exp(-max(back,0.)*1.6))*line*.62+vec3(.86,.78,1.)*tip);
    }
    if(go.w>.002)
    {
        vec2 w=world(uv)-way.xy,d=way.zw-way.xy;
        float L=length(d);
        d/=L;
        float s=dot(w,d)/L,old=(go.x/go.y-s)*go.y,off=dot(w,vec2(-d.y,d.x))-go.z*4.*s*(1.-s),gas=min(1.,l*1.5),px=length(vec2(dFdx(w.x),dFdy(w.y)))*.62;
        float edge=smoothstep(.02,.16,s)*smoothstep(1.,.86,s)*go.w,wide=.0011+.0052*max(old,0.),behind=smoothstep(-.012,.012,old);
        vec2 z=vec2(old/go.y*L,off);
        float q=dot(z,z);
        float trail=behind*(exp(-off*off/(wide*wide*(.4+gas)+px*px))*(.80*exp(-max(old,0.)*3.4)+.34*gas*exp(-max(old,0.)*.85))),glow=exp(-off*off/(.0016+.0040*max(old,0.)))*behind*exp(-max(old,0.)*1.5)+exp(-q/.010)*1.1;
        vec3 cold=mix(vec3(.62,.72,1.),vec3(1.,.84,.92),sky);
        c+=edge*(mix(cold,vec3(1.),exp(-max(old,0.)*5.))*trail+vec3(.95,.97,1.)*(exp(-q/(.000012+px*px*1.4))+.20*exp(-q/.00025))+c*glow*1.15+cold*gas*glow*.10);
        c=min(c,vec3(1.));
    }
    if(traveller.w>.002)
    {
        // Its tails point away from the light, which is below the picture. The narrow one is gas, the wide one dust that lags behind.
        vec2 w=world(uv),z=w-traveller.xy,away=normalize(traveller.xy-vec2(0.,-.75)),side=vec2(-away.y,away.x);
        float s=dot(z,away),q=dot(z,z),reach=.62*traveller.z,px=length(vec2(dFdx(w.x),dFdy(w.y)))*.62;
        float far=max(s,0.)/reach,t=dot(z,side),lag=t+.20*s*s/reach,wide=.004+.085*max(s,0.),narrow=.0022+.018*max(s,0.);
        float on=smoothstep(-.006,.012,s),dust=on*exp(-lag*lag/(wide*wide))*exp(-far*2.6)/(1.+far*2.),gas=on*exp(-t*t/(narrow*narrow+px*px))*exp(-far*3.2);
        float head=exp(-q/(.000010+px*px*1.6)),coma=.34*exp(-q/.00022)+.09*exp(-q/.0022);
        float edge=smoothstep(A*.5,A*.40,abs(w.x))*smoothstep(.5,.36,abs(w.y)),behind=1.-.55*min(1.,l*1.2);
        c+=traveller.w*edge*behind*(vec3(.98,.90,.92)*(dust*.42+coma)+vec3(.55,.72,1.)*gas*.32+vec3(1.)*head*.9);
        c=min(c,vec3(1.));
    }
    vec3 bg=vec3(11.,8.,18.)/255.;
    c=bg+c*(1.-bg);
    o=vec4(c+(h(gl_FragCoord.xy)-.5)/255.,1);
}
)glsl";

// The part of the supernova that fills the window, added to what is there. hold = the collapse, t = seconds since the blast.
inline constexpr const char* blast = R"glsl(
uniform sampler3D N;
uniform vec2 star;
const float force=.35;
uniform float unit,hold,phase,t,sky,calm,heart;
out vec4 o;
const mat2 R=mat2(.980,-.199,.199,.980);
float h(vec2 p)
{
    return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
vec3 heat(float k)
{
    vec3 a=mix(vec3(.10,.09,.62),vec3(.46,.17,.98),smoothstep(0.,.35,k)),b=mix(vec3(.15,.46,.70),vec3(1.05,.56,.68),smoothstep(.10,.40,k));
    a=mix(a,vec3(1.,.42,.86),smoothstep(.32,.62,k));
    a=mix(a,b,sky);
    return mix(a,vec3(1.,.95,1.),smoothstep(.58,.98,k));
}
void main()
{
    vec2 p=(gl_FragCoord.xy-star)/unit;
    float r=length(p);
    vec3 c=vec3(0.);
    vec2 e=R*p;
    if(hold>.001)
    {
        vec2 d=e*vec2(1.,2.3);
        float q=length(d),lr=log(q+.02),a=atan(d.y,d.x)-1.9*lr;
        float far=mix(3.6,.05,smoothstep(.45,1.,hold));
        vec4 m=texture(N,vec3(a/6.28318*3.,lr*.22+phase*.5,.31)),n=texture(N,vec3(a/6.28318*8.,lr*.30+phase*.8,.72));
        float thread=pow(clamp(m.g*1.02,0.,1.),7.)*1.3+pow(clamp(n.g*1.04,0.,1.),10.)*1.1,veil=smoothstep(.42,.8,m.r)*.12;
        float in_=smoothstep(far,far*.35,q)*smoothstep(.0,.10,q),k=hold*hold*(.35+.65*hold);
        c+=heat(clamp(.12+.62*exp(-q*1.5)+.25*hold*exp(-q*.8),0.,1.))*(thread+veil)*in_*k*(.55+1.5*exp(-q*1.8))*.8;
    }
    // From the heart the blast has no star: two rings, as a beat has two strokes.
    for(int k=0;k<2;k++)
    {
        float s=t-.24*float(k);
        if(s<0.||(k==1&&heart<.5))break;
        vec2 d=e*vec2(1.,3.4);
        float q=length(d),a=atan(d.y,d.x),f=5.2*(1.-exp(-s/.62));
        vec4 m=texture(N,vec3(a/6.28318*2.,.2,.6)),n=texture(N,vec3(a/6.28318*7.,q*.10-s*.25,.15));
        f*=1.+.05*(m.r-.5)+.035*(n.b-.5);
        float x=q-f,w=.012+.020*f,sheet=x>0.?exp(-x*x/(w*w*.9)):exp(x/(.05+.075*f))*(.25+1.3*pow(n.g,2.));
        c+=heat(clamp(.95-s*.55-.25*heart,.1,1.))*sheet*(.04+1.5*smoothstep(.40,.76,m.r)*smoothstep(.2,.7,n.b))*(.55+.45*smoothstep(.2,-.2,e.y))*1.9*force*force*exp(-s/.52)*(1.+1.2*heart);
    }
    if(t>=0.)
    {
        if(heart<.5)
        {
            vec2 z=abs(p);
            float L=(.3+.7*force)*mix(3.4,.12,1.-exp(-t/.42))*smoothstep(-.02,.05,t),y=1.-sqrt(z.x/L)-sqrt(z.y/(L*.72));
            c+=vec3(1.,.95,1.)*(pow(max(0.,y),1.7)*9.+2.2*exp(-r/(.05+.30*exp(-t/.25))))*exp(-t/.26)*(.25+.75*force);
        }
        else c+=heat(.42)*2.4*exp(-r*r/(.02+.5*t))*exp(-t/.20);
        c+=force*force*mix(exp(-r*2.2),1.,force)*(1.-calm)*(mix(mix(vec3(.50,.26,1.),vec3(1.,.55,.70),sky),vec3(1.,.96,1.),force)*6.*exp(-t/.06)+heat(.52)*1.5*exp(-t/.20)*exp(-r*.75));
    }
    c=1.-exp(-c);
    o=vec4(c+(h(gl_FragCoord.xy)-.5)/255.*step(.002,c.r+c.g+c.b),1.);
}
)glsl";

}
