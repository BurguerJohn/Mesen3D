// The camera is an oblique orthographic projection. The Z origin is the
// first branch. At Y=0 one Blender unit projects to exactly one SNES pixel.
cbuffer View : register(b0){
    float2 camera; float dip,clock;
    float2 pixel; float shadowPixel,fade;
    float interior,dof,scale,frame;
    float2 feet;float stage,scrollY;
};
struct Joint {float4 x,y,z,p;};
StructuredBuffer<Joint> bones : register(t0);
Texture2D<float> shadows : register(t1);
Texture2D<float4> paint : register(t2);
Texture2D<float4> geometry : register(t3);
SamplerState linearClamp : register(s0);
SamplerComparisonState pcf : register(s1);
static const float3 sunlight=float3(-.46,-.48,.7475);
static const float3 paper=float3(1,.954,.819);

struct Vertex {
    float3 p:POSITION;
    float4 n:NORMAL;
    float4 c:COLOR;
    uint4 info:TEXCOORD0;
    uint instance:TEXCOORD1;
};
struct Fragment {
    float4 p:SV_POSITION;
    float3 world:TEXCOORD0;
    float3 n:TEXCOORD1;
    float4 c:COLOR;
    nointerpolation uint2 style:TEXCOORD2;
};
struct Screen {float4 p:SV_POSITION;float2 uv:TEXCOORD0;};
struct Output {float4 paint:SV_TARGET0;float4 info:SV_TARGET1;};
float hash(float2 p){
    float3 q=frac(p.xyx*float3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return frac((q.x+q.y)*q.z);
}
float noise(float2 p){
    float2 i=floor(p),u=frac(p);
    u=u*u*(3-2*u);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),u.x),lerp(hash(i+float2(0,1)),hash(i+1),u.x),u.y);
}
float3 worldPos(Vertex v,Joint j){
    float3 p=j.p.xyz+v.p.x*j.x.xyz+v.p.y*j.y.xyz+v.p.z*j.z.xyz;
    float sway=v.info.z*(1./255);
    float phase=clock*1.6+p.x*.048+p.z*.039+p.y*.042;
    p+=sway*float3(1.03*sin(phase)+.42*sin(phase*2.6),.39*cos(phase),.64*sin(phase*1.74+.6));
    if(v.info.x==13){
        p.z+=.74*sin(p.x*.185+clock*3.27+p.y*.112)+.46*sin(p.x*.071-clock*2.63-p.y*.351);
    }
    return p;
}
float3 sunPos(float3 p){
    float3 r=p-float3(camera.x,0,camera.y);
    return float3((r.xz-sunlight.xz/sunlight.y*r.y)/float2(438,-458)+.5,.28+r.y/590);
}
float4 ShadowVS(Vertex v):SV_POSITION{
    Joint j=bones[v.instance+v.info.y];
    float3 p=worldPos(v,j);
    float3 q=sunPos(p);
    if(j.p.w==5||j.p.w==6||j.p.w==4)q.z=2;
    return float4(q.xy*float2(2,-2)+float2(-1,1),q.z,1);
}
Fragment WorldVS(Vertex v){
    Joint j=bones[v.instance+v.info.y];
    Fragment o;
    float3 p=worldPos(v,j);
    o.n=j.x.xyz*v.n.x/max(1.e-5,dot(j.x.xyz,j.x.xyz))
       +j.y.xyz*v.n.y/max(1.e-5,dot(j.y.xyz,j.y.xyz))
       +j.z.xyz*v.n.z/max(1.e-5,dot(j.z.xyz,j.z.xyz));
    o.world=p;
    o.c=float4(v.c.rgb*float3(j.x.w,j.y.w,j.z.w),v.c.a);
    o.style=uint2(v.info.x,uint(j.p.w));
    float2 projected=p.xz-camera+float2(0,p.y*dip+1);
    o.p=float4(projected/float2(128,112),.196+(p.y-(p.z-camera.y)*dip)/950,1);
    // During the stun window Mickey can run straight through the boss.
    // Keep the player in front of the snout without moving his shadow.
    if(stage==4&&j.p.w==1)o.p.z-=.061;
    return o;
}
Screen ScreenVS(uint i:SV_VertexID){
    Screen o;
    o.uv=float2((i<<1)&2,i&2);
    o.p=float4(o.uv*float2(2,-2)+float2(-1,1),.9999,1);
    return o;
}
float3 horizon(float h){
    float3 day=lerp(float3(.234,.355,.821),float3(.443,.695,.997),smoothstep(-.3,.65,h));
    return lerp(day,float3(1,.876,.786),smoothstep(.51,1.15,h));
}
Output SkyPS(Screen v){
    float2 uv=v.uv;
    float2 s=uv+float2(camera.x,-camera.y)*.00068;
    float3 c=horizon(uv.y-(camera.y-64)*.00097);
    if(stage>=2) {
        c=horizon(.08+uv.y*.79);
        c=lerp(c,lerp(float3(.266,.438,.871),float3(.99,.843,.626),uv.y),smoothstep(1280,2010,scrollY));
    }
    float d=length((s-float2(.24,.016))*float2(1.14,1));
    c+=float3(.61,.38,.15)*exp(-2.64*d);
    float cloud=noise(s*float2(4,16)+clock*.013)+.41*noise(s*float2(12,39)+clock*.045);
    c+=.125*float3(1,.94,.97)*smoothstep(.84,1.4,cloud);
    Output o;
    o.paint=float4(c,1);
    o.info=float4(630,0,0,0);
    return o;
}
float shade(float3 world,float3 n){
    float3 uv=sunPos(world+n*.28);
    if(any(uv.xy<=.002)||any(uv.xy>=.998))return 1;
    float z=uv.z-.00063;
    float4 s=0;
    s.x=shadows.SampleCmpLevelZero(pcf,uv.xy+float2(-1.15,-.54)*shadowPixel,z);
    s.y=shadows.SampleCmpLevelZero(pcf,uv.xy+float2(1.15,.54)*shadowPixel,z);
    s.z=shadows.SampleCmpLevelZero(pcf,uv.xy+float2(.54,-1.15)*shadowPixel,z);
    s.w=shadows.SampleCmpLevelZero(pcf,uv.xy+float2(-.54,1.15)*shadowPixel,z);
    return dot(s,.25);
}
Output PaintPS(Fragment v) {
    float3 p=v.world;
    uint mat=v.style.x;
    uint kind=v.style.y;
    float3 normal=normalize(v.n+float3(0,-.00001,0));
    float3 eye=normalize(float3(0,-1,dip));
    if(dot(normal,eye)<0)normal=-normal;
    float ndl=dot(normal,sunlight);
    float facing=saturate(dot(normal,eye));
    float3 base=v.c.rgb;
    float occ=v.c.a;
    float sun=kind==5?1:shade(p,normal);
    float key=smoothstep(-.32,.31,ndl)*(.60+.40*saturate(ndl));
    float toon=smoothstep(.07,.20,ndl)*.56+.44*smoothstep(-.65,1.1,ndl);
    float actor=(kind==1||kind==2||kind==3);
    float value=lerp(key,toon,actor*.64)*(.24+.76*sun);
    float3 ambient=lerp(float3(.58,.54,.715),float3(.83,.86,.98),normal.z*.5+.5);
    ambient+=float3(.068,.017,-.031)*saturate(-normal.z);
    float3 light=lerp(ambient,float3(1.143,1.071,.988),value);
    if(kind==7)light=lerp(light,float3(1.16,.926,.77),.23+.16*normal.z);
    if(actor)light=lerp(light,float3(1.11,1.076,1.075),.23);
    float3 color=base*light*occ;
    float facingRim=pow(1-facing,3);
    float edge=facingRim*smoothstep(-.57,.41,normal.z-.37*normal.x);
    float nh=saturate(dot(normal,normalize(sunlight+eye)));
    float shine=mat==1?.062:mat==2?.085:mat==3?.54:mat==4?.50:mat==8?.084:mat==12?.83:.031;
    float exponent=mat==1?17:mat==3?73:mat==4?48:mat==12?59:32;
    float spec=pow(nh,exponent)*shine*(.4+.6*sun);
    if(mat==12||mat==4){
        float reflectY=normal.z*2*facing-dip;
        color*=.7+.5*smoothstep(-.12,.23,reflectY);
        color+=.34*paper*pow(abs(sin(reflectY*4+.38)),7);
    }
    if(mat==8){
        color+=float3(.21,.156,.015)*pow(saturate(ndl),2)*sun;
        color*=float3(.913,.977,1.024);
        color+=float3(.055,.16,.12)*saturate(-ndl)*occ;
    }
    if(mat==1)color+=float3(.069,.078,.135)*pow(1-facing,1.8);
    color+=spec*paper+edge*float3(.258,.192,.102)*(.53+.47*sun);
    if(mat==10){
        color=lerp(float3(.495,.53,.822),float3(1,.98,.975),saturate(normal.z*.58+.54+ndl*.32))*base*occ;
        color+=edge*.143;
    }
    if(mat==13){
        // Different frequencies for the little wind ripples and the current.
        float h=(stage==3?544:-1532)-p.z;
        float2 uv=p.xy+float2(h*.47,h*.63);
        float2 wave=uv*float2(.041,.152)+float2(.352,-.163)*clock;
        float depth=saturate(h*.034);
        float t=noise(wave)+.48*noise(wave*2.8-clock*.46);
        float glint=smoothstep(.875,.93,t);
        float flashes=smoothstep(1.17,1.29,t);
        float edge=saturate(1-abs(h-.3)*.26);
        float3 a=lerp(float3(.037,.303,.662),float3(.14,.77,.853),t*.83);
        float3 b=lerp(float3(.036,.317,.646),float3(.063,.181,.506),depth);
        if(p.y>65){
            color=lerp(float3(.052,.264,.552),float3(.308,.756,.966),t*.44)+.08*glint;
            color+=float3(.006,.043,.072)*noise(float2(p.x*.11,p.z*.143+clock*.52));
        }else{
            color=lerp(a,b,smoothstep(.19,6.,h));
            color+=float3(.08,.15,.15)*noise(float2(.06*p.x,.17*h)-clock*.28);
            color+=glint*.31*(1-depth)+flashes*.33+smoothstep(.2,1,edge)*t*.07;
            color+=float3(.089,.161,.212)*exp(-abs(h)*.15);
            color+=float3(.078,.142,.123)*smoothstep(.5,1.06,noise(uv*float2(.15,.059)-clock*.29)+.14*sin(p.x*.18+h*.16));
            if(h>2)color*=.82+.18*smoothstep(0,15,min(p.x-2736,2848-p.x));
        }
    }
    if(mat==5||mat==6)color=base*lerp(.92,1.045,value);
    if(stage==3&&mat!=13) {
        float h=544-p.z;
        float wet=smoothstep(-1.22,1.21,h);
        float2 deck=p.xz*float2(.116,.258);
        float illum=noise(deck+float2(clock*.41,clock*.67));
        illum+=noise(deck.yx*1.5+float2(-clock*.542,clock*.79));
        float glimmer=1-smoothstep(.012,.14,abs(illum-1));
        float3 wash=color*float3(.53,.92,1.13)+float3(.064,.134,.192);
        wash+=float3(.19,.34,.29)*glimmer*(actor?.24:.58);
        wash=lerp(wash,float3(.047,.339,.573),saturate(h*.006)*(actor?.41:.96));
        color=lerp(color,wash,wet*(actor?.79:1.));
    }
    // Preserve the drawn value groups on the small player model.
    // Cool reflected light on the upper arc, ink stays dark on the face.
    if(kind==1){
        if(mat==1){
            float grazing=smoothstep(.47,.95,1-facing);
            float arc=smoothstep(-.43,.84,normal.z-.38*normal.x);
            color=base*(.8+.26*sun)+float3(.046,.056,.096)*arc*arc;
            color+=float3(.145,.155,.238)*grazing*arc+.36*spec;
        }
        if(mat==5)color=base*(.89+.09*key);
        if(mat==6)color=lerp(base,color,.31);
        if(mat==2){
            float fadeBack=smoothstep(-1,5,p.y);
            color*=lerp(1,float3(.79,.81,.906),fadeBack);
            color=lerp(color,base*(.852+.199*toon),.24);
        }
    }
    if(kind==2) {
        // Leave the small pupils and mouth outlines dark under backlights.
        // Keep coloured metal and satin distinct on the caps and shells.
        if(mat==5)color=base*(.87+.11*toon);
        if(mat==6)color=lerp(base,color,.26);
        if(mat==1||mat==2||mat==3||mat==4) {
            float3 keyColor=lerp(float3(.62,.56,.76),float3(1.09,1.04,1.),toon*sun);
            float finish=mat==3||mat==4?.30:.44;
            color=lerp(color,base*keyColor,finish);
        }
    }
    if(mat==7)color=base;
    if(kind==0||kind==7||kind==3){
        float height=feet.y-p.z;
        float width=6.+clamp(height*.21,0.,13.);
        float2 diff=(p.xy-float2(feet.x+height*.15,0))/float2(width*1.27,width*.76);
        color*=1-.53*exp(-dot(diff,diff))*smoothstep(-6.5,-1,height)*(1-smoothstep(3,42,height));
    }
    float haze=smoothstep(19,294,p.y);
    if(kind==5)haze=max(haze,.31);
    if((stage>=3||stage==2&&scrollY>1420)&&p.y>70)haze*=.47;
    float3 distant=lerp(float3(.384,.562,.92),float3(.911,.863,1),saturate(v.p.y*pixel.y));
    if(mat==10){
        float top=saturate(.67+normal.z*.35+ndl*.17);
        color=lerp(float3(.52,.56,.87),color,top);
        haze*=.46;
    }
    if(kind==5&&mat!=10)haze+=.16;
    color=lerp(color,distant,haze*.87);
    Output o;
    o.paint=float4(color,1);
    o.info=float4(p.y,normal.x,normal.z,float(kind)+mat/32.);
    return o;
}

