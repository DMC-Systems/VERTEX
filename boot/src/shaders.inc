// GLSL ES 3.00 sources of the boot animation. Virtual screen: 1280x720.

#define VB_COMMON R"(#version 300 es
precision highp float;
precision highp int;
uniform vec4 uLogo;      // centre xy (virtual px), scale (virtual px per logo px), -
uniform float uTime;
vec4 toClip(vec2 v){ return vec4(v.x/640.-1., 1.-v.y/360., 0., 1.); }
vec2 logoToScreen(vec2 p){ return (p-vec2(1086.,362.))*uLogo.z+uLogo.xy; }
float sat(float x){ return clamp(x,0.,1.); }
// Neon ramp of the logo: deep violet -> magenta violet -> white-hot.
vec3 neon(float i){
  return i*vec3(.235,.012,1.) + i*i*vec3(.46,.075,.30) + i*i*i*vec3(.20,.24,.14);
}
)"

// --- light strips: the two comets and the background ribbons ---------------
static const char* const kStripVS = VB_COMMON R"(
layout(location=0) in vec4 aPos;    // comet: point, normal | ribbon: point, normal
layout(location=1) in vec4 aUV;     // u, v, kind (0 comet, 1.. ribbon id), width
uniform float uGrow;
out vec4 vUV;
void main(){
  vUV=aUV;
  vec2 p;
  if(aUV.z<.5){
    p=logoToScreen(aPos.xy)+aPos.zw*aUV.y*aUV.w*uLogo.z;
  }else{
    // Slow travelling waves; two incommensurate speeds so it never loops visibly.
    float k=aUV.z*1.7;
    float w=sin(aUV.x*3.1-uTime*.50+k)*13.+sin(aUV.x*5.3+uTime*.31+k*2.3)*6.;
    float breathe=1.+.16*sin(aUV.x*4.-uTime*.42+k);
    p=aPos.xy+aPos.zw*(aUV.y*aUV.w*breathe+w+(1.-uGrow)*70.);
  }
  gl_Position=toClip(p);
}
)";

static const char* const kStripFS = VB_COMMON R"(
in vec4 vUV; out vec4 o;
uniform float uHead;      // comet head position on its path
uniform float uComet;     // comet brightness
uniform float uGrow;      // ribbon reveal 0..1
uniform float uBoost;
void main(){
  float u=vUV.x, v=vUV.y;
  if(vUV.z<.5){
    float d=uHead-u;
    if(d<-.03) discard;
    float front=smoothstep(-.006,.012,d);
    float tail=exp(-max(d,0.)*7.5);
    float hot=exp(-max(d,0.)*34.);
    // Thin blade that tapers towards the tail.
    float nose=smoothstep(-.004,.05,d);               // needle point at the very front
    float w=mix(60.,mix(30.,17.,hot),nose);
    float core=exp(-abs(v)*w*1.6)+.55*exp(-v*v*w*w*.5);
    float halo=exp(-abs(v)*5.5)*(1.-abs(v))*smoothstep(-.01,.055,d-abs(v)*.05);
    float i=front*uComet*(core*(tail*.95+hot*2.0)+halo*(tail*.15+hot*.24));
    o=vec4(neon(i),1.);
    return;
  }
  float id=vUV.z;
  float ph=id*2.1;
  // Ribbon grows along its length behind a bright front.
  float f=uGrow*1.35-u;
  float show=smoothstep(0.,.35,f);
  float ends=smoothstep(0.,.16,u)*smoothstep(1.,.72,u);
  // v=-1 is the sharp luminous edge side, v=+1 the feathered side.
  float e=v+.62;
  float px=max(fwidth(v),1e-4);
  float line=exp(-abs(e)/max(.012,px*1.1));
  float glow=e<0. ? exp(e*15.) : exp(-e*3.4);
  // Silk folds: soft lines drifting across the sheet.
  float f1=v-(-.18+.20*sin(u*4.2+uTime*.33+ph));
  float f2=v-( .22+.26*sin(u*3.1-uTime*.27+ph*1.7));
  float folds=.30*exp(-f1*f1*90.)+.16*exp(-f2*f2*40.);
  folds+=.12*exp(-abs(f1)*30.);
  float edge=(1.-smoothstep(.55,1.,v))*smoothstep(-1.,-.72,v);
  // A light pulse wanders along the edge.
  float pulse=.55+.45*sin(u*5.-uTime*.8+ph);
  pulse*=pulse;
  float thin=id>2.5&&id<4.5 ? 1. : 0.;
  float sheet=mix(1.,.22,thin);
  float i=line*(.26+1.45*pulse)+(glow*(.07+.42*pulse)+folds*(.10+.32*pulse))*sheet;
  i+=exp(-abs(f-.17)*16.)*(1.-uGrow)*(line*1.2+glow*.2);
  o=vec4(neon(i*show*ends*edge*uBoost),1.);
}
)";

