// Both depth-equal layers use the existing Unity shader layout. _StageSkip:
// -2 multiply base colour, -1 shadow only, 0 studio, 1 stage lamps, 2 texture.
// _StageGrade = tint and gain, _StageGround = roughness, _Cutoff = rotation.
// Keep _StageAwningPalette <= .5 so the original VS never offsets the depth.
// Negative means the underlying Meni shader has already darkened the surface.
float ContactOcclusion(float3 world, float3 normal, float receiver)
{
    float shade=0;
    [branch] if (receiver!=0 && _GakuExternalStageContactCount>0 && abs(normal.y)>.95) {
        float2 radius=float2(.19,.32)*max(.1,_GakuExternalStageContactSize);
        [loop] for(int i=0;i<min(60,(int)_GakuExternalStageContactCount);++i){
            float4 C=_GakuExternalStageContacts[i];
            float2 delta=(world.xz-C.xz)/(radius*(C.w<0?1.65:1.));
            float floorMask=1-smoothstep(.035,.14,abs(world.y-C.y));
            // Overlapping bone samples describe a single silhouette.
            shade=max(shade,exp(-dot(delta,delta)*1.6)*abs(C.w)*floorMask);
        }
    }
    return saturate(shade*.70*(receiver<0?1:min(1.5,receiver*4)));
}

float4 StageFragment(FragmentInput input) : SV_Target
{
    [branch] if (_StageSkip < -1.5)
        return float4(_StageGrade.rgb*_StageGrade.a,0);
    float3 normal = cross(ddx(input.world),ddy(input.world));
    float3 n = normal*rsqrt(max(1.e-30,dot(normal,normal)));
    float occlusion=ContactOcclusion(input.world,n,_StageAwningPalette);
    float opacity=_StageAwningPalette>0?occlusion:0;
    [branch] if (_StageSkip < -.5 || _StageGrade.a<=0)
        return float4(0,0,0,opacity);
    float3 eye = _WorldSpaceCameraPos-input.world;
    float3 view = eye*rsqrt(max(1.e-12,dot(eye,eye)));
    float3 ray = reflect(-view,n);
    float fresnel = pow(1-saturate(abs(dot(view,n))),4);
    float rough = saturate(_StageGround);
    float sn,cs;
    sincos(_Cutoff,sn,cs);
    ray.xz = mul(float2x2(cs,-sn,sn,cs),ray.xz);
    float3 light = 0;
    [branch] if (_StageSkip > 1.5) {
        float longitude=dot(ray.xz,ray.xz)>1.e-12?atan2(ray.x,ray.z):0;
        float2 uv = float2(longitude*.15915494+.5,asin(clamp(ray.y,-1.,1.))*.31831+.5);
        // Estimate the footprint before tiling, wrapping only the longitude seam.
        uint w,h;
        _MainTex.GetDimensions(w,h);
        float2 du=ddx(uv),dv=ddy(uv);
        du.x-=round(du.x); dv.x-=round(dv.x);
        float2 px=max(abs(du),abs(dv))*float2(w,h)*_StageAmbientRow;
        float lod=max(rough*5,log2(max(1.,max(px.x,px.y))));
        uv=frac(uv*_StageAmbientRow);
        float2 d=float2(.022,.037)*rough;
        light = _MainTex.SampleLevel(mainSampler,uv,lod).rgb*.4;
        light += .15*(_MainTex.SampleLevel(mainSampler,frac(uv+d),lod).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv-d),lod).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv+float2(d.x,-d.y)),lod).rgb
                    + _MainTex.SampleLevel(mainSampler,frac(uv+float2(-d.x,d.y)),lod).rgb);
        light*=.58/(1+rough*rough);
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
        // Integrate small distant highlights over a pixel instead of letting
        // them flash on and off as the camera moves across the floor.
        float spread2=3+rough*rough*180;
        float2 footprint=fwidth(hit);
        float filtered=spread2+dot(footprint,footprint)*.125;
        float lampShape=(.8*exp2(-dist2/filtered)+.2*exp2(-dist2/(9*filtered)))
                         *(spread2/filtered)/(1+rough*2);
        float2 facade=input.local.xy+local.xy*((247-input.local.z)/max(local.z,.001));
        float2 dy=facade.y-float2(25,52);
        float2 lines=exp2(-dy*dy/(float2(25,105)+spread2*2))*(1-smoothstep(87,110,abs(facade.x)));
        float3 arch=(local.z>0 && input.local.z<247)?gate*lines.x+trim*lines.y:0;
        light=(lamps*lampShape+arch*.32/(1+rough))*smoothstep(0.,.035,local.y);
    } else {
        float width=380./(1+62*rough*rough);
        float3 footprint=fwidth(ray);
        float filter=1./(1+dot(footprint,footprint)*width*.0625);
        width*=filter;
        float a=saturate(dot(ray,normalize(float3(.25,.8,.48))));
        float b=saturate(dot(ray,normalize(float3(-.6,.3,-.7))));
        light=(pow(a,width)+.62*pow(b,.6*width))*filter/(1+rough*1.8);
    }
    // Blend One OneMinusSrcAlpha: shade the base once and attenuate highlights too.
    float gain=_StageGrade.a*(1-occlusion);
    float grazing=fresnel*(1-.85*rough);
    return float4((light*(.68+.32*grazing)+.075*grazing)*_StageGrade.rgb*gain,opacity);
}
