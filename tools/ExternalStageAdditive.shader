Shader "GakuMotion/ExternalStageAdditive"
{
    Properties
    {
        _MainTex ("Stage texture", 2D) = "white" {}
        _StageLightTimeline ("Stage light timeline", 2D) = "black" {}
        _StageDepthBias ("Coplanar surface depth bias", Float) = 0
        _StageLightRow ("Stage light row", Float) = 0


    }
    SubShader
    {
        Tags { "RenderPipeline"="UniversalPipeline" "RenderType"="Transparent" "Queue"="Transparent" }
        Cull Off
        ZWrite Off
        Offset [_StageDepthBias], [_StageDepthBias]
        Blend One One
        ColorMask RGB
        Pass
        {
            Tags { "LightMode"="SRPDefaultUnlit" }
            HLSLPROGRAM
            #pragma vertex StageVertex
            #pragma fragment StageFragment
            #include "UnityCG.cginc"

            sampler2D _MainTex;
            float4 _MainTex_ST;
            sampler2D _StageLightTimeline;
            float _StageLightRow;
            float _GakuExternalStageLightFrame;


            struct VertexInput { float4 position : POSITION; float2 uv : TEXCOORD0; };
            struct FragmentInput { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };

            FragmentInput StageVertex(VertexInput input)
            {
                FragmentInput output;
                output.position = UnityObjectToClipPos(input.position);
                output.uv = TRANSFORM_TEX(input.uv, _MainTex);
                return output;
            }

            float4 StageFragment(FragmentInput input) : SV_Target
            {
                float4 color = tex2D(_MainTex, input.uv);

                float frame = clamp(_GakuExternalStageLightFrame, 0.0, 4805.0);
                float2 timelineUV = float2((frame + 0.5) / 4806.0, (_StageLightRow + 0.5) / 18.0);
                return float4(color.rgb * tex2D(_StageLightTimeline, timelineUV).rgb, 1);
            }
            ENDHLSL
        }
    }
}
