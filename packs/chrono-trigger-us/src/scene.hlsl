// Orthographic diorama. All shading and occlusion use the current 3D pose.
#include "room_effects.h"
#include "instance_flags.h"
cbuffer World : register(b0) {
    float4 rightV,upV,eyeV,lightU,lightV,sun;
    float span,age; uint effects; float day;
    float width,height,ss,shadowSize;
    float4 lamps[4];
    float4 aoOrigin, aoScale;
    float4 contacts[7];
    float quilt;
};
cbuffer Instance : register(b1) {
    uint jointBase;
    uint instanceFlags;
};
bool instanceHas(uint flag) { return (instanceFlags & flag) != 0; }
struct JointMatrix { float4 x, y, z; };
StructuredBuffer<JointMatrix> palette : register(t6);
bool effect(uint flag) { return (effects & flag) != 0; }
Texture2D<float4> baseMap:register(t0);
Texture2D<float4> normalMap:register(t1);
Texture2D<float> shadowMap:register(t2);
Texture2D<float4> hdrMap:register(t3);
Texture2D<float4> veilMap:register(t4);
Texture3D<float> skyDeficit:register(t5);
Texture2D<float4> diffuseAtlas:register(t7);
Texture2D<float4> controlAtlas:register(t8);
Texture2D<float2> finishMap:register(t9);
SamplerState bilinear:register(s0);
SamplerComparisonState pcf:register(s1);
SamplerState atlasFilter:register(s2);
SamplerState materialPoint:register(s3);