// --- logo ------------------------------------------------------------------
static const char* const kLogoVS = VB_COMMON R"(
out vec2 vL; out vec2 vT;
void main(){
  vT=vec2(gl_VertexID&1,gl_VertexID>>1);
  vL=vT*vec2(2172.,724.);
  gl_Position=toClip(logoToScreen(vL));
}
)";

static const char* const kLogoFS = VB_COMMON R"(
in vec2 vL; in vec2 vT; out vec4 o;
uniform sampler2D uColor, uData;
uniform vec4 uAnim;   // swoosh head, contour front, fill front, accent level
uniform vec4 uAnim2;  // contour level, glint position, swoosh heat, impact
void main(){
  vec4 c=texture(uColor,vT);
  vec3 d=texture(uData,vT).rgb;
  c.rgb*=c.rgb*(c.rgb*.305+.682)+.0125;               // sRGB -> linear
  c.rgb=max(c.rgb-.0004,0.);
  if(d.r>.75){
    float k=uAnim.x-d.b;
    float reveal=smoothstep(-.01,.05,k);
    float hot=exp(-max(k,0.)*7.)*uAnim2.z;
    float wave=pow(.5+.5*sin(d.b*5.-uTime*1.5),8.);
    vec3 col=c.rgb*reveal*(1.+hot*3.5+wave*.55+uAnim2.w*1.1);
    col+=reveal*hot*dot(c.rgb,vec3(.33))*vec3(1.4,.9,1.5);
    o=vec4(col,c.a*reveal);
    return;
  }
  float sd=(d.g-.5)*64.;                              // logo px, inside > 0
  // Contours ignite where the two lights strike the lettering.
  float dist=min(length((vL-vec2(892.,262.))*vec2(1.,1.5)),length((vL-vec2(1423.,512.))*vec2(1.,1.5)));
  float k=uAnim.y-dist;
  float lit=smoothstep(0.,70.,k);
  float spark=exp(-abs(k-30.)/45.)*smoothstep(-60.,20.,uAnim.y);
  float contour=exp(-sd*sd/7.)+.22*max(exp(-abs(sd)/7.)-.03,0.);
  vec3 col=contour*(lit*uAnim2.x*vec3(.34,.10,.95)+spark*uAnim2.x*vec3(2.2,1.3,3.));

  float q=vL.x+(362.-vL.y)*.62;                       // diagonal sweep axis
  float m=uAnim.z-q;
  float fill=smoothstep(0.,190.,m);
  float inside=smoothstep(-1.5,1.5,sd);
  float lum=dot(c.rgb,vec3(.3,.5,.2));
  if(d.r>.25){                                        // purple accents light last
    col+=c.rgb*fill*(.10+uAnim.w*1.25)+inside*max(uAnim.w-1.,0.)*vec3(.5,.12,1.);
  }else{
    vec2 px=vec2(1./1536.,1./512.);
    vec2 g=vec2(texture(uData,vT+vec2(px.x,0.)).g-texture(uData,vT-vec2(px.x,0.)).g,
                texture(uData,vT+vec2(0.,px.y)).g-texture(uData,vT-vec2(0.,px.y)).g);
    g/=max(length(g),1e-3);
    float bevel=exp(-max(sd-2.5,0.)/3.5)*inside;
    // Liquid light front, then a reflection that rolls over the chrome.
    float front=exp(-abs(m-60.)/38.)*inside;
    float sheen=exp(-pow((m-430.)/170.,2.))*inside;
    float a=(q-uAnim2.y)/95.;
    float glint=exp(-a*a);
    float line=exp(-pow((q-uAnim2.y+215.)/22.,2.))*.5;
    float facing=sat(dot(g,vec2(.8,.6))*sign(a)*.7+.45);
    col+=c.rgb*fill*(1.+sheen*.8+(glint+line)*.65+uAnim2.w*.45);
    col+=front*(lum+.12)*vec3(1.5,1.05,1.9);
    col+=bevel*(glint*1.3+sheen*.6)*facing*vec3(.95,.85,1.1);
  }
  o=vec4(col,c.a*max(fill,lit*.85));
}
)";

