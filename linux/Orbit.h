static const char *fragment=R"GLSL(#version 430
uniform float clockTime;
uniform vec2 size;
out vec4 color;
#define saturate(x) clamp(x,0.,1.)
vec2 twist(vec2 p,float a){float c=cos(a),s=sin(a);return vec2(p.x*c-p.y*s,p.x*s+p.y*c);}
vec2 objectAt(vec3 p){
 p.y-=1.88;
 vec2 best=vec2(length(p)-.52,1.);
 vec3 q=p;
 q.xz=twist(q.xz,clockTime*.54);q.yz=twist(q.yz,.45);
 float d=length(vec2(length(q.xy)-.98,q.z))-.073;
 if(d<best.x)best=vec2(d,2.);
 q=p;q.xy=twist(q.xy,-clockTime*.39);q.yz=twist(q.yz,1.06);
 d=length(vec2(length(q.xy)-1.31,q.z))-.052;
 if(d<best.x)best=vec2(d,3.);
 q=p;q.xz=twist(q.xz,-clockTime*.32);q.yz=twist(q.yz,-.32);
 d=length(vec2(length(q.xy)-1.66,q.z))-.038;
 if(d<best.x)best=vec2(d,4.);
 return best;
}
vec3 normalAt(vec3 p){
 vec2 h=vec2(.001,0);
 return normalize(vec3(objectAt(p+h.xyy).x-objectAt(p-h.xyy).x,
 objectAt(p+h.yxy).x-objectAt(p-h.yxy).x,objectAt(p+h.yyx).x-objectAt(p-h.yyx).x));
}
vec3 sky(vec3 d){
 vec3 sun=normalize(vec3(-.6,.19,1));
 float glow=saturate(dot(d,sun));
 vec3 c=mix(vec3(.68,.23,.24),vec3(.014,.019,.065),saturate(d.y*3+.08));
 c+=vec3(1,.56,.21)*(pow(glow,25)*.65+smoothstep(.992,.993,glow)*2.8);
 vec2 p=floor(d.xy*530);
 c+=step(.9983,fract(sin(dot(p,vec2(127.1,311.7)))*43758.54))*saturate(d.y*3);
 return c;
}
vec3 trace(vec3 origin,vec3 ray,float limit,out bool hit){
 hit=false;
 float t=max(0.,length(origin-vec3(0,1.88,0))-1.78);
 float lightSum=0;
 for(int i=0;i<78;i++){
 if(t>limit||t>20)break;
 vec3 p=origin+t*ray;
 vec2 m=objectAt(p);
 lightSum+=.00016/(.004+m.x*m.x);
 if(m.x<.001){hit=true;
 vec3 n=normalAt(p);
 vec3 l=normalize(vec3(-.6,.8,-.4));
 vec3 base=m.y<1.5?vec3(1,.21,.034):m.y<2.5?vec3(.18,.95,.79):m.y<3.5?vec3(.99,.48,.14):vec3(.45,.42,1.);
 float rim=pow(1.-saturate(dot(-ray,n)),2.8);
 vec3 r=reflect(ray,n);
 vec3 c=base*(.13+.82*saturate(dot(n,l))+rim*1.45)+.47*sky(r)+pow(saturate(dot(r,l)),46)*1.8;
 if(m.y<1.5)c+=vec3(1.6,.55,.07)*(.8+.25*sin(41.*p.y+clockTime*4.));
 return c+lightSum*base*.52;
 }
 t+=m.x;
 }
 return sky(ray)+vec3(.29,.67,.95)*lightSum*.36;
}
void main(){
 vec2 uv=(2.*gl_FragCoord.xy-size)/size.y;
 float a=.66*sin(clockTime*.43);
 vec3 eye=vec3(5.3*sin(a),1.65+.6*cos(clockTime*.7),-5.3*cos(a));
 vec3 f=normalize(vec3(0,1.67,0)-eye),r=normalize(cross(vec3(0,1,0),f)),up=cross(f,r);
 vec3 d=normalize(f*1.62+uv.x*r+uv.y*up);
 float t=d.y<-.001?-eye.y/d.y:1000;
 bool hit,mirror;vec3 c=trace(eye,d,t,hit);
 if(!hit&&t<46.){
 vec3 p=eye+t*d;
 vec2 g=abs(fract(p.xz*.64+.5)-.5);
 float grid=1.-smoothstep(.001,.006+t*.0004,min(g.x,g.y));
 vec3 surface=trace(p,reflect(d,vec3(0,1,0)),20,mirror)*vec3(.3,.39,.58);
 surface+=vec3(.09,.62,.57)*grid*exp(-t*.12)+vec3(.17,.042,.02)*exp(-length(p.xz));
 c=mix(surface,c,smoothstep(14.,46.,t));
 }
 c*=1.-.12*dot(uv,uv);
 color=vec4(pow(saturate(c/(1.+c)),vec3(1./2.2)),1);
}
)GLSL";