struct Vertex {
    float3 p:POSITION;
    float3 n:NORMAL;
    float3 uv:TEXCOORD0;
    float4 col:COLOR0;
    uint id:BLENDINDICES0;
    float2 surface:TEXCOORD1;
};
struct Varying {
    float4 pos:SV_Position;
    float4 normal:TEXCOORD0;
    float3 uv:TEXCOORD1;
    float4 col:COLOR0;
};
float3 mulJ(uint k,float4 p) {
    JointMatrix bone=palette[jointBase+k];
    return float3(dot(bone.x,p),dot(bone.y,p),dot(bone.z,p));
}
float3 sunSpace(float3 p) {
    if(effect(CT_OUTDOOR))p-=lamps[3].xyz;
    return float3(dot(lightU.xyz,p)*2,dot(lightV.xyz,p)*2,-dot(sun.xyz,p))/sun.w+float3(0,0,.5);
}
float bulge(float2 p) {
    float2 d=(p-float2(40,-8.1))/float2(10.4,19.);
    return quilt*6.92*exp(-dot(d,d))*(1-smoothstep(12.,16.,abs(p.x-40)));
}
float3 shape(Vertex a) {
    if(instanceHas(CT_STAGE)&&!effect(CT_OUTDOOR)&&a.id==51) return a.p+float3(0,0,bulge(a.p.xy));
    float3 p=mulJ(a.id&255,float4(a.p,1));
    if(a.id>255)p=lerp(p,mulJ(a.id>>8,float4(a.p,1)),a.uv.z);
    if(instanceHas(CT_STAGE)&&effect(CT_OUTDOOR)&&a.id==0){
        uint k=(uint)round(a.col.a*255);
        if(k==17||k==22) {
            float front=dot(a.uv,eyeV.xyz)-eyeV.w;
            float d=max(42.,span*.32);
            p.z-=124.*smoothstep(d,d+22.,front);
            p.xy+=.34*sin(p.z*.16+age*2+p.xy*.12);
            if(k==22)p.x+=.19*sin(age*3.1+p.x*.46+p.z*.4);
        }else if(k==8){
            float breeze=sin(dot(p.xy,float2(.43,.23))+age*3.7);
            p.x+=smoothstep(.064,1.59,p.z)*breeze*.17;
        }else if(k==19&&effect(CT_FOUNTAIN)){
            float2 d=p.xy-float2(0,128./.65);
            float spout=smoothstep(39,46,p.z);
            p.xy+=spout*float2(.41*sin(age*4.2),.32*cos(age*3.72));
            p.z+=spout*(.86*sin(age*5.3)+.32*sin(age*8.1+d.x));
            float spray=smoothstep(4.2,5.4,p.z)*(1-smoothstep(6.7,10.,p.z));
            p.xy+=spray*.32*sin(age*7.6+d*2.16);
        }else if(k==20 && effect(CT_FESTIVAL) && a.uv.z==1){
            float d=abs(p.x-a.uv.x);
            float wave=age*6.2-.47*d+.024*a.uv.y+.17*a.uv.x;
            float flutter=saturate(d/16.)*(1+.28*sin(2.4*age+p.y*.036));
            p.y+=flutter*(2.97*sin(wave)+.64*sin(1.91*wave+p.z*.12));
            p.x+=flutter*.59*cos(wave);
            p.z+=flutter*(1.44*cos(wave)+.62*sin(wave*1.73));
        }else if(k==20){
            p.x+=.53*sin(age*3.7+p.z*.07+p.x*.33);
            p.y+=.94*sin(age*4+p.x*.44+p.z*.071);
        }else if(k==21&&effect(CT_FESTIVAL)){
            float wave=age*2.27+a.uv.x*.04+a.uv.y*.033;
            float tether=smoothstep(0,31,p.z-a.uv.z);
            p.x+=tether*(2.48*sin(wave)+1.18*cos(wave*1.62));
            p.y+=tether*.81*sin(wave*1.47);
            p.z+=tether*(.92*cos(wave+.08*p.x)+.42*sin(wave*2.49));
        }else if(k==21){
            p.x+=.78*sin(age*2.4+.013*p.y);
            p.z+=.65*cos(age*2.3+.021*p.x);
        }
    }
    return p;
}
struct SunVertex {
    float4 pos:SV_Position;
    float2 uv:TEXCOORD0;
};
SunVertex SunVS(Vertex a) {
    SunVertex result;
    result.pos=float4(sunSpace(shape(a)),1);
    result.uv=a.surface;
    return result;
}
void CutoutPS(SunVertex a) {
    clip(diffuseAtlas.Sample(atlasFilter,a.uv).a-.5);
}
Varying SceneVS(Vertex a) {
    Varying o;
    float3 p=shape(a);
    float3 n=mulJ(a.id&255,float4(a.n,0));
    if(a.id>255)n=lerp(n,mulJ(a.id>>8,float4(a.n,0)),a.uv.z);
    n=normalize(n);
    if(instanceHas(CT_STAGE)&&!effect(CT_OUTDOOR)&&a.id==51){
        float2 k=float2(.17,0);
        float2 grad=float2(bulge(p.xy+k)-bulge(p.xy-k),bulge(p.xy+k.yx)-bulge(p.xy-k.yx))/.34;
        n=normalize(n-float3(n.z*grad,0));
    }
    float z=dot(p,eyeV.xyz);
    o.pos=float4((dot(rightV.xyz,p)-rightV.w)*2/span,(dot(upV.xyz,p)-upV.w)*2*width/height/span,
        .5-(z-eyeV.w)/600,1);
    o.normal=float4(n,z);
    o.uv=instanceHas(CT_TEXTURED) ? float3(a.surface,0) : (a.id>255 ? a.p : a.uv);
    o.col=a.col;
    if(instanceHas(CT_LIVING)) o.col.a+=32./255.;
    if(instanceHas(CT_HERO)) o.col.a+=64./255.;
    return o;
}
float hash(float2 x) {
    float3 a=frac(x.xyx*float3(.1031,.1030,.0973));a+=dot(a,a.yzx+33.33);
    return frac((a.x+a.y)*a.z);
}
float noise(float2 p) {
    float2 f=frac(p);f=f*f*(3-2*f);float2 v=floor(p);
    return lerp(lerp(hash(v),hash(v+float2(1,0)),f.x),lerp(hash(v+float2(0,1)),hash(v+1),f.x),f.y);
}
// The existing deferred pass stores pigment as sRGB bytes. Hardware filtered
// the atlas in linear space. Re-encode only when crossing this boundary.
float3 pigmentSRGB(float3 linearColor) {
    float3 hi = 1.055 * pow(saturate(linearColor),1./2.4) - .055;
    return lerp(12.92 * linearColor,hi,step(.0031308,linearColor));
}
float4 paintedColor(Varying a, out float2 finish) {
    finish=float2(1,1);
    float4 result=a.col;
    [branch] if(instanceHas(CT_TEXTURED)) {
        float4 texel=diffuseAtlas.Sample(atlasFilter,a.uv.xy);
        if(instanceHas(CT_CUTOUT)) clip(texel.a-.5);
        result.rgb*=pigmentSRGB(texel.rgb);
        if(instanceHas(CT_MASKED)) {
            float3 data=controlAtlas.SampleLevel(materialPoint,a.uv.xy,0).rgb;
            uint kind=(uint)round(data.r*255);
            uint flags=(uint)round(result.a*255);
            if(kind!=0) flags=(flags&96)|kind;
            result.a=(flags|128)/255.;
            finish=data.gb;
        }
    }
    return result;
}
struct GBuffer { float4 albedo:SV_Target0; float4 normals:SV_Target1; float2 finish:SV_Target2; };
GBuffer ScenePS(Varying a) {
    GBuffer b;
    a.col=paintedColor(a,b.finish);
    float3 n=normalize(a.normal.xyz);
    if (dot(n,eyeV.xyz)<0)n=-n;
    float3 p=a.uv;
    uint kind=(uint)round(a.col.a*255)&31;
    float3 ink=a.col.rgb;
    if(instanceHas(CT_TEXTURED)) {
        // UV details already include surface grain and seams.
        b.albedo=a.col;
        b.normals=float4(n,a.normal.w);
        return b;
    } else if(kind==1) {
        float2 q=float2(p.x,p.y+.78*p.z);
        float grain=noise(q*float2(.06,.3))+.26*noise(q*float2(.19,.88));
        q.y+=.65*grain+.11*sin(q.x*.23);
        float wave=sin(5*q.y+grain*6)*.5+.5;
        float fine=noise(q*float2(.16,2.7));
        ink=lerp(ink,ink.ggg*float3(1.55,1.2,.98)+float3(.05,.068,.052),.60);
        ink*=.888+.144*grain+.149*(fine-.5)-.19*pow(wave,14)*smoothstep(.18,.74,fine);
        ink+=float3(.017,.016,.009)*sin(2.4*q.y);
    } else if(kind==4||kind==7||kind==9) {
        float2 q=(p.xy+p.z*float2(.17,.96));
        float weave=sin(q.x*18.)*sin(q.y*18.);
        ink*=.985+.038*noise(q*3.3)+.012*weave;
    } else if(kind==6) {
        float2 q=p.xy+p.z*float2(.64,1.15);
        ink*=.943+.066*noise(q*.17)+.035*noise(q*1.5);
    } else if(kind==2)ink*=.978+.046*noise(p.xy*4+p.z);
    b.albedo=float4(ink,a.col.a);
    b.normals=float4(n,a.normal.w);return b;
}
struct Screen { float4 pos:SV_Position;float2 uv:TEXCOORD; };
// Transparent ink for distant foreground obstructions (sitting-room wall,
// banisters). The blanket, the ground and other characters stay opaque.
float4 VeilPS(Varying a):SV_Target {
    float2 unused;
    a.col=paintedColor(a,unused);
    int3 px=int3(a.pos.xy,0);
    float4 obstacle=normalMap.Load(px);
    uint layer=(uint)round(baseMap.Load(px).a*255);
    uint actor=(uint)round(a.col.a*255);
    if((layer&32)!=0||dot(obstacle.xyz,obstacle.xyz)<.4)return 0;
    if(!effect(CT_OUTDOOR)&&(actor&64)!=0 && quilt>.016)return 0;
    float separation=obstacle.w-a.normal.w;
    float weight=smoothstep(5.,18.,separation)*((actor&64)!=0?.78:.53);
    float3 n=normalize(a.normal.xyz);
    float value=dot(n,normalize(float3(-.55,-.68,.62)));
    float3 paint=a.col.rgb*lerp(.71,1.11,smoothstep(.16,.25,value));
    if((actor&31)==15)paint=a.col.rgb;
    if((actor&31)==16)paint=1;
    paint*=lerp(float3(.64,.67,.87),float3(1,1,1),day);
    return float4(paint,weight);
}
Screen ScreenVS(uint id:SV_VertexID) {
    Screen v;v.uv=float2((id<<1)&2,id&2);
    v.pos=float4(v.uv*float2(2,-2)+float2(-1,1),0,1);return v;
}
float3 position(float2 uv,float z) {
    return rightV.xyz*((uv.x-.5)*span+rightV.w)+upV.xyz*((.5-uv.y)*span*height/width+upV.w)+eyeV.xyz*z;
}
float occ(int2 center,float3 p,float3 n,float angle) {
    float2 v=float2(cos(angle),sin(angle));
    float sum=0;
    [unroll] for(int i=0;i<22;i++) {
        float t=(i+.4)/22;
        float2 delta=round((.36+12*t*t)*v*(width/span));
        v=float2(v.x*(-.7374)-v.y*.6755,v.x*.6755+v.y*(-.7374));
        float4 q=normalMap.Load(int3(center+(int2)delta,0));
        float3 d=rightV.xyz*(delta.x*span/width)-upV.xyz*(delta.y*span/width)+eyeV.xyz*(q.w-dot(p,eyeV.xyz));
        float dist2=dot(d,d);
        float horizon=max(0,dot(d,n)-.05)*rsqrt(.05+dist2);
        sum+=dot(q.xyz,q.xyz)>.2 ? horizon*saturate(1-dist2/290) : 0;
    }
    return max(.16,exp2(-.213*sum));
}
float shadow(float3 p,float3 n,float angle) {
    float3 q=sunSpace(p+n*.14);
    q.xy=q.xy*float2(.5,-.5)+.5;
    float2 v=float2(cos(angle),sin(angle));
    float s=0;
    [unroll] for(int i=0;i<20;i++){
        float2 offset=v*sqrt((i+.5)/20.)*6.4/shadowSize;
        s+=shadowMap.SampleCmpLevelZero(pcf,q.xy+offset,q.z-.00054);
        v=float2(-.7374*v.x-.6755*v.y,.6755*v.x-.7374*v.y);
    }
    return s/20;
}
float footShade(float3 p,int k,float2 rad,float dz) {
    float3 d=p-contacts[k].xyz;
    float2 u=d.xy/rad;
    return exp2(-1.18*dot(u,u)-dz*abs(d.z));
}
float outdoorContact(float3 p,float3 n){
    {
        // Both toe contacts are skinned. The broader lobe follows the
        // center of mass and survives the small jumps at the end of a step.
        float a=.43*footShade(p,0,float2(10.7,9.3),.24);
        a+=.52*footShade(p,3,float2(3.26,3.91),.87);
        a+=.52*footShade(p,4,float2(3.26,3.91),.87);
        if(effect(CT_SPOTLIGHT)){
            a+=.46*footShade(p,1,float2(19.6,15.1),.19);
            a+=.54*footShade(p,5,float2(6.93,8.75),.61);
            a+=.54*footShade(p,6,float2(6.93,8.75),.61);
        }
        return 1-min(.84,a)*smoothstep(.2,.86,n.z);
    }
}
float groundShadow(float3 p,float3 n){
    // A contact penumbra under each animated actor, including the steps.
    float sum=0;
    [unroll]for(int i=0;i<3;i++){
        float3 d=p-contacts[i].xyz;
        float2 r=(d.xy-float2(.53,.46))*(i==2?float2(.20,.165):float2(.147,.196));
        sum+=exp2(-1.65*dot(r,r)-.45*abs(d.z));
    }
    return 1-saturate(sum*.49)*saturate(n.z);
}
float shafts(float3 p, float3 V) {
    // The bright window projects a lightly diffused trapezoid into the room.
    float3 lamp=lamps[0].xyz;
    float nearWindow=saturate((lamp.y-p.y+24)*.04)*saturate(1.1-(lamp.y-p.y)*.008);
    float extent=effect(CT_WIDE_WINDOW)?21:10.5;
    float light=0;
    [unroll]for(int i=0;i<7;i++){
        float3 at=p+V*(4+7.8*i);
        float d=lamp.y-at.y;
        float2 q=at.xz+float2(.41,.58)*d-lamp.xz;
        float2 size=float2(extent,19)+max(0,d)*.052;
        float2 k=1-smoothstep(size*.51,size+5.3,abs(q));
        light+=k.x*k.y*saturate((d+1)*.21)*saturate(1.33-d*.0153);
    }
    return day*nearWindow*light*.143;
}
float pane(float3 p) {
    float delta=lamps[0].y-p.y;
    float2 glass=float2(p.x+delta*.515,p.z+delta*.46)-lamps[0].xz;
    float2 size=effect(CT_WIDE_WINDOW)?float2(17,17):float2(7.6,14);
    size+=max(0,delta)*(effect(CT_WIDE_WINDOW)?float2(.152,.068):float2(.062,.054));
    float sm=max(.29,delta*.041);
    float2 window=1-smoothstep(size-sm,size+sm,abs(glass));
    float bar=smoothstep(.41,1.4+sm,abs(glass.x))*smoothstep(.38,.9+sm,abs(abs(glass.y)-size.y*.33));
    return window.x*window.y*(.44+.56*bar)*step(0,delta);
}
// Interrupted pen strokes in the occlusion contours and sharp folds. Measure
// the distance to each tangent plane, so the floor stays clear at low angles.
float contour(int2 ip,float4 dn,float4 base,uint k,bool living) {
    float px=span/width;
    float far=smoothstep(80,270,span);
    float pen=0;
    const int2 dirs[8]={int2(1,0),int2(0,1),int2(-1,0),int2(0,-1),
        int2(1,1),int2(-1,-1),int2(1,-1),int2(-1,1)};
    int size=ss>1.5&&living&&span<155?2:1;
    [unroll]for(int i=0;i<8;i++){
        int2 stepv=dirs[i]*(i<4?size:1);
        float4 q=normalMap.Load(int3(ip+stepv,0));
        float4 bg=baseMap.Load(int3(ip+stepv,0));
        uint type2=(uint)round(bg.a*255);
        uint m=type2&31;
        bool away=dot(q.xyz,q.xyz)<.5;
        bool change=(((type2&32)!=0)!=living);
        float z=dn.w-q.w;
        float3 d=px*(rightV.xyz*stepv.x-upV.xyz*stepv.y)-eyeV.xyz*z;
        float nd=dot(q.xyz,dn.xyz);
        float crease=(1-smoothstep(.36,.79,nd));
        float slant=min(abs(dot(d,dn.xyz)),abs(dot(d,q.xyz)));
        float cut=smoothstep(.076+px*.66,.265+px*1.66,slant);
        cut=max(cut,smoothstep(.22+px*1.1,.63+px*3.4,abs(z)));
        float chroma=length(base.rgb-bg.rgb);
        float seam=smoothstep(.12,.56,chroma)*((k==m)?.32:.61);
        float fold=crease*(living?.77:.65)*(k==m?.88:1.);
        float stroke=max(fold,max(cut,seam));
        if(living&&(k==15||m==15||k==16||m==16))stroke=cut*.7;
        if(living&&k==10&&m==10)stroke*=smoothstep(.34,.79,abs(z));
        if(k==5||k==14)stroke*=.54;
        stroke*=z>0?.97:.83;
        if(away||change)stroke=1;
        pen=max(pen,stroke*(i<4?1:.64));
    }
    return min(1,pen*(living?lerp(1.13,.94,far):lerp(.87,.69,far)));
}
#include "exterior.hlsli"
float4 LightPS(Screen a):SV_Target {
    int2 ip=(int2)a.pos.xy;
    float4 dn=normalMap.Load(int3(ip,0));
    float3 n=dn.xyz;
    float2 uv=a.uv;
    if(dot(n,n)<.05) {
        float2 xy=uv-.5;float r=length(xy*float2(.94,1.));
        float3 paper=float3(1.72,1.53,1.21);
        float3 bg=lerp(float3(.085,.12,.216),paper,day);
        bg*=1-.28*exp(-dot((xy-float2(0,.29))*float2(2.85,6.),(xy-float2(0,.29))*float2(2.85,6.)));
        bg*=.95+noise(uv*14)*.083;
        return float4(bg,0);
    }
    float4 base=baseMap.Load(int3(ip,0));
    uint raw=(uint)round(base.a*255);
    bool living=(raw&32)!=0;
    uint k=raw&31;
    float linework=contour(ip,dn,base,k,living);
    float3 pigment=pow(abs(base.rgb),2.2);
    float3 p=position(uv,dn.w);
    float3 V=eyeV.xyz;
    float ang=6.28318*frac(52.982*frac(dot(a.pos.xy,float2(.06711056,.00583715))));
    float ao=occ(ip,p,n,ang);
    float contact=effect(CT_OUTDOOR)?outdoorContact(p,n):groundShadow(p,n);
    float ndl=dot(n,sun.xyz);
    float visibility=shadow(p,n,ang);
    [branch] if((raw & 128)!=0) {
        float2 finish=finishMap.Load(int3(ip,0));
        linework*=finish.y;
        float gloss=1-finish.x;
        float hot=saturate(dot(n,normalize(V+sun.xyz)));
        pigment+=float3(1,.94,.84)*visibility*gloss*gloss*pow(hot,lerp(10,72,gloss))*.48;
    }
    if(effect(CT_OUTDOOR))return festivalLight(ip,base,dn,p,pigment,raw,linework,ao,visibility,contact);
    float sky=.5+.5*n.z;
    float3 ambient=lerp(float3(.32,.19,.18),float3(.44,.57,.84),sky);
    ambient+=max(0,dot(n,normalize(float3(.83,-.3,.31))))*float3(.29,.28,.30);
    float3 key=float3(1.15,.96,.72)*(.13+.87*visibility)*saturate(.82*ndl+.18);
    float windowLight=day*pane(p)*saturate(dot(n,normalize(float3(.515,1,.46))));
    float3 sunbeam=windowLight*float3(4.04,3.68,2.46);
    float3 lit=ambient*ao+key*lerp(.3,1,ao)+sunbeam*ao;
    float3 spec=0;
    float glossy=k==2||k==3||k==12||k==13;
    float exponent=glossy?62:(k==4?8:24);
    float3 tint=k==2?pigment*1.7:(glossy?.56:(k==11?.135:(k==4?.014:.044)));
    float rim=pow(1-saturate(dot(n,V)),3.0);
    spec+=pow(saturate(dot(n,normalize(V+sun.xyz))),exponent)*visibility*tint;
    spec+=.11*rim*saturate(n.z+.35)*float3(.7,.8,1);
    if(k==2||k==12){
        float3 reflected=reflect(-V,n);
        spec+=pigment*(.9*smoothstep(.18,.61,reflected.z)+.25*rim);
        lit*=.70;
    }
    [unroll] for (int j=0;j<4;j++) {
        float3 L=lamps[j].xyz-p;
        float d=dot(L,L)+1;
        L*=rsqrt(d);
        float3 col=j==0?float3(1,.72,.38):float3(1,.49,.18);
        float light=lamps[j].w/(d+(j==0?340:53));
        float3 glow=light*col;
        lit+=glow*(.28+.72*saturate(dot(n,L)))*ao;
        spec+=pow(saturate(dot(n,normalize(V+L))),exponent)*glow*tint;
    }
    float3 color=(pigment*lit+spec*ao)*contact;
    if(k==5||k==14)color+=pigment*(k==5?3.26:6.3);
    if(k==8||k==10)color+=pigment*float3(.19,.105,.075)*ao;
    if(k==11)color+=pigment*rim*.34;
    if(k==12)color+=float3(.04,.1,.14)*smoothstep(.1,.9,n.z+uv.y);
    // A warm wash over two shadow shapes. Ink and the whites of the eyes
    // keep their value, even under the fringe and the folded headband.
    float facing=dot(n,normalize(float3(-.55,-.68,.62)));
    if(living) {
        float h=facing*.74+ndl*.19+.32*ao+.16*visibility;
        float tone=smoothstep(.27,.318,h);
        float glow=smoothstep(.85,.94,h);
        float3 mid=float3(1.32,1.27,1.30);
        float3 dark=float3(.53,.46,.61);
        if(k==10){dark=float3(.86,.64,.68);mid=float3(1.78,1.54,1.38);}
        if(k==11){dark=float3(.61,.38,.56);mid=float3(1.64,1.29,1.16);}
        float3 dye=lerp(dark,mid,tone)+glow*float3(.26,.28,.21);
        color=pigment*dye*(.76+.24*ao)+.024*float3(.74,.63,.98)*(1-tone);
        color+=float3(.013,.015,.02)*ao;
        if(k==11)color+=.046*float3(1,.53,.08)*glow;
        if(k==2)color+=.69*step(.85,facing)*float3(1,.86,.44);
        if(k==15)color=pigment;
        if(k==16)color=2.12*pigment;
    }else{
        float mask=ao*(.68+.32*visibility)*(.68+sky*.32);
        float plate=smoothstep(.36,.41,mask);
        float3 wash=pigment*lerp(float3(.49,.41,.54),float3(1.26,1.29,1.27),plate);
        color=lerp(color,wash,(k==5||k==14)?.04:.32);
        color+=float3(.016,.016,.027)*(1-plate);
        color+=windowLight*float3(.36,.31,.17)*ao*contact;
        if(k==15)color=pigment;
        if(k==16)color=2.08*pigment;
    }
    float3 evening=lerp(float3(.345,.414,.76),float3(.99,1,1.07),day);
    if(k!=14)color*=evening;
    float scatter=shafts(p,V);
    color+=float3(.154,.132,.076)*scatter*(living?.071:.95);
    if(k==1||k==6) {
        float3 fromWindow=lamps[0].xyz-p;
        float angle=saturate(dot(n,normalize(fromWindow)));
        color+=day*float3(.32,.216,.109)*angle*ao*exp2(-dot(fromWindow,fromWindow)*.00031);
    }
    return float4(color,linework);
}
float3 film(float3 hdr) {
    float3 x=max(hdr,0);
    x=x*(1+x*.102)/(1+.744*x);
    return pow(saturate(x),1/2.2);
}
float3 fetch(float2 uv) {return hdrMap.SampleLevel(bilinear,uv,0).rgb;}
float4 FilmPS(Screen a):SV_Target {
    float2 texel=1/float2(width,height);
    float2 uv=a.uv;
    float4 source=hdrMap.SampleLevel(bilinear,uv,0);
    float stroke=source.a;
    float3 c=source.rgb;
    float3 u=fetch(uv-texel*float2(0,1)),d=fetch(uv+texel*float2(0,1));
    float3 l=fetch(uv-texel*float2(1,0)),r=fetch(uv+texel*float2(1,0));
    float3 lum=float3(.23,.66,.11);
    float2 edge=float2(dot(d-u,lum),dot(l-r,lum));
    float len=length(edge);
    edge/=len+.001;
    float3 along=(fetch(uv+edge*texel*.62)+fetch(uv-edge*texel*.62))*.5;
    c=lerp(c,along,saturate(len*4)*.46);
    float3 neighborhood=(u+l+r+d)*.25;
    c=lerp(c,neighborhood,.14);
    float blur=0;
    // A shallow and deliberately wide focus range, measured on the same
    // 3D camera axis as the G-buffer. Both combatants stay in focus as
    // they move. Dialogue, markers, gauges and FX are composited later.
    [branch] if(effect(CT_OUTDOOR) && lightU.w>0) {
        int2 pix=int2(uv*float2(width,height));
        float depth=normalMap.Load(int3(pix,0)).w;
        float hero=dot(eyeV.xyz,lamps[1].xyz+float3(0,0,21));
        float boss=effect(CT_SPOTLIGHT)?dot(eyeV.xyz,lamps[0].xyz+float3(0,0,30)):hero;
        float far=max(0,min(hero,boss)-depth-16.4);
        float near=max(0,depth-max(hero,boss)-18.7);
        float coc=max(smoothstep(0,122,far),.79*smoothstep(0,111,near));
        float radius=2.46*coc*clamp(185/span,.74,1.16);
        uint material=(uint)round(baseMap.Load(int3(pix,0)).a*255.);
        if((material&32)!=0)radius=0;
        [branch] if(radius>.11) {
            float4 sum=float4(c,stroke)*1.5;
            float weight=1.5;
            [unroll]for(int j=0;j<12;j++){
                float t=2.399963*j;
                float2 delta=float2(cos(t),sin(t))*sqrt((j+.53)/12.)*radius;
                float2 sampleUV=uv+delta*ss*texel;
                float z=normalMap.Load(int3(int2(sampleUV*float2(width,height)),0)).w;
                // A distant pixel must not import a nearer silhouette.
                float w=1-smoothstep(9,29,z-depth);
                sum+=hdrMap.SampleLevel(bilinear,sampleUV,0)*w;
                weight+=w;
            }
            blur=smoothstep(.11,.83,radius);
            float4 soft=sum/weight;
            c=lerp(c,soft.rgb,blur);
            stroke=lerp(stroke,soft.a,blur);
        }
    }
    float3 bloom=0;
    [unroll] for(int i=0;i<12;i++){
        float t=2.39996*i;
        float2 dir=float2(cos(t),sin(t))*texel*ss;
        bloom+=max(0,fetch(uv+dir*(2.+i*1.4))-1.12);
    }
    c+=.015*bloom;
    float3 result=film(c);
    result=lerp(dot(result,lum).xxx,result,1.07);

    float grain=hash(a.pos.xy)-.5;
    float wash=noise(a.pos.xy*.035)-.5;
    float fiber=noise(a.pos.xy*.345)-.5;
    float3 ink=min(result*.39,float3(.106,.067,.105)+.043*result);
    result=lerp(result,ink,saturate(stroke*(1.08+.12*wash+.11*fiber)));
    float4 under=veilMap.SampleLevel(bilinear,uv,0);
    if(under.a>.01){
        float silhouette=0;
        [unroll]for(int h=0;h<4;h++){
            float2 offset=float2((h<2)?(2*h-1):0,(h>=2)?(2*h-5):0);
            float4 other=veilMap.SampleLevel(bilinear,uv+offset*texel*ss,0);
            silhouette=max(silhouette,saturate(under.a-other.a)+.44*length(under.rgb-other.rgb));
        }
        result=lerp(result,lerp(under.rgb,float3(.13,.06,.13),saturate(silhouette)),under.a);
    }
    float v=dot(uv-.5,uv-.5);
    result*=1.04-.245*v;
    result+=(.035*grain+.033*wash+.031*fiber)*(.46+dot(result,lum)*.61)*(1-.23*blur);
    return float4(result,1);
}

// Compiled into the dev views only. The player's film pass is untouched.
float4 NormalsPS(Screen a):SV_Target {
    float3 n=normalMap.Load(int3(a.uv*float2(width,height),0)).xyz;
    return float4(dot(n,n)<.4 ? float3(.04,.065,.10) : n*.5+.5,1);
}
float4 DepthPS(Screen a):SV_Target {
    float4 sample=normalMap.Load(int3(a.uv*float2(width,height),0));
    float depth=dot(sample.xyz,sample.xyz)<.4 ? 0 : saturate(.5+(sample.w-eyeV.w)/600);
    return float4(depth.xxx,1);
}