// --- sparks (stateless: position is a function of time) --------------------
static const char* const kSparkVS = VB_COMMON R"(
layout(location=0) in vec4 aA;   // birth position (logo px), velocity
layout(location=1) in vec4 aB;   // birth time, life, size, seed (>=10: ambient dust)
out vec2 vQ; out float vI;
vec2 at(float t){
  float drag=aB.w>=10.?.05:2.1;
  vec2 p=aA.xy+aA.zw*(1.-exp(-drag*t))/drag;
  p+=vec2(sin(t*2.3+aB.w*9.),cos(t*1.9+aB.w*13.))*(aB.w>=10.?14.:9.)*t/(1.+t);
  return p;
}
void main(){
  float t=uTime-aB.x;
  vec2 q=vec2(gl_VertexID&1,gl_VertexID>>1)*2.-1.;
  vQ=q; vI=0.;
  if(aB.w>=10.) t=t<0.?-1.:mod(t,aB.y);
  float a=t/aB.y;
  if(a<0.||a>1.){ gl_Position=vec4(2.,2.,0.,1.); return; }
  vec2 p=at(t), v=(at(t+.016)-p)*uLogo.z;
  float speed=length(v);
  vec2 dir=speed>1e-4?v/speed:vec2(1.,0.);
  float size=aB.z*(1.-a*.5);
  vec2 off=dir*q.x*(size+speed*1.3)+vec2(-dir.y,dir.x)*q.y*size;
  float tw=.65+.35*sin(uTime*(6.+fract(aB.w)*9.)+aB.w*40.);
  vI=aB.w>=10. ? sin(a*3.14159)*.22*(.5+.5*tw) : pow(1.-a,1.6)*tw*1.5*smoothstep(0.,.04,a);
  gl_Position=toClip(logoToScreen(p)+off);
}
)";

static const char* const kSparkFS = VB_COMMON R"(
in vec2 vQ; in float vI; out vec4 o;
void main(){
  float r=dot(vQ,vQ);
  float i=max(exp(-r*4.5)-.011,0.);
  o=vec4(neon(i*vI*1.6),1.);
}
)";

// --- loading screen: status text and progress bar ------------------------------------
static const char* const kUiVS = VB_COMMON R"(
uniform vec4 uRect;      // virtual px: x, y, w, h
out vec2 vT;
void main(){
  vT=vec2(gl_VertexID&1,gl_VertexID>>1);
  gl_Position=toClip(uRect.xy+vT*uRect.zw);
}
)";

static const char* const kUiFS = VB_COMMON R"(
in vec2 vT; out vec4 o;
uniform vec4 uRect;
uniform sampler2D uText;
uniform vec4 uUi;        // mode (0 text, 1 bar), row, reveal, progress
float box(vec2 p,vec2 b,float r){ vec2 q=abs(p)-b+r; return length(max(q,0.))+min(max(q.x,q.y),0.)-r; }
void main(){
  if(uUi.x<.5){
    float a=texture(uText,vec2(vT.x,(vT.y+uUi.y)/2.)).r;
    float d=abs(vT.x-.5)*2.;                          // opens from the centre
    float r=smoothstep(0.,.45,uUi.z*1.45-d);
    float hot=(1.-uUi.z)*exp(-abs(uUi.z*1.45-d-.22)*7.);
    float g=.74;
    o=vec4(a*(r*vec3(g,g*.97,g*1.03)+hot*vec3(.9,.45,1.6)*r),1.);
    return;
  }
  vec2 p=(vT-.5)*uRect.zw;
  vec2 b=vec2(187.,3.5);                              // half size of the bar
  float open=uUi.z;
  b.x*=open;
  float aa=.75;
  float d=box(p,b,min(b.y,b.x));
  float track=smoothstep(aa,-aa,d);
  float x=(p.x+187.)/374.;
  float fillD=max(d+1., p.x-(uUi.w*374.-187.));
  float fill=smoothstep(aa,-aa,fillD);
  float ex=(uUi.w-x)*374.;
  float tip=exp(-abs(ex)/16.)*step(0.,ex);
  float run=exp(-pow((fract(x*.55-uTime*.42)-.5)*9.,2.));
  vec3 col=track*vec3(.060,.045,.095)*(1.-fill);
  float rim=smoothstep(1.4,0.,abs(d+.5))*(1.-fill);
  col+=rim*vec3(.05,.035,.085);
  col+=fill*(vec3(.34,.035,.95)*mix(.75,1.25,sat(x))+run*vec3(.28,.14,.45)+tip*vec3(.9,.55,.9));
  vec2 tp=p-vec2(uUi.w*374.-187.,0.);
  col+=exp(-length(tp*vec2(.6,1.))/7.)*.35*vec3(.5,.1,1.)*step(.002,uUi.w)*open;
  o=vec4(col*open,1.);
}
)";

// --- post processing -------------------------------------------------------
static const char* const kFullVS = R"(#version 300 es
precision highp float;
out vec2 vT;
void main(){
  vT=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
  gl_Position=vec4(vT*2.-1.,0.,1.);
}
)";

