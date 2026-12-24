sampler s : register(s0);
struct V { float4 p : POSITION; float2 t : TEXCOORD0; float4 c : COLOR0; };

V vs(float2 p : POSITION, float2 t : TEXCOORD0, float4 c : COLOR0) {
    V o;
    o.p = float4(p.x / 640 - 1, 1 - p.y / 360, 0, 1);
    o.t = t;
    o.c = c;
    return o;
}

float4 ps(V i) : COLOR0 {
    return float4(i.c.rgb, i.c.a * tex2D(s, i.t).r);
}
