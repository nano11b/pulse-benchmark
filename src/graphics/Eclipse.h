#pragma once

// Keep shader source in the executable. No file access or external assets.
namespace orbit {
static const char eclipse[] = R"HLSL(
cbuffer View : register(b0) {
    float time, width, height, quality;
};
Texture2D<float4> grain : register(t0);
SamplerState wrapLinear : register(s0);
static const float3 ice = float3(.028, .78, 1.3);
static const float3 amber = float3(1.4, .44, .085);
static const float3 center = float3(0, 1.93, 0);

float4 vs(uint v:SV_VertexID):SV_Position {
    return float4(v == 1 ? 3 : -1, v == 2 ? 3 : -1, 0, 1);
}

float2 turn(float2 p, float a) {
    float c = cos(a), s = sin(a);
    return float2(c*p.x-s*p.y, s*p.x+c*p.y);
}
float noiseAt(float2 p) {
    return grain.SampleLevel(wrapLinear, p/128., 0).x;
}
float angle(float y, float x) {
    float v = x / max(1e-8, length(float2(y,x)));
    return (y < 0. ? -1. : 1.) * acos(clamp(v,-1.,1.));
}
float3 keyLight() {
    return normalize(float3(-.8+.38*sin(time*.35),.8,-.48+.23*cos(time*.51)));
}
float3 sky(float3 d) {
    float3 axis = normalize(float3(-.94,.32,1));
    float sun = saturate(dot(d, axis));
    float2 st = float2(angle(d.z,d.x), d.y);
    float nebula = noiseAt(st*5 + time*.036)*.60 + noiseAt(st*17)*.29 + noiseAt(st*61)*.11;
    float3 c = lerp(float3(.068,.22,.36), float3(.003,.006,.025),
                    smoothstep(-.05,.42,d.y+nebula*.14));
    c += float3(.07,.045,.17) * smoothstep(.45,.85,nebula);
    c += float3(.91,.35,.23) * (pow(sun,11)*.24+pow(sun,48)*.45);
    float2 stars = st * 150;
    float spot = saturate(1.-length(frac(stars)-.5)*4);
    c += step(.979,noiseAt(floor(stars)+.5))*spot*smoothstep(.05,.24,d.y);
    return c;
}

// Polar grooves cut into the edges of three independently precessing bands.
// Return distance, material and local angle so shading uses the same rotation.
float3 band(float3 p, float radius, float halfWidth, float material) {
    float2 crossSection = abs(float2(length(p.xy)-radius, p.z))-float2(.036,halfWidth);
    float edge = length(max(crossSection,0))+min(max(crossSection.x,crossSection.y),0)-.012;
    return float3(edge,material,angle(p.x,p.y));
}
float3 model(float3 p) {
    float3 best = float3(length(p)-.635,0,0);
    float3 q = p;
    q.xz = turn(q.xz,time*.61+.55);
    q.yz = turn(q.yz,.52);
    float3 m = band(q,.93,.058,1);
    if (m.x < best.x) best = m;
    q = p;
    q.xy = turn(q.xy,-.78-time*.45);
    q.yz = turn(q.yz,1.23);
    m = band(q,1.285,.088,2);
    if (m.x < best.x) best = m;
    q = p;
    q.xz = turn(q.xz,-.40-time*.39);
    q.yz = turn(q.yz,-.34);
    m = band(q,1.614,.045,3);
    if (m.x < best.x) best = m;
    q.xy = turn(q.xy,time*.75);
    float satellite = length(float3(abs(q.x)-1.614, q.yz))-.117;
    if (satellite < best.x) best = float3(satellite,4,0);
    return best;
}
float3 normalAt(float3 p) {
    float2 e = float2(.0015,-.0015);
    return normalize(e.xyy*model(p+e.xyy).x + e.yyx*model(p+e.yyx).x +
                     e.yxy*model(p+e.yxy).x + e.xxx*model(p+e.xxx).x);
}
float3 shade(float3 p, float3 ray, float3 m) {
    float3 n = normalAt(p);
    float3 l = keyLight();
    float3 reflected = reflect(ray,n);
    float facing = saturate(dot(n,-ray));
    float rim = pow(1.-facing,3);
    float3 metal = m.y==2 ? float3(.92,.47,.21) : float3(.39,.59,.72);
    float3 fresnel = lerp(metal,1,rim);
    float ao = saturate(model(p+n*.105).x/.105);
    float3 c = fresnel*(.034+sky(reflected)*.91+.28*saturate(dot(n,l)));
    c += float3(2.3,1.65,1.08)*pow(saturate(dot(reflected,l)),55);
    c *= .3+.7*ao;
    if (m.y<.5) {
        float field = noiseAt(p.xy*5 + p.z*3 + time*.2);
        c = c*.13 + (.15+field)*ice*(.05+rim*4)
            + amber*pow(1.-facing,8)*7;
    } else if (m.y==4) {
        c += amber*(.63+rim*2.8);
    } else {
        float3 accent = m.y==2 ? amber : ice;
        float phase = m.z*9.0 + time*(m.y==2 ? -1.8 : 1.1);
        float inlay = step(.77,cos(phase)) + .48*step(.86,cos(phase*8));
        float internalLight = saturate(dot(n,normalize(-p)));
        c += accent*(.1 + .32*inlay + .75*internalLight + rim*.4);
    }
    return c;
}

float3 trace(float3 eye, float3 ray, float limit, int maxSteps, out bool hit) {
    hit = false;
    float3 relative = eye-center;
    float projection = dot(relative,ray);
    float h = projection*projection-dot(relative,relative)+3.24;

    float t = max(0.,-projection-sqrt(max(h,0.)));
    float farLimit = h<0 ? -1. : min(limit,-projection+sqrt(max(h,0.)));
    float glow = 0;
    float3 m = 0;
    [loop] for (int i=0; i<maxSteps && t<=farLimit; ++i) {
        float3 p = relative + t*ray;
        m = model(p);
        glow += .00007/(.003+m.x*m.x);
        if (m.x<.00125) {
            hit = true;
            break;
        }
        t += m.x;
    }
    float3 color = 0.;
    if (hit) color = shade(relative+t*ray,ray,m)+ice*.32*glow;
    else color = sky(ray)+ice*glow*.45;
    return color;
}
float shadowAt(float3 p) {
    float occlusion = 1.;
    float t = .06;
    float3 l = keyLight();
    [loop] for (int i=0; i<12 && t<5.; ++i) {
        float distance = model(p-center+t*l).x;
        occlusion = min(occlusion,6*distance/t);
        if (distance<.01) break;
        t += distance;
    }
    return saturate(occlusion);
}
float3 render(float2 uv) {
    float a = .56*sin(time*.37);
    float3 eye = float3(5.65*sin(a),2.08+.61*cos(time*.43),-5.65*cos(a));
    float3 forward = normalize(float3(0,1.66,0)-eye);
    float3 right = normalize(cross(float3(0,1,0),forward));
    float3 ray = normalize(2.25*forward + uv.x*right + uv.y*cross(forward,right));
    bool hit;
    float plane = ray.y<-.001 ? -eye.y/ray.y : 1000.;
    float3 c = trace(eye,ray,plane,quality==1 ? 48 : (quality==2 ? 96 : 72),hit);
    if (!hit && plane<46.) {
        float3 p = eye+plane*ray;
        float radius = length(p.xz);
        float2 g = abs(frac(p.xz*.65+.5)-.5);
        float footprint = plane*1.15/min(width,height);
        float2 gridWidth = float2(footprint,footprint*min(4.,plane*.37));
        float2 lines = (1.-smoothstep(0.,.008+gridWidth,g)) * .012/(.012+gridWidth);
        float grid = max(lines.x,lines.y);
        float rings = .20*exp(-110*abs(radius-2.29))+exp(-85*abs(radius-2.38));
        float3 reflected = reflect(ray,float3(0,1,0));
        bool mirror;
        float3 surface = sky(reflected)*.3;
        if (quality!=1) {
            float3 bounce = trace(p,reflected,20.,quality==2 ? 70 : 42,mirror);
            surface = bounce*float3(.24,.33,.44);
        }
        float shadow = quality==1 || radius>7 ? 1. : shadowAt(p);
        surface += (.08+.22*shadow)*ice*grid*exp(-plane*.083);
        surface += amber*rings*.86 + float3(.032,.072,.11)*shadow*exp(-radius*.32);
        surface += ice*.24*exp(-radius*1.21);
        c = lerp(surface,c,smoothstep(9.,37.,plane));
    }
    return c;
}
float4 ps(float4 pixel:SV_Position):SV_Target {
    float2 uv = (2*pixel.xy-float2(width,height))/min(width,height);
    uv.y = -uv.y;
    float2 offset = quality==2 ? float2(.49,-.49)/min(width,height) : 0.;
    float3 c = render(uv-offset);
    if (quality==2) c = .5*(c+render(uv+offset));
    c *= 1.17/(1.+.095*dot(uv,uv));
    float3 film = saturate(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14));
    return float4(pow(film,1./2.2),1);
}