static const char* const kDownFS = R"(#version 300 es
precision highp float;
in vec2 vT; out vec4 o;
uniform sampler2D uTex; uniform vec2 uPx;
void main(){
  vec3 c=texture(uTex,vT).rgb*4.;
  c+=texture(uTex,vT+uPx*vec2(-1.,-1.)).rgb+texture(uTex,vT+uPx*vec2(1.,-1.)).rgb;
  c+=texture(uTex,vT+uPx*vec2(-1.,1.)).rgb+texture(uTex,vT+uPx*vec2(1.,1.)).rgb;
  o=vec4(min(c/8.,vec3(24.)),1.);
}
)";

static const char* const kUpFS = R"(#version 300 es
precision highp float;
in vec2 vT; out vec4 o;
uniform sampler2D uTex; uniform vec2 uPx; uniform float uGain;
void main(){
  vec3 c=texture(uTex,vT+uPx*vec2(-1.,0.)).rgb+texture(uTex,vT+uPx*vec2(1.,0.)).rgb
        +texture(uTex,vT+uPx*vec2(0.,-1.)).rgb+texture(uTex,vT+uPx*vec2(0.,1.)).rgb;
  c+=2.*(texture(uTex,vT+uPx*vec2(-.5,-.5)).rgb+texture(uTex,vT+uPx*vec2(.5,-.5)).rgb
        +texture(uTex,vT+uPx*vec2(-.5,.5)).rgb+texture(uTex,vT+uPx*vec2(.5,.5)).rgb);
  o=vec4(c/12.*uGain,1.);
}
)";

// Light shafts: radial blur of the bloom away from the logo centre.
static const char* const kShaftsFS = R"(#version 300 es
precision highp float;
in vec2 vT; out vec4 o;
uniform sampler2D uTex; uniform vec2 uCenter; uniform float uLen;
float n(vec2 p){ return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715)))); }
void main(){
  vec2 step_=(vT-uCenter)*uLen/28.;
  vec2 p=vT-step_*n(gl_FragCoord.xy);
  vec3 c=vec3(0.); float w=1.;
  for(int i=0;i<28;i++){ vec3 s=texture(uTex,p).rgb; c+=vec3(dot(s,s))*w; w*=.925; p-=step_; }
  o=vec4(c/12.*vec3(.30,.05,.85),1.);
}
)";

static const char* const kFinalFS = R"(#version 300 es
precision highp float;
in vec2 vT; out vec4 o;
uniform sampler2D uScene, uBloom, uShafts;
uniform vec4 uFx;        // bloom, shafts, streak, background
uniform vec4 uOut;       // alpha, seed, ring radius, ring strength
uniform vec2 uCenter;
float hash(vec3 p){ p=fract(p*.1031); p+=dot(p,p.zyx+31.32); return fract((p.x+p.y)*p.z); }
void main(){
  vec2 q=(vT-uCenter)*vec2(1.7778,1.);
  float r=length(q*vec2(1.,1.9));
  // Shock ring: bends the picture slightly as it passes.
  float ring=exp(-pow((r-uOut.z)/.055,2.))*uOut.w;
  vec2 uv=vT-q/max(length(q),1e-3)*vec2(.5625,1.)*ring*.010;
  vec3 c=texture(uScene,uv).rgb;
  c+=texture(uBloom,uv).rgb*uFx.x;
  c+=texture(uShafts,vT).rgb*uFx.y;
  c+=ring*vec3(.004,.001,.012);
  // Anamorphic streak through the logo at the moment of impact.
  float s=exp(-abs(q.y)*150.)*exp(-abs(q.x)*3.0)+.10*exp(-abs(q.y)*24.)*exp(-abs(q.x)*3.4);
  c+=s*uFx.z*vec3(.75,.28,1.4);
  vec2 bg=(vT-vec2(.5,.60))*vec2(1.1,1.);
  c+=uFx.w*vec3(.0032,.0014,.0085)*exp(-dot(bg,bg)*3.2);
  // Soft shoulder, linear below .7 so the logo keeps its colours.
  vec3 x=max(c-.7,0.);
  c=min(c,.7)+.3*(1.-exp(-x/.3));
  c=mix(12.92*c,1.055*pow(max(c,1e-5),vec3(1./2.4))-.055,step(.0031308,c));
  // Triangular dither: dark violet gradients band badly on 8 bit panels.
  vec3 k=vec3(gl_FragCoord.xy,uOut.y);
  vec3 d=vec3(hash(k),hash(k+17.),hash(k+43.))+vec3(hash(k+71.),hash(k+97.),hash(k+131.))-1.;
  c=clamp(c+d/255.,0.,1.);
  o=vec4(c*uOut.x,uOut.x);
}
)";