// A thin silhouette is traced outside the moving characters only. This
// keeps tiny expressions legible without outlining every triangle.
float luminance(float3 c){return dot(c,float3(.245,.631,.124));}
float4 FinishPS(Screen v):SV_TARGET{
    float2 uv=v.uv;
    float4 center=geometry.Load(int3(uv/pixel,0));
    float depth=center.x;
    int kind=int(center.w);
    bool actor=kind>=1&&kind<=3;
    float3 rgb=paint.SampleLevel(linearClamp,uv,0).rgb;
    float3 soft=rgb;
    float3 bloom=0;
    float edge=0,ao=0,inside=0;
    float blur=dof*(smoothstep(48,228,depth)*4.33+smoothstep(33,94,-depth)*2.42);
    float2 delta=float2(1./256,1./224);
    float radius=scale>3?.44:.48;
    float2 dir=float2(.966,.259);
    float total=1;
    [unroll]for(int i=0;i<8;i++){
        float2 dp=delta*dir;
        float2 at=uv+dp*radius;
        float4 side=geometry.Load(int3(clamp(at,pixel,1-pixel)/pixel,0));
        int k=int(side.w);
        float dz=depth-side.x;
        if(k>=1&&k<=3){
            if(k!=kind&&dz>0)edge+=1;
            if(k==kind&&dz>3.9)inside+=.55;
        }
        if(!actor&&dz>8&&side.x<28&&k==0)inside+=.32;
        float2 at2=clamp(uv+dp*(1.4+(i%3)*1.32),pixel,1-pixel);
        float4 sample2=geometry.Load(int3(at2/pixel,0));
        float difference=depth-sample2.x;
        float kappa=dot(center.yz,dir*float2(1,-1));
        ao+=smoothstep(.4,3.6,difference)*(1-smoothstep(3.,13.,difference))*saturate(.8+kappa);
        float2 at3=clamp(uv+dp*max(.12,blur/scale)*(.48+.24*(i%3)),pixel,1-pixel);
        float dz3=geometry.Load(int3(at3/pixel,0)).x-depth;
        float weight=dz3< -15?0:1;
        soft+=paint.SampleLevel(linearClamp,at3,0).rgb*weight;
        total+=weight;
        float3 glow=paint.SampleLevel(linearClamp,uv+dp*(2.1+(i%4)*2.06),0).rgb;
        bloom+=glow*smoothstep(.84,1,luminance(glow));
        dir=mul(float2x2(.70710678,-.70710678,.70710678,.70710678),dir);
    }
    rgb=lerp(rgb,soft/total,saturate(.22+blur*.77));
    rgb*=1-saturate(ao/6)*float3(.26,.285,.214);
    float3 ink=float3(.063,.047,.129);
    rgb=lerp(rgb,ink,.96*saturate(edge*.34)+.40*saturate(inside*.3)*(edge==0));
    float2 coord=uv-.5;
    rgb+=bloom*float3(.017,.014,.011)*(actor?.34:.83);
    float sun=uv.x+.45*uv.y+camera.x*.0007;
    float rays=noise(float2(sun*10,clock*.062))+.43*noise(float2(sun*29,clock*.094));
    rgb+=paper*pow(saturate(rays-.44),2)*.138*pow(saturate(1-uv.y),1.55)*(actor?.28:1);
    if(stage==2&&scrollY<1220){
        float2 wpos=float2(camera.x-128,scrollY)+uv*float2(256,224);
        float billow=noise(wpos*.028-clock*.31)+noise(wpos*.083+clock*.14)*.24;
        float y=wpos.y+billow*69;
        float fog=smoothstep(562,689,y)*(1-smoothstep(878,1020,y));
        rgb=lerp(rgb,float3(.978,.968,1),fog*(actor?.143:(depth<28?.29:.72))*(.67+.37*billow));
    }
    if(stage==3){
        float2 world=uv*float2(256,224)+float2(camera.x-128,scrollY);
        float wave=sin(.21*world.x-3.66*clock)*.67+.46*sin(.077*world.x+clock*2.21);
        float depthY=world.y-143.8-wave;
        float cover=smoothstep(-13,-2,depth);
        float foam=1-smoothstep(.22,1.46,abs(depthY));
        float shimmer=noise(float2(world.x*.15+clock*.67,world.y*.37-clock*.46));
        float band=smoothstep(-.1,4.,depthY)*exp(-.038*max(0,depthY));
        rgb=lerp(rgb,float3(.97,.993,1),cover*foam*(.41+shimmer*.61));
        rgb+=cover*band*float3(.027,.18,.224)*(.74+.51*shimmer);
        rgb+=cover*band*smoothstep(.73,.9,shimmer)*float3(.44,.43,.31);
        float glare=world.x*.069+world.y*.021+clock*.33;
        rgb+=.052*float3(.5,.94,1.)*smoothstep(-.1,32,depthY)*pow(.5+.5*sin(glare),5);
    }
    rgb=lerp(luminance(rgb).xxx,rgb,1.065);
    rgb=saturate((rgb-.46)*1.04+.46);
    rgb*=1-.125*dot(coord,coord);
    return float4(rgb*fade,1);
}

struct Glyph {float4 area,source,tint;};
StructuredBuffer<Glyph> lettering : register(t4);
Texture2D<float4> atlas : register(t5);
struct Letter {float4 p:SV_POSITION;float2 uv:TEXCOORD;float4 tint:COLOR;};
Letter HudVS(uint id:SV_VertexID,uint item:SV_InstanceID){
    Glyph g=lettering[item];
    float2 c=float2(id&1,id>>1);
    float2 xy=g.area.xy+c*g.area.zw;
    Letter o;
    o.p=float4(xy/float2(128,-112)+float2(-1,1),0,1);
    o.uv=g.source.xy+c*g.source.zw;
    o.tint=g.tint;
    return o;
}
float4 HudPS(Letter v):SV_TARGET{
    return atlas.SampleLevel(linearClamp,v.uv,0)*v.tint*float4(fade,fade,fade,1);
}
