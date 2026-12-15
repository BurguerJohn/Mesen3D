#pragma once
// Vector strokes for the fair. A frame is a single dynamic triangle batch,
// composited after the scene but underneath the untouched SNES windows.
struct P2 {
    float x,y;
    P2 operator+(P2 p)const{return {x+p.x,y+p.y};}
    P2 operator-(P2 p)const{return {x-p.x,y-p.y};}
    P2 operator*(float v)const{return {x*v,y*v};}
    P2 normal()const{return {-y,x};}
};
inline P2 ray(float a){return {cosf(a),sinf(a)};}
inline P2 linear(P2 a,P2 b,float t){return a+(b-a)*t;}
struct Mark {P2 p;uint32_t color;float depth;};
static_assert(sizeof(Mark)==16);
struct Ink {
    static constexpr float pi=3.14159265f;
    static constexpr uint32_t dark=0x261728,cream=0xffecb5,amber=0xffaf36,jade=0x63e8dd;
    vector<Mark> batch;
    Constants* camera=nullptr;
    static constexpr float overlayDepth=1.e6f;
    float layer=overlayDepth;
    P2 anchor(V p) {
        layer=dot(camera->eye.xyz,p);
        return project(p);
    }
    P2 project(V p)const {
        auto& c=*camera;
        return {512.f+(dot(c.side.xyz,p)-c.side.w)*1024/c.span,448.f-(dot(c.up.xyz,p)-c.up.w)*1024/c.span};
    }
    void vertex(P2 p,unsigned col,float a) {
        uint32_t rgba=((col>>16)&255)|(col&0xff00)|((col&255)<<16)|(unsigned(sat(a)*255+.5f)<<24);
        batch.push_back({{p.x/512.f-1,1-p.y/448.f},rgba,layer});
    }
    void tri(P2 a,P2 b,P2 d,unsigned c,float alpha=1) {
        vertex(a,c,alpha);vertex(b,c,alpha);vertex(d,c,alpha);
    }
    void quad(P2 a,P2 b,P2 d,P2 e,unsigned c,float alpha=1) {
        tri(a,b,d,c,alpha);tri(a,d,e,c,alpha);
    }
    void rect(float x,float y,float w,float h,unsigned c,float alpha=1) {
        quad({x,y},{x+w,y},{x+w,y+h},{x,y+h},c,alpha);
    }
    void disc(P2 p,float rx,float ry,unsigned c,float a=1,float taper=0,int sides=18) {
        if(a<=.002f || rx<=0 || ry<=0)return;
        P2 s={rx,0};
        for(int j=1;j<=sides;++j) {
            P2 v=ray(2*pi*j/sides);
            v.x*=rx;v.y*=ry;
            vertex(p,c,a);vertex(p+s,c,a*(1-taper));vertex(p+v,c,a*(1-taper));s=v;
        }
    }
    void dot2(P2 p,float r,unsigned c,float a) { disc(p,r,r,c,a,0,10); }
    void line(P2 p,P2 q,float w,unsigned c,float a=1,bool caps=true){
        P2 d=q-p;
        float inv=w*.5f/sqrtf(d.x*d.x+d.y*d.y+.0001f);
        P2 v=d.normal()*inv;
        quad(p+v,p-v,q-v,q+v,c,a);
        if(caps){dot2(p,w*.5f,c,a);dot2(q,w*.5f,c,a);}
    }
    void ring(P2 p,float rx,float ry,float w,unsigned c,float a=1,
              float start=0,float end=2*pi,int n=44) {
        if(a<.001f)return;
        P2 prev{},prev2{};
        for(int j=0;j<=n;++j) {
            P2 s=ray(mix(start,end,float(j)/n));
            P2 t={s.x*rx,s.y*ry};
            P2 v=p+t,u=v-s*w;
            if(j)quad(prev,prev2,u,v,c,a);
            prev=v;prev2=u;
        }
    }
    void star(P2 p,float r,float a,unsigned c,float opacity,float inner=.31f,int k=4){
        P2 last=p+ray(a)*r;
        for(int i=1;i<=2*k;++i){
            P2 next=p+ray(a+i*pi/k)*r*((i&1)?inner:1.f);
            tri(p,last,next,c,opacity);last=next;
        }
    }
    // Hand-lettered numerals, kept independent of installed system fonts.
    void glyph(char letter,P2 p,float size,float weight,unsigned c,float a,float lean=0){
        const char* path="";
        switch(letter){
            case '0':path="206082876929070220";break;
            case '1':path="124049 1969";break;
            case '2':path="02102060818284081989";break;
            case '3':path="01206081836434648487692907";break;
            case '4':path="696050060686";break;
            case '5':path="80000424648587691908";break;
            case '6':path="7060200207296987846404";break;
            case '7':path="00808139";break;
            case '8':path="24648381602001032404072969878464";break;
            case '9':path="0919698782602001032585";break;
            case 'G':path="81702002072969878444";break;
            case 'A':path="09205079 1666";break;
            case 'T':path="0080 4049";break;
            case 'O':path="206082876929070220";break;
            case 'H':path="0009 0484 8089";break;
            case 'P':path="09006081836404";break;
            case '/':path="0970";break;
            case '!':path="4045 4849";break;
            case '+':path="4148 1474";break;
        }
        P2 last{};bool start=true;
        while(*path) {
            if(*path==' '){++path;start=true;continue;}
            float u=float(*path++-'0'),v=float(*path++-'0');
            P2 next=p+P2{(u+lean*(8.5f-v))*.078f*size,v*size/9.f};
            if(!start)line(last,next,weight*size,c,a);
            start=false;last=next;
        }
    }
    void label(const string& message,P2 p,float size,unsigned c,float a=1,float lean=0,float w=.159f) {
        float shift=size*.95f;
        for(char ch:message){
            glyph(ch,p,size,w,c,a,lean);p.x+=shift;
        }
    }
    void paw(P2 p,float s,unsigned c) {
        disc(p+P2{0,4*s},9.23f*s,7.46f*s,c);
        for(float k:{-1.f,1.f}){
            disc(p+P2{k*10*s,-4*s},3.42f*s,4.26f*s,c);
            disc(p+P2{k*3.85f*s,-10.31f*s},3.11f*s,4.05f*s,c);
        }
    }
};
