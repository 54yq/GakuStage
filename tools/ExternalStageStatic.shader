Shader "GakuMotion/ExternalStageStatic"
{
    Properties
    {
        _MainTex ("Stage texture", 2D) = "white" {}
        _DepthWrite ("Depth write", Float) = 1
        _StageAmbientRow ("Ambient track", Float) = 0
        _StageAmbientTimeline ("Stage ambient timeline", 2D) = "white" {}
        _StageGrade ("Stage grade", Color) = (1, 1, 1, 0)
        _StageSkip ("Replaced geometry", Float) = 0
        _StageGround ("Receive contact shadow", Float) = 0
        _StageAwningPalette ("Storefront awning palette", Float) = 0
        _Cutoff ("Alpha cutoff", Range(0, 1)) = 0
    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Opaque" "Queue"="Geometry" }
        Cull Off
        ZWrite [_DepthWrite]
        Pass
        {
            Tags { "LightMode"="SRPDefaultUnlit" }
            HLSLPROGRAM
            #pragma vertex StageVertex
            #pragma fragment StageFragment
            #include "UnityCG.cginc"

            sampler2D _MainTex;
            sampler2D _StageAmbientTimeline;
            float _StageAmbientRow;
            float _GakuExternalStageLightFrame;
            float4 _MainTex_ST;
            float _Cutoff, _StageSkip;
            float4 _StageGrade;
            float _GakuExternalStageGradeEnabled;
            float _StageGround, _StageAwningPalette;
            float _GakuExternalStageForegroundMask;
            float4 _GakuExternalStageContacts[60];
            float _GakuExternalStageContactCount, _GakuExternalStageContactSize;

            struct VertexInput { float4 position : POSITION; float2 uv : TEXCOORD0; };
            struct FragmentInput { float4 position : SV_POSITION; float2 uv : TEXCOORD0; float3 world : TEXCOORD1; float3 local : TEXCOORD2; };

            bool IsAwningPanel(float3 position)
            {
                float x = abs(position.x);
                return x >= 86.8 && x <= 104.0 && position.y >= 27.0 && position.y <= 50.0 &&
                    position.z >= 27.0 && position.z <= 103.0;
            }

            bool IsNearbyLamp(float3 position)
            {
                // Each source lamp uses one mesh footprint. Test the whole
                // fixture, including the cap, glass and horizontal surfaces.
                float x = abs(position.x);
                float z = position.z;
                float2 center = float2(41.25, 112.5);
                if (z < -70.0)
                    center = float2(position.x < 0.0 ? 32.5 : 92.125, -80.0);
                else if (z < 0.0 && position.x < 0.0)
                    center.y = -25.0;
                else if (z < 50.0 && position.x > 0.0)
                    center.y = 37.5;
                else if (z > 155.0)
                    center.y = 200.5;
                if (any(abs(float2(x, z) - center) > 2.1) ||
                    position.y <= 0.02 || position.y > 38.48)
                    return false;
                float3 world = mul(unity_ObjectToWorld,
                    float4(position.x < 0.0 ? -center.x : center.x, 0.0, center.y, 1.0)).xyz;
                float2 delta = world.xz - _WorldSpaceCameraPos.xz;
                return dot(delta, delta) < 12.25;
            }

            FragmentInput StageVertex(VertexInput input)
            {
                FragmentInput output;
                output.position = UnityObjectToClipPos(input.position);
                output.uv = TRANSFORM_TEX(input.uv, _MainTex);
                // The backing uses a second UV strip on nearly coplanar triangles.
                // Give the sewn panel stable priority without hiding its backing at the edges.
                if (_StageAwningPalette > 0.5 && IsAwningPanel(input.position.xyz) &&
                    output.uv.x >= 0.974 && output.uv.x < 1.0 &&
                    output.uv.y >= 0.229 && output.uv.y <= 0.242)
                {
                    float depthBias = 0.000002 * output.position.w;
                    #if defined(UNITY_REVERSED_Z)
                    output.position.z -= depthBias;
                    #else
                    output.position.z += depthBias;
                    #endif
                }

                output.world = mul(unity_ObjectToWorld, input.position).xyz;
                output.local = input.position.xyz;
                return output;
            }

            float4 StageFragment(FragmentInput input) : SV_Target
            {
                clip(0.5 - _StageSkip);
                float2 uv = input.uv;
                // These two purple swatches are baked into the three awnings'
                // lower panels. Use their pink counterparts in the same atlas.
                if (_StageAwningPalette > 0.5 && IsAwningPanel(input.local) &&
                    uv.y >= 0.229 && uv.y <= 0.242 && uv.x >= 0.874 && uv.x < 1.0)
                    uv.y = 0.267;
                float4 color = tex2D(_MainTex, uv);
                clip(color.a - _Cutoff);
                if (_GakuExternalStageForegroundMask > 0.5 && _StageAmbientRow < 0.5 &&
                    IsNearbyLamp(input.local))
                    discard;
                float3 graded = lerp(color.rgb, color.rgb * 0.85 + _StageGrade.rgb * 0.23, _StageGrade.a * _GakuExternalStageGradeEnabled);
                float shade = 0;
                if (_StageGround > 0 && _GakuExternalStageContactCount > 0)
                {
                    float2 radius = float2(0.19, 0.32) * max(0.1, _GakuExternalStageContactSize);
                    [loop] for (int i = 0; i < min(60, (int)_GakuExternalStageContactCount); ++i)
                    {
                        float4 contact = _GakuExternalStageContacts[i];
                        float scale = contact.w < 0 ? 1.65 : 1.0;
                        float2 delta = (input.world.xz - contact.xz) / (radius * scale);
                        float onGround = 1.0 - smoothstep(0.035, 0.14, abs(input.world.y - contact.y));
                        shade = max(shade, exp(-dot(delta, delta) * 1.6) * abs(contact.w) * onGround);
                    }
                }
                float frame = clamp(_GakuExternalStageLightFrame, 0.0, 4805.0);
                float3 ambient = tex2D(_StageAmbientTimeline, float2((frame + 0.5) / 4806.0, (_StageAmbientRow + 0.5) / 3.0)).rgb;
                return float4(graded * ambient * (1.0 - shade * .70), 1);
            }
            ENDHLSL
        }
    }
}
