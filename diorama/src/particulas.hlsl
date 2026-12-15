Texture2D<float4> normalMap:register(t1);
struct Mark {
    float2 pos:POSITION;
    float4 color:COLOR0;
    float depth:TEXCOORD0;
};
struct Pixel {
    float4 pos:SV_Position;
    float4 col:COLOR0;
    float depth:TEXCOORD0;
};
Pixel TrailVS(Mark m) {
    Pixel q;
    q.pos=float4(m.pos,0,1);q.col=m.color;q.depth=m.depth;
    return q;
}
float4 TrailPS(Pixel q):SV_Target {
    // Battle marks stay on top. World particles can pass behind geometry.
    if(q.depth<500000.){
        uint w,h;
        normalMap.GetDimensions(w,h);
        float4 surface=normalMap.Load(int3(q.pos.xy*float2(w,h)/float2(1024.,896.),0));
        if(dot(surface.xyz,surface.xyz)>.2)clip(q.depth-surface.w+.22);
    }
    return q.col;
}
