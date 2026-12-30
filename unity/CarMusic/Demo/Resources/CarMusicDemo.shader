// One colour with a fixed light from above. In Resources, so a build always has it; no LightMode tag, so URP draws it too
Shader "Silent Corner/Car Music Demo"
{
    Properties { _Color ("Color", Color) = (1, 1, 1, 1) }
    SubShader
    {
        Tags { "RenderType" = "Opaque" }
        Pass
        {
            CGPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #include "UnityCG.cginc"

            fixed4 _Color;

            struct v2f
            {
                float4 position : SV_POSITION;
                fixed light : TEXCOORD0;
            };

            v2f vert(float4 vertex : POSITION, float3 normal : NORMAL)
            {
                v2f o;
                o.position = UnityObjectToClipPos(vertex);
                float3 n = UnityObjectToWorldNormal(normal);
                o.light = 0.55 + 0.45 * saturate(dot(n, normalize(float3(-0.4, 0.8, -0.45))));
                return o;
            }

            fixed4 frag(v2f i) : SV_Target
            {
                return fixed4(_Color.rgb * i.light, 1);
            }
            ENDCG
        }
    }
}
