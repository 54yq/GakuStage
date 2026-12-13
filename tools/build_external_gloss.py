"""Build a standalone D3D11 additive overlay on Windows.
Usage: python tools/build_external_gloss.py SCENE.bundle PREFAB.bundle OUTPUT_DIR
Requires UnityPy and lz4. No game files or original assets are written.
"""
import ctypes as c
import hashlib
import struct
import sys
from pathlib import Path
import UnityPy
import lz4.block

SOURCE = '1f58cc6ee0bc7fd5847a19d950b2c936484aa2bc12bdc4b53aba9b41de37036d'
dll=c.WinDLL('d3dcompiler_47.dll')
ptr=c.c_void_p
def read(p):
 v=c.cast(p,c.POINTER(c.POINTER(ptr)))[0]
 def call(i,t):return c.WINFUNCTYPE(t,ptr)(v[i])(p)
 data=c.string_at(call(3,ptr),call(4,c.c_size_t));call(2,c.c_ulong)
 return data
def dis(b):
 p=ptr()
 assert not dll.D3DDisassemble(b,len(b),0,None,c.byref(p))
 return read(p).decode()

def compile_ps(src):
    data=src.encode()
    p=ptr()
    errors=ptr()
    hr=dll.D3DCompile(data,len(data),None,None,None,b'StageFragment',b'ps_4_0',0x8000,0,c.byref(p),c.byref(errors))
    if errors: print(read(errors).decode())
    if hr: raise RuntimeError(hr)
    result=read(p)
    if dll.D3DStripShader(result,len(result),3,c.byref(p)): raise RuntimeError('D3DStripShader')
    return read(p)

# Original Unity player PS layout. Keep sampler, interpolator and cbuffer slots.
HEADER="""
Texture2D _MainTex : register(t0);
Texture2D _StageAmbientTimeline : register(t1);
SamplerState mainSampler : register(s0);
SamplerState ambientSampler : register(s1);
cbuffer Globals : register(b0) {
 float _StageAmbientRow : packoffset(c2.x);
 float _GakuExternalStageLightFrame : packoffset(c2.y);
 float _Cutoff : packoffset(c4.x);
 float _StageSkip : packoffset(c4.y);
 float4 _StageGrade : packoffset(c5);
 float _GakuExternalStageGradeEnabled : packoffset(c6.x);
 float _StageGround : packoffset(c6.y);
 float _StageAwningPalette : packoffset(c6.z);
 float _GakuExternalStageForegroundMask : packoffset(c6.w);
 float4 _GakuExternalStageContacts[60] : packoffset(c7);
 float _GakuExternalStageContactCount : packoffset(c67.x);
 float _GakuExternalStageContactSize : packoffset(c67.y);
};
cbuffer UnityPerCamera : register(b1) {float3 _WorldSpaceCameraPos : packoffset(c4);};
cbuffer UnityPerDraw : register(b2) {column_major float4x4 unity_ObjectToWorld : packoffset(c0);};
"""

def get(env,kind,name):
    return next(o for o in env.objects if o.type.name==kind and
                (o.read_typetree()['m_ParsedForm']['m_Name'] if kind=='Shader' else o.read().m_Name)==name)

def shader_data(sh):
    raw=lz4.block.decompress(bytes(sh['compressedBlob']),uncompressed_size=sh['decompressedLengths'][0][0])
    offset,size,segment=struct.unpack_from('<3I',raw,40)
    i=offset+70
    n=struct.unpack_from('<I',raw,i+24)[0]
    assert segment==0 and raw[i:i+4]==b'DXBC' and offset+size==len(raw)
    assert struct.unpack_from('<I',raw,offset+28)[0]==n+38 and len(raw)==i+n+10
    return raw,i,n

