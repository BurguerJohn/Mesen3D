// Sunlit palette for the Millennial Fair. The light and the ink operate
// on the deformed 3D surface, including the arm joints and the cloth.
float4 festivalLight(int2 ip,float4 base,float4 dn,float3 p,float3 pigment,uint raw,
                     float pen,float ao,float visibility,float contact) {
    float3 n=dn.xyz;
    uint k=raw&31;
    bool actor=(raw&32)!=0;
    bool hero=(raw&64)!=0;
    bool iron=k==13||k==2||k==12;
    float3 V=eyeV.xyz;
    float L=dot(n,sun.xyz);
    float sky=saturate(n.z*.5+.5);
    float rim=pow(1-saturate(dot(V,n)),3);
    float3 key=normalize(float3(-.6,-.73,.86));
    float angle=dot(n,key);
    float3 reflected=reflect(-V,n);
    float3 color;
    if(actor) {
        float s=.49*angle+.35*L+.12*dot(n,V)+.215*visibility+.33*ao;
        float mid=smoothstep(.39,.47,s);
        float bright=smoothstep(.92,.99,s);
        float3 shade=float3(.42,.398,.54),paint=float3(1.43,1.32,1.29);
        if(k==10){shade=float3(.89,.64,.66);paint=float3(1.92,1.67,1.53);}
        if(k==11){shade=float3(.62,.36,.46);paint=float3(1.69,1.39,1.21);}
        color=pigment*(lerp(shade,paint,mid)+float3(.31,.28,.27)*bright)*(.69+.31*ao);
        color+=float3(.022,.017,.031)*(1-mid)+.013*ao;
        color+=pigment*rim*(k==11?.5:.32);
        if(iron){
            float hot=saturate(dot(normalize(V+sun.xyz),n));
            float stripe=reflected.z+reflected.x*.33;
            float band=smoothstep(.14,.21,stripe)*(1-smoothstep(.24,.49,stripe));
            float gloss=step(.968,hot)*.56+pow(hot,29)*.54;
            float bounced=step(.72,saturate(dot(n,normalize(V+float3(.48,.66,.09)))));
            color+=pigment*(.62*band+.57*rim+.16*bounced+.29*smoothstep(.29,.66,L));
            color+=float3(1,.9,.74)*(gloss+.031*rim)*ao;
            if(k==2)color+=float3(1,.91,.66)*(.27*band+.24*step(.82,stripe))*ao;
        }
        if(k==11)color+=.054*float3(1,.57,.08)*bright;
        if(k==15)color=pigment;
        if(k==16)color=2.37*pigment;
    }else{
        // Gather from the free space adjacent to the surface. This field
        // contains sky occlusion only. It is independent of the camera,
        // including the scenery just behind a character or outside the shot.
        float3 grid=(p+2.15*n+float3(0,0,1.31)-aoOrigin.xyz)*aoScale.xyz;
        float cover=skyDeficit.SampleLevel(bilinear,grid,0);
        float cavity=saturate((cover-.043)*1.63);
        ao=pow(abs(ao),1.18)*(1-.67*cavity);
        float dapple=noise(p.xy*.05+p.z*.01+float2(age*.061,age*.038));
        float d=visibility*(.81+.29*smoothstep(.34,.74,dapple));
        float exposure=(.48+.52*ao)*(.038+.962*d)*saturate(.26+1.04*L);
        float ambient=(.42+.58*sky)*(.04+.96*ao);
        float3 light=float3(.43,.535,.725)*ambient+float3(1.31,1.14,.82)*exposure;
        float value=smoothstep(.46,.52,exposure+.13*ambient);
        float3 wash=lerp(float3(.34,.384,.558),float3(1.48,1.37,1.19),value);
        color=pigment*lerp(light,wash,.23);
        color+=float3(.009,.014,.032)*(1-value);
        color*=lerp(float3(.01,.024,.09),1,contact);
        if(iron||k==21){
            float power=pow(saturate(dot(normalize(V+sun.xyz),n)),32);
            color+=float3(1,.85,.59)*(power+.3*step(.4,power))*d;
            color+=pigment*(.46*smoothstep(.23,.4,reflected.z)+rim*.36);
        }
        if(k==17){
            // Three scales of leaves. Highlights cluster on the sunny face.
            float2 q=(p.xy+float2(.37,.88)*p.z);
            float detail=noise(q*.41+age*.024);
            float fleck=noise(q*.94);
            float tone=.43*L+.25*d+.2*sky+.52*detail+.12*fleck;
            float glint=smoothstep(1.16,1.224,tone);
            float leaf=smoothstep(.63,.68,tone);
            color=pigment*(float3(.29,.39,.43)+leaf*float3(.58,.56,.38)+glint*float3(.62,.59,.43));
            color+=float3(.037,.059,.079)*(1-leaf)+float3(.21,.16,.039)*glint*step(.54,fleck);
            color*=.37+.68*ao;
            pen*=.55;
        }else if(k==22){
            float facing=smoothstep(.33,.49,L+.34*d);
            color=pigment*(float3(.47,.52,.62)+float3(.79,.73,.48)*facing)*(.61+.49*ao);
            color+=float3(.024,.033,.053)*(1-facing);
            pen*=.19;
        }else if(k==18){
            float2 q=p.xy;
            float moss=noise(q*.129)*.52+noise(q*.059)*.39+noise(q*.8)*.09;
            float patches=noise(q*float2(.35,.66));
            float dots=step(.781,noise(q*float2(1.42,1.14)));
            color*=.86+.32*moss;
            color+=float3(.068,.059,.018)*(smoothstep(.5,.73,moss)+dots*.63)*ao*contact;
            color+=float3(.025,.036,.019)*smoothstep(.38,.56,patches)*ao*contact;
            pen*=.14;
        }else if(k==8)pen*=.24;
        else if(k==19){
            float t=age*2;
            float ripple=sin(dot(p.xy,float2(.73,1.43))+noise(p.xy*.27+t*.23)*4+t);
            color=pigment*(1.12+.38*ripple);
            color+=float3(.64,.88,1)*smoothstep(.81,1,ripple)*smoothstep(.37,.69,noise(p.xy*.19-t*.13));
            color+=float3(.06,.16,.19)*rim;
            if(effect(CT_FOUNTAIN)){
                float2 v=p.xy-float2(0,128./.65);
                float r=length(v);
                float bowl=p.z<10?4.25:(p.z<27?21.72:31.52);
                float flat=(1-smoothstep(.05,.29,abs(p.z-bowl)))*saturate(n.z);
                // Fold the angle to the nearest outlet on each tier.
                float stepAngle=bowl>30?1.0471976:.78539816;
                float angle=atan2(v.y,v.x)-(bowl>30?.523599:(bowl>10?.39:0));
                float sector=round(angle/stepAngle);
                float a=angle-sector*stepAngle;
                float distance=length(float2(r*cos(a)-(bowl<10?17.35:(bowl<30?12.36:4.48)),r*sin(a)));
                float crest=cos(3.19*distance-age*9.3+sector*stepAngle*2);
                float rings=(1-smoothstep(.48,6.3,distance))*smoothstep(.42,.97,crest);
                float fall=p.z*1.76+age*23+dot(v,float2(.94,.31));
                float shimmer=smoothstep(.48,.99,sin(fall+.91*sin(fall*.57)));
                color*=lerp(.72+.43*shimmer,.92+.09*ripple,flat);
                color+=float3(.64,1.14,1.25)*lerp(.7*shimmer,rings,flat);
            }
            pen*=.21;
        }else if(k==20){
            color*=1.29;
            pen*=.81;
        }else if(k==15)color=pigment;
        else if(k==5||k==16)color=2.2*pigment;
        else if(k==6||k==1)pen*=.78;
        float far=smoothstep(52,279,eyeV.w-dn.w);
        color=lerp(color,float3(.43,.65,.713),far*.21);
        pen*=1-.61*far;
    }
    float bright=lamps[2].w;
    float bruise=lamps[1].w;
    float light=lamps[0].w;
    if(actor){
        float white=hero?bruise:bright;
        color=lerp(color,float3(3.36,2.48,1.28),white*.67);
        pen*=1-.39*white;
    }
    // The original changes to Gato's stage light only during the song.
    if(light>.001) {
        float3 q=p-lamps[0].xyz;
        float3 beam=normalize(float3(.41*sin(age*3.72),-.14,1));
        float3 off=q-beam*dot(beam,q);
        float3 ray=V-beam*dot(beam,V);
        float t=clamp(-dot(off,ray)/max(.01,dot(ray,ray)),0.,135.);
        float3 nearest=off+ray*t;
        float z=q.z+t*V.z;
        float vol=(1-smoothstep(22,26,length(nearest)+z*.041))*smoothstep(2,23,z)*smoothstep(1,26,t);
        float floorLight=1-smoothstep(24,30,length(q.xy));
        float spotlight=actor?(hero?.31:1.):floorLight;
        color*=lerp(1.,.236+1.21*spotlight,light);
        color+=light*(float3(.15,.07,.024)*spotlight+float3(.21,.115,.037)*vol);
        pen*=1-.42*vol*light;
    }
    return float4(color,pen);
}