// A second pipeline draws deterministic glints as instanced additive quads.
struct Glint {float4 pos:SV_Position; float2 uv:TEXCOORD; float3 color:COLOR;};
Glint particleVS(uint v:SV_VertexID, uint id:SV_InstanceID) {
    Glint o;
    float3 s = frac(float(id+1)*float3(.6180339,.7548777,.4301597));
    float2 xy = s.xy*2-1;
    xy.y = frac(s.y+time*(.008+s.z*.019))*2-1;
    xy.x += .027*sin(time*.9+id);
    float fade = smoothstep(.5,.95,length(xy*float2(width,height)/min(width,height)));
    float2 corner = float2(v==1 || v==4 || v==5 ? 1 : -1,v==2 || v==3 || v==5 ? 1 : -1);
    float radius = 1.5+5*s.z*s.z;
    o.pos = float4(xy+corner*radius/float2(width,height),0.,1.);
    o.uv = corner;
    o.color = lerp(ice,amber,step(.8,s.x))*fade*(.15+.10*sin(time*2+id))*(quality==2 ? .45 : 1.);
    return o;
}
float4 particlePS(Glint i):SV_Target {
    float falloff = saturate(1.-dot(i.uv,i.uv));
    return float4(i.color*falloff*falloff,0);
}
)HLSL";
} // namespace orbit