def build(bundle,prefab,out):
    assert hashlib.sha256(bundle.read_bytes()).hexdigest()==SOURCE
    out.mkdir(parents=True,exist_ok=True)
    env=UnityPy.load(str(bundle))
    shader=get(env,'Shader','GakuMotion/ExternalStageStatic')
    sh=shader.read_typetree()
    raw,i,n=shader_data(sh)
    src=HEADER+'struct FragmentInput { float4 position:SV_POSITION; float2 uv:TEXCOORD0; float3 world:TEXCOORD1; float3 local:TEXCOORD2; };\n'
    code=compile_ps(src+Path(__file__).with_name('ExternalFloor.hlsl').read_text(encoding='utf8'))
    (out/'overlay.dxbc').write_bytes(code)
    (out/'overlay.asm').write_text(dis(code))
    raw=bytearray(raw[:i]+code+raw[i+n:])
    struct.pack_into('<I',raw,44,len(code)+80)
    struct.pack_into('<I',raw,i-42,len(code)+38)
    blob=lz4.block.compress(bytes(raw),store_size=False)
    sh['compressedBlob']=list(blob)
    sh['compressedLengths']=[[len(blob)]]
    sh['decompressedLengths']=[[len(raw)]]
    form=sh['m_ParsedForm']
    form['m_Name']='GakuStage/ReflectionLayer'
    sub=form['m_SubShaders'][0]
    add=get(env,'Shader','GakuMotion/ExternalStageAdditive').read_typetree()['m_ParsedForm']['m_SubShaders'][0]
    sub['m_Tags']=add['m_Tags']
    state=sub['m_Passes'][0]['m_State']
    for k in ['rtBlend0','zWrite','m_Tags']:
        state[k]=add['m_Passes'][0]['m_State'][k]
    state['gpuProgramID']=582147
    state['zTest']['val']=3.0 # Equal: only shade pixels covered by the original opaque pass
    digest=hashlib.sha256(code).digest()
    sh['m_AssetGUID']={f'data[{j}]':v for j,v in enumerate(struct.unpack('<4I',digest[:16]))}
    carrier=UnityPy.load(str(prefab))
    selected={}
    for o in carrier.objects:
        selected.setdefault(o.type.name,o)
    meta,mat,ps=[selected[k] for k in ('AssetBundle','Material','Shader')]
    cab=meta.assets_file
    assert cab.unity_version=='6000.0.77f1' and not cab.script_types
    cab.objects={o.path_id:o for o in (meta,mat,ps)}
    cab.externals=[]
    ps.save_typetree(sh)
    material=get(env,'Material','material_00').read_typetree()
    material['m_Name']='ReflectionLayer'
    material['m_Shader']['m_PathID']=ps.path_id
    props=material['m_SavedProperties']
    for _,v in props['m_TexEnvs']:v['m_Texture']['m_PathID']=0
    props['m_Floats']=[('_StageGround',.35)]
    props['m_Colors']=[]
    mat.save_typetree(material)
    info=meta.read_typetree()
    info['m_Name']=info['m_AssetBundleName']='gakustage-reflection-'+digest.hex()[:12]
    info['m_PreloadTable']=[{'m_FileID':0,'m_PathID':x.path_id} for x in (ps,mat)]
    info['m_Container']=[('reflection.mat',dict(preloadIndex=0,preloadSize=2,asset=info['m_PreloadTable'][1]))]
    meta.save_typetree(info)
    cab.name='CAB-'+digest.hex()[:32]
    carrier.file.files={cab.name:cab}
    data=carrier.file.save(packer='lz4')
    check=UnityPy.load(data)
    assert len(list(check.objects))==3
    target=check.container['reflection.mat'].read()
    verify=target.m_Shader.read_typetree()
    assert verify['m_ParsedForm']['m_Name']==form['m_Name']
    assert shader_data(verify)[0]==raw
    (out/'reflection.bundle').write_bytes(data)
    lines=[', '.join(str(b) for b in data[i:i+24])+',\n' for i in range(0,len(data),24)]
    (out/'ExternalReflection.inl').write_text('// Generated by tools/build_external_gloss.py\n'+''.join(lines))
    print('Verified independent reflection layer:',len(data),'bytes')

if __name__=='__main__':
    build(*map(Path,sys.argv[1:]))

