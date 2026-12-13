// Parameters use the existing Unity shader layout. The base pass remains untouched.
// _StageGrade = linear tint and gain, _StageGround = roughness,
// _StageSkip = environment type, _Cutoff = rotation, _StageAmbientRow = tiling.
float4 StageFragment(FragmentInput input) : SV_Target
{
    float3 n = normalize(cross(ddx(input.world),ddy(input.world)));
    float3 view = normalize(_WorldSpaceCameraPos-input.world);
    float3 ray = reflect(-view,n);
    float fresnel = pow(1-saturate(abs(dot(view,n))),4);
    float rough = saturate(_StageGround);
    float sn,cs;
    sincos(_Cutoff,sn,cs);
    ray.xz = mul(float2x2(cs,-sn,sn,cs),ray.xz);
    float3 light = 0;
    [branch] if (_StageSkip > 1.5) {
        float2 uv = float2(atan2(ray.x,ray.z)*.15915494+.5,asin(clamp(ray.y,-1.,1.))*.31831+.5);
        uv=frac(uv*_StageAmbientRow);
        float2 d=float2(.022,.037)*rough;
        light = _MainTex.SampleLevel(mainSampler,uv,rough*5).rgb*.4;
        light += .15*(_MainTex.SampleLevel(mainSampler,frac(uv+d),rough*5).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv-d),rough*5).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv+float2(d.x,-d.y)),rough*5).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv+float2(-d.x,d.y)),rough*5).rgb);
        light*=.58;
    } else if (_StageSkip > .5) {
        float3 local=normalize(mul(ray,(float3x3)unity_ObjectToWorld));
        float x=(clamp(_GakuExternalStageLightFrame,0.,4805.)+.5)/4806.;
        float3 lamps=_StageAmbientTimeline.SampleLevel(ambientSampler,float2(x,10.5/18.),0).rgb;
        float3 gate=_StageAmbientTimeline.SampleLevel(ambientSampler,float2(x,15.5/18.),0).rgb;
        float3 trim=_StageAmbientTimeline.SampleLevel(ambientSampler,float2(x,16.5/18.),0).rgb;
        float2 hit=input.local.xz+local.xz*((34.92-input.local.y)/max(.001,local.y));
        // Centers of material_19 extracted from the Unity meshes, in local units.
        float2 centers[8] = {float2(32.5,-80),float2(41.25,-25),float2(41.25,112.5),
            float2(41.25,200.5),float2(-92.125,-80),float2(-41.25,37.5),
            float2(-41.25,112.5),float2(-41.25,200.5)};
        float dist2=1.e8;
        [unroll] for(int k=0;k<8;k++){
            float2 delta=hit-centers[k];
            float2 spread=delta-local.xz*dot(delta,local.xz)*.65;
            dist2=min(dist2,dot(spread,spread));
        }
        float spread2=3+rough*rough*180;
        float lampShape=(.8*exp2(-dist2/spread2)+.2*exp2(-dist2/(9*spread2)))/(1+rough*2);
        float2 facade=input.local.xy+local.xy*((247-input.local.z)/max(local.z,.001));
        float2 dy=facade.y-float2(25,52);
        float2 lines=exp2(-dy*dy/(float2(25,105)+spread2*2))*(1-smoothstep(87,110,abs(facade.x)));
        float3 arch=(local.z>0 && input.local.z<247)?gate*lines.x+trim*lines.y:0;
        light=lamps*lampShape+arch*.32;
    } else {
        float width=lerp(380.,6.,rough*rough);
        float a=saturate(dot(ray,normalize(float3(.25,.8,.48))));
        float b=saturate(dot(ray,normalize(float3(-.6,.3,-.7))));
        light=(pow(a,width)+.62*pow(b,.6*width))/(1+rough*1.8);
    }
    // Keep the contact patch dark even with the extra additive pass.
    float shade=0;
    [branch] if(_GakuExternalStageContactCount>0 && abs(n.y)>.95) {
        float2 radius=float2(.19,.32)*max(.1,_GakuExternalStageContactSize);
        [loop] for(int i=0;i<min(60,(int)_GakuExternalStageContactCount);++i){
            float4 C=_GakuExternalStageContacts[i];
            float2 delta=(input.world.xz-C.xz)/(radius*(C.w<0?1.65:1.));
            float floorMask=1-smoothstep(.035,.14,abs(input.world.y-C.y));
            shade=max(shade,exp(-dot(delta,delta)*1.6)*abs(C.w)*floorMask);
        }
    }
    float gain=_StageGrade.a*(1-saturate(shade*.70));
    return float4((light*(.68+.32*fresnel)+.1*fresnel)*_StageGrade.rgb*gain,0);
}
