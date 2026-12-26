import { ExternalMaterials } from './ExternalMaterials'
import { performerOptions } from './stage-characters.js'
import { ExternalLighting } from './ExternalLighting'
import { Timeline, MediaTimeline, frameOf, groups, type Span } from './ExternalTimeline'
import React, { useState } from 'react'
import { createPortal } from 'react-dom'
import { requestStage } from './app.js'

export type Package = { id:string; name:string; performance:string; files:string[] }
export type ShowStatus = {
  frameLimit?:number;propNames?:string[];lightCount?:number
  attachments?:number[]; motionSeconds?:number[]; audioSeconds?:number; cameraSeconds?:number; directorSeconds?:number
  motions:string[]; camera:string; audio:string; actors:number; bound:number; cameraActive:number
  audioReady:number; directors:number; issue:string; height:number; gain:number; ambient:number; lit:number
  ground:number; shadows:number; size:number; contacts:number; first:number; second:number; props:number
  autoLayout?:number; hidden:number; propCount:number
  forces?: { active:number; packageWind:number; linked:number; managers:number; shared:number; verified:number; disabled:number; sources:number }
  manualCast?:number;lipOffsetMs:number;lipStrength:number;beamStrength:number
  shadowAngle:number;shadowLength:number;shadowDensity:number;shadowHeight:number;suppressCostumeShadow:number
  rig?: {id:number;label:string;slot:number;mouthMatched:number;mouthApplied:number;mouthPeak:number;mouthFailures:number;chains:number; adjusted:number; grounded:number; taken?:number
    graph?:{verified?:number}; physicsDriver?:string}[]
}
const folders = { Scenes:'场景', Motions:'角色动作', Cameras:'镜头', Audio:'音频', Props:'道具', Lighting:'灯光',
  Timelines:'时间轴', Lyrics:'歌词', Covers:'封面', Sources:'源文件', Extras:'附加文件' }
export function PackageFiles({ pack, open }: { pack:Package; open:()=>void }) {
  const groups = Object.entries(folders).map(([key,label]) => ({
    key,label,files:pack.files.filter(f=>f.startsWith(key+'/')).sort()
  }))
  const other = pack.files.filter(f=>!(f.split('/')[0] in folders))
  if(other.length) groups.push({key:'root',label:'清单与其他',files:other})
  return <details className="ext-files">
    <summary>{pack.name} · {pack.files.length} 个文件</summary>
    <div className="btn-row">
      <button type="button" className="btn btn-sm btn-outline" onClick={open}>打开本包目录</button>
      <span className="muted">{pack.performance || '未配置整套演出'}</span>
    </div>
    {groups.map(({key,label,files})=>files.length>0 && <details key={key}>
      <summary>{label} · {files.length}</summary>
      {files.map(f=><div className="stage-id" key={f}>{f}</div>)}
    </details>)}
  </details>
}
export function Nudge({value,label,commit,step,live=false,limit=Infinity}:{value:number;label:string;commit:(n:number)=>void;step:number;live?:boolean;limit?:number}){
  const [draft,setDraft]=useState<string|null>(null)
  const drag=React.useRef<{x:number;base:number;last:number;moved:boolean}|null>(null)
  const bound=(n:number)=>Math.max(-limit,Math.min(limit,Number(n.toFixed(5))))
  function cancel(){
    const d=drag.current
    drag.current=null
    if(live&&d?.moved&&d.last!==d.base)commit(d.base)
    setDraft(null)
  }
  function finish(){
    if(draft!==null && draft.trim() && Number.isFinite(+draft) && bound(+draft)!==value)commit(bound(+draft))
    setDraft(null)
  }
  function button(sign:number){
    return <button type="button" aria-label={(sign>0?'增加':'减少')+label}
      onClick={()=>{setDraft(null);commit(bound(value+sign*step))}}>{sign>0?'+':'−'}</button>
  }
  return <div className="field-stack"><span>{label}</span><div className="placementStep">
    {button(-1)}
    <input type="number" aria-label={label} step={step} value={draft??value}
      onChange={e=>setDraft(e.target.value)} onBlur={finish}
      onKeyDown={e=>{
        if(e.key==='Escape')cancel()
        if(e.key==='Enter')e.currentTarget.blur()
      }}
      onPointerDown={e=>{
        if(e.button!==0)return
        e.currentTarget.focus()
        e.currentTarget.setPointerCapture(e.pointerId)
        drag.current={x:e.clientX,base:value,last:value,moved:false}
      }}
      onPointerMove={e=>{
        const d=drag.current
        if(!d)return
        const dx=e.clientX-d.x
        if(!d.moved&&Math.abs(dx)<4)return
        d.moved=true
        const next=bound(d.base+Math.round(dx/(e.shiftKey?20:5))*step*(e.altKey||e.ctrlKey?5:1))
        if(next===d.last)return
        d.last=next
        setDraft(String(next))
        if(live)commit(next)
      }}
      onPointerCancel={cancel}
      onLostPointerCapture={()=>{
        if(drag.current?.moved){if(live)setDraft(null);else finish()}
        drag.current=null
      }}/>
    {button(1)}
  </div></div>
}

const exampleNames=['黄白狗','黑白狗','1205-02','1205-03','白兔','棕兔','粉兔','斑点狗','1548-01','可莉饼 A','可莉饼 B']
const modes=['固定','直线移动','缓入缓出','抛物线','角色交接','原曲抛出（黄白狗）','原 VMD 手部挂点']
const bones:Record<number,string>={0:'髋部',7:'脊柱',8:'胸部',10:'头部',17:'左手',18:'右手',27:'左手手指',42:'右手手指'}
type Cue = {prop:number;place:number;first:number;last:number;left:boolean;hideAfter:boolean;anchor:number;throwing:boolean;
  movement:number;bone:number;blendFrames:number;arcHeight:number;ex:number;ey:number;ez:number;erx:number;ery:number;erz:number
  x:number;y:number;z:number;rx:number;ry:number;rz:number}
type Playback={stageId:string;profile:boolean;meni:boolean;time:number;duration:number;follow:boolean;show:ShowStatus;onError:(s:string)=>void}
function seekFrame(frame:number,onError:Playback['onError'],profile=false,stageId?:string){
  // Frame times round down in the float clock at some exact boundaries.
  return requestStage(profile?'stage.native.transport':'stage.external.transport',{stageId,operation:'seek',pause:true,seconds:(frame+.0005)/30})
    .catch(e=>onError(String(e)))
}
function PropsEditor({onError,follow,time,show,stageId,meni,profile,duration}:Playback) {
  const propNames=meni?exampleNames:show.propNames??[]
  const limit=show.frameLimit??Math.max(1,Math.ceil(duration*30))
  const places=meni?10:Math.min(60,Math.max(1,show.actors,show.motions.length))
  const [target,setTarget]=useState(1)
  const [prop,setProp]=useState(1)
  type WindowSpan=Span & {place?:number}
  const title=(w:WindowSpan,i:number)=>meni?groups[i]:'人物 '+w.place
  const [rows,setRows]=useState<Cue[]>([])
  const [windows,setWindows]=useState<WindowSpan[]>([])
  const [index,select]=useState(0)
  const [notice,note]=useState('')
  const serial=React.useRef(Promise.resolve())
  const [preview,setPreview]=useState(false)
  const [working,setWorking]=useState(false)
  const [loaded,setLoaded]=useState(false)
  const row=rows[index]
  const span=index<0?windows[-index-1]:row
  const cursor=Math.min(limit-1,frameOf(time))
  const valid=(r:Span)=>Number.isInteger(r.first)&&Number.isInteger(r.last)&&r.first>=0&&r.last<=limit&&r.first<r.last
  const invalid=rows.findIndex((r,i)=>!valid(r)||![r.prop,r.place].every(Number.isInteger)||
    r.prop<1||r.prop>propNames.length||r.place<1||r.place>(meni?10:60)||
    rows.some((other,j)=>j<i&&r.prop===other.prop&&r.first<other.last&&r.last>other.first))
  const badWindow=windows.findIndex((w,i)=>!valid(w)||!meni&&windows.some((v,j)=>j<i&&v.place===w.place&&w.first<v.last&&w.last>v.first))
  const missingPrior=rows.findIndex(r=>r.movement===4&&!rows.some(p=>p.anchor===0&&p.prop===r.prop&&p.last===r.first))
  const badBlend=rows.findIndex(r=>r.movement===4&&(!Number.isInteger(r.blendFrames)||r.blendFrames<1||r.blendFrames>Math.max(limit,10)))
  const missingHand=rows.findIndex(r=>r.movement===6&&!((show.attachments?.[r.place-1]??0)&(r.left?1:2)))
  const blocked=missingHand>=0||invalid>=0||badWindow>=0||missingPrior>=0||badBlend>=0
  const hasSource=row&&!!((show.attachments?.[row.place-1]??0)&(row.left?1:2))
  const [confirm,setConfirm]=useState('')
  const [history,remember]=useState<{rows:Cue[];windows:WindowSpan[];index:number}[]>([])
  const modified=React.useRef(0)
  function checkpoint(force=false){
    const now=performance.now()
    if(force||!modified.current||now-modified.current>350)remember(h=>[...h.slice(-29),{rows,windows,index}])
    modified.current=now
    setConfirm('')
  }
  function undo(){
    const prev=history.at(-1)
    if(!prev)return
    setRows(prev.rows);setWindows(prev.windows);select(prev.index)
    remember(history.slice(0,-1));modified.current=0;note('已撤销，尚未应用')
  }
  const key=meni?'gakustage.meni.cues.v1':'gakustage.external.cues.v2.'+stageId
  function change(fields:Partial<Cue>){
    checkpoint()
    if(index<0)setWindows(prev=>prev.map((r,i)=>i===-index-1?{...r,...fields}:r))
    else setRows(prev=>prev.map((r,i)=>i===index?{...r,...fields}:r))
    note('尚未应用')
  }
  async function sync(params:object={},save=false) {
    if(working)return
    setWorking(true)
    try {
      await serial.current
      const {cues,visibility,preview:active}=await requestStage('stage.external.cues',{...params,stageId})
      remember([]);setConfirm('');modified.current=0
      setLoaded(true);setRows(cues);setWindows(visibility??[]);setPreview(!!active)
      select(index<0&&visibility?.[-index-1]?index:cues.length?Math.min(Math.max(index,0),cues.length-1):-1)
      if(save)try{localStorage.setItem(key,JSON.stringify({cues,visibility,propNames,limit}))}catch{note('已应用，但本机保存失败');return}
      note(save?'已应用并保存':'');onError('')
    } catch(e) {onError(String(e))} finally {setWorking(false)}
  }
  React.useEffect(()=>{void sync()},[])
  React.useEffect(()=>{
    if(!preview||working||follow)return
    let obsolete=false
    const timer=setTimeout(()=>{
      serial.current=serial.current.then(async()=>{
        if(obsolete)return
        try{
          await requestStage('stage.external.cues',blocked?{stageId,cancel:true}:{stageId,preview:true,cues:rows,visibility:windows})
          if(!obsolete){note(blocked?'预览暂停，已恢复上次应用的编排':'预览中，尚未保存');onError('')}
        }catch(e){if(!obsolete)onError(String(e))}
      })
    },75)
    return ()=>{obsolete=true;clearTimeout(timer)}
  },[preview,rows,windows,blocked,working,follow])
  function addHidden(){
    let first=cursor
    for(const w of windows.filter(w=>w.place===target).sort((a,b)=>a.first-b.first)){
      if(first>=w.first&&first<w.last)first=w.last
    }
    const last=Math.min(limit,first+30,...windows.filter(w=>w.place===target&&w.first>first).map(w=>w.first))
    if(first>=last){note('该人物后面没有空闲帧');return}
    checkpoint(true);select(-windows.length-1);setWindows([...windows,{first,last,place:target}])
    note(first===cursor?'尚未应用':'当前帧已占用，已移至 '+first+' 帧')
  }
  function add(copy?:Cue){
    const base=copy??{prop:meni?(row?.prop??3):prop,place:meni?(row?.place??1):target,left:false,hideAfter:false,anchor:meni?0:2,movement:0,bone:-1,blendFrames:10,arcHeight:.5,ex:0,ey:0,ez:0,erx:0,ery:0,erz:0,throwing:false,x:0,y:0,z:0,rx:0,ry:0,rz:0}
    const length=copy?copy.last-copy.first:30
    let first=copy?copy.last:cursor
    for(const r of rows.filter(r=>r.prop===base.prop).sort((a,b)=>a.first-b.first)){
      if(first<r.last&&first+length>r.first)first=r.last
    }
    if(first>=limit||(copy&&first+length>limit)){note('后面没有足够的空闲帧');return}
    checkpoint(true);note(!copy&&first!==cursor?'当前帧已占用，已移至 '+first+' 帧':'尚未应用');select(rows.length);setRows([...rows,{...base,first,last:Math.min(limit,first+length)}])
  }
  const seek=(frame:number)=>seekFrame(frame,onError,profile,stageId)
  const clips=[
    ...windows.map((w,i)=>({...w,label:title(w,i),id:-1-i,detail:'隐藏 '+title(w,i),off:meni&&!(i===2?show.second:show.first)})),
    ...rows.map((r,i)=>({...r,label:propNames[r.prop-1],id:i,detail:propNames[r.prop-1]+' · 动作槽 '+r.place,off:!show.props})).sort((a,b)=>a.prop-b.prop)
  ]
  return <fieldset className="extCueGroups" disabled={working}>
    <section className="sub-box externalBox">
    <div className="sub-label"><h3>道具与人物显隐</h3><small>30 帧/秒 · {rows.length} 个道具片段</small></div>
    {!loaded && <button className="btn btn-outline" onClick={()=>void sync()}>{working?'读取中…':'重新读取'}</button>}
    {loaded && <>
    <Timeline clips={clips} frames={limit} time={time} selected={index} select={select} edit={change} seek={follow?undefined:seek}/>
    {meni&&!show.motions.some(Boolean)&&<p className="muted">请先应用包内轨道。手部道具需要对应人物动作，镜头道具需要镜头轨。</p>}
    {follow&&<p className="muted">联动期间包内道具和显隐轨道暂停。切回 Stage 并应用轨道后生效。</p>}
    </>}
    </section>
    {loaded && <>
    {!meni&&<section className="sub-box externalBox">
      <div className="sub-label"><h3>新增片段</h3></div>
      <div className="ext-roles">
        <label>人物槽<select value={target} onChange={e=>setTarget(+e.target.value)}>
          {Array.from({length:places},(_,i)=><option key={i} value={i+1}>人物 {i+1}</option>)}
        </select></label>
        {propNames.length>0&&<label>新增道具<select value={prop} onChange={e=>setProp(+e.target.value)}>
          {propNames.map((name,i)=><option key={name} value={i+1}>{name}</option>)}
        </select></label>}
      </div>
      <div className="btn-row">
        <button className="btn btn-outline" disabled={blocked||windows.length>=256} onClick={addHidden}>从当前帧隐藏人物</button>
        {propNames.length>0&&<button className="btn btn-outline" disabled={blocked||rows.length>=128} onClick={()=>add()}>从当前帧新增道具</button>}
      </div>
      {!propNames.length&&<small>未识别到独立道具。可在 stage.json 的 stageProps 中指定场景对象名称。</small>}
      {!show.actors&&<small>当前没有可控制的人物。可以先编辑，人物接入后生效。</small>}
    </section>}
    {(meni||!!clips.length)&&<section className="sub-box externalBox">
    <div className="sub-label"><h3>片段设置</h3></div>
    {!!clips.length&&<div className="ext-roles"><label>片段<select value={index} onChange={e=>select(Number(e.target.value))}>
      {rows.map((r,i)=><option key={i} value={i}>{propNames[r.prop-1]} · {r.first}–{r.last-1} 帧 · 位置 {r.place}</option>)}
      {windows.map((w,i)=><option key={-1-i} value={-1-i}>隐藏 {title(w,i)} · {w.first}–{w.last-1} 帧</option>)}
    </select></label>
    {span&&!meni&&index<0&&<label>隐藏人物<select value={windows[-index-1].place} onChange={e=>change({place:+e.target.value})}>
      {Array.from({length:Math.max(places,windows[-index-1].place??1)},(_,i)=><option key={i} value={i+1}>人物 {i+1}</option>)}
    </select></label>}
    {span&&(['first','last'] as const).map(k=><Nudge live={preview} key={index+':'+k} label={k==='first'?'开始帧':'结束帧（不含）'} value={span[k]} step={1} commit={n=>change({[k]:n})}/>)}
    {row && <>
      <label>道具<select value={row.prop} onChange={e=>change({prop:Number(e.target.value)})}>
        {propNames.map((name,i)=><option key={name} value={i+1}>{name}</option>)}
      </select></label>
      <label>锚点<select value={row.anchor} onChange={e=>change({anchor:Number(e.target.value),movement:0,throwing:false})}>
        {['角色骨骼','跟随镜头','舞台坐标','隐藏','固定在首帧镜头位置'].map((label,i)=>(meni||show.camera||![1,4].includes(i)||row.anchor===i)&&<option key={label} value={i}>{label}</option>)}
      </select></label>
      {row.anchor!==3&&<>
        {row.anchor!==4&&<label>移动方式<select value={row.movement} onChange={e=>{
          const movement=Number(e.target.value)
          const init=movement>=1&&movement<=3&&!(row.movement>=1&&row.movement<=3)
          change({movement,throwing:movement===5,...(init?{ex:row.x,ey:row.y,ez:row.z,erx:row.rx,ery:row.ry,erz:row.rz}:{})})
        }}>{modes.map((label,i)=>(meni||i<5)&&(row.anchor===0||i<4)&&<option key={label} value={i}>{label}</option>)}</select></label>}
        {row.anchor===0&&row.movement!==5&&<>
          <label>动作槽<select value={row.place} onChange={e=>change({place:Number(e.target.value)})}>
            {Array.from({length:Math.max(places,row.place)},(_,i)=><option key={i} value={i+1}>{i+1} 号位</option>)}
          </select></label>
          {row.movement!==6&&<label>绑定骨骼<select value={row.bone} onChange={e=>change({bone:Number(e.target.value)})}>
            <option value={-1}>自动握持</option>
            {Array.from({length:55},(_,i)=><option key={i} value={i}>{bones[i]||'人形骨骼 '+i}</option>)}
          </select></label>}
          {(row.bone===-1||row.movement===6)&&<label><input type="checkbox" checked={row.left} onChange={e=>change({left:e.target.checked})}/> 左手</label>}
        </>}
        {([['x','X 位移'],['y','Y 位移'],['z','Z 位移'],['rx','X 旋转（度）'],['ry','Y 旋转（度）'],['rz','Z 旋转（度）'],
          ['ex','终点 X'],['ey','终点 Y'],['ez','终点 Z'],['erx','终点 X 旋转'],['ery','终点 Y 旋转'],['erz','终点 Z 旋转'],
          ['arcHeight','抛物线高度（米）'],['blendFrames','交接帧数']] as const)
          .filter(([k])=>k==='arcHeight'?row.movement===3:k==='blendFrames'?row.movement===4:!k.startsWith('e')||row.movement>=1&&row.movement<=3)
          .map(([k,label])=><Nudge live={preview} key={index+':'+k} label={label} value={row[k]} step={k==='blendFrames'||k.startsWith('r')||k.startsWith('er')?1:0.01} commit={n=>change({[k]:n})}/>)}
      </>}
      <label><input type="checkbox" checked={row.hideAfter} onChange={e=>change({hideAfter:e.target.checked})}/> 片段后隐藏</label>
    </>}</div>}
    {missingHand>=0&&index!==missingHand&&<p role="alert">第 {missingHand+1} 段缺少原 VMD 手部挂点。</p>}
    {!meni&&row?.anchor===0&&row.place>show.actors&&<p role="alert">人物 {row.place} 尚未接入，骨骼绑定将在该人物可用时显示。</p>}
    {row?.movement===6&&!hasSource&&<p role="alert">动作槽 {row.place} 缺少{row.left?'左':'右'}手 VMD 挂点，请切换动作、持物手或移动方式。</p>}
    {row&&[1,4].includes(row.anchor)&&!show.camera&&<p role="alert">请在演出与轨道中应用镜头，镜头道具才能显示。</p>}
    {missingPrior>=0&&<p role="alert">第 {missingPrior+1} 段交接前需紧接同一道具的角色骨骼片段。</p>}
    {badBlend>=0&&<p role="alert">交接帧数应为 1–{Math.max(10,limit)} 的整数。</p>}
    {row?.anchor===1&&<button className="btn btn-outline" disabled={cursor<=row.first||cursor>=row.last||rows.length>=128||blocked} onClick={()=>{
      checkpoint(true)
      const head={...row,last:cursor}
      const tail={...row,first:cursor,anchor:4,movement:0,throwing:false,hideAfter:true}
      setRows([...rows.map((r,i)=>i===index?head:r),tail]);select(rows.length)
      note('已从当前帧固定到舞台，片段结束后隐藏')
    }}>从当前帧交接到舞台</button>}
    {span&&<div className="btn-row">
      <button className="btn btn-outline" disabled={follow||!valid(span)} onClick={()=>void seek(span.first)}>定位首帧</button>
      <button className="btn btn-outline" disabled={follow||!valid(span)} onClick={()=>void seek(span.last-1)}>定位末帧</button>
      <button className="btn btn-outline" disabled={follow||!valid(span)||span.last>=limit} onClick={()=>void seek(span.last)}>查看结束后</button>
      <button className="btn btn-outline" disabled={cursor>=span.last} onClick={()=>change({first:cursor})}>当前帧设为起点</button>
      <button className="btn btn-outline" disabled={cursor<span.first} onClick={()=>change({last:cursor+1})}>当前帧设为末帧</button>
      <small>{follow?'请在 Motion 中控制进度':'定位时暂停播放'}</small>
    </div>}
    {invalid>=0 && <p role="alert">请检查第 {invalid+1} 个片段的编号和帧范围，同一道具的片段不能重叠。</p>}
    {badWindow>=0&&<p role="alert">请检查{title(windows[badWindow],badWindow)}的隐藏区间，有效帧为 0–{limit-1}，同一人物的区间不能重叠。</p>}
    <div className="btn-row">
      {meni&&<button className="btn btn-outline" disabled={rows.length>=128||blocked} onClick={()=>add()}>从当前帧新增</button>}
      <button className="btn btn-outline" disabled={!row||blocked||rows.length>=128} onClick={()=>add(row)}>复制片段</button>
      {!meni&&index<0&&span&&<button className="btn btn-outline" onClick={()=>{
        checkpoint(true);setWindows(windows.filter((_,i)=>i!==-index-1));select(rows.length?0:-1);note('尚未应用')
      }}>移除隐藏区间</button>}
      <button className="btn btn-outline" disabled={!row} onClick={()=>{checkpoint(true);note("尚未应用");setRows(rows.filter((_,i)=>i!==index));select(rows.length===1?-1:0)}}>移除片段</button>
    </div>
    </section>}
    <section className="sub-box externalBox">
    <div className="sub-label"><h3>预览与保存</h3></div>
    <div className="btn-row">
      <button className="btn btn-outline" disabled={!history.length} onClick={undo}>撤销</button>
      {!preview&&<button className="btn btn-outline" disabled={blocked||follow} onClick={()=>setPreview(true)}>实时预览</button>}
      <button className="btn btn-outline" onClick={()=>void sync({cancel:true})}>{preview?'取消预览':'放弃修改'}</button>
      <button className="btn btn-primary" disabled={blocked} onClick={()=>void sync({cues:rows,visibility:windows},true)}>应用并保存</button>
      <button className="btn btn-outline" onClick={()=>{try{const stored=localStorage.getItem(key);if(stored){
        const data=JSON.parse(stored)
        if(!meni){
          const restored=data.cues.map((c:Cue)=>({...c,prop:propNames.indexOf(data.propNames[c.prop-1])+1}))
          if(restored.some((c:Cue)=>!c.prop)){note('舞台缺少存档中的道具，已保留当前编排');return}
          if([...restored,...data.visibility].some((c:Span)=>c.last>limit)){note('存档超出当前时长，请先延长时间轴');return}
          void sync({cues:restored,visibility:data.visibility})
        }else void sync({cues:Array.isArray(data)?data:data.cues,visibility:data.visibility})
      }else note('没有已保存的编排')}catch(e){onError(String(e))}}}>读取</button>
      <button className="btn btn-outline" onClick={()=>confirm?void sync({reset:true}):setConfirm("reset")}>{confirm?"确认恢复全部片段":"恢复原编排"}</button>
      {confirm&&<button className="btn btn-outline" onClick={()=>setConfirm('')}>取消恢复</button>}
      <span role="status">{notice}</span>
    </div>
    </section>
    </>}
  </fieldset>
}
const projectionDefaults={shadows:true,size:1,shadowAngle:0,shadowLength:100,shadowDensity:100,shadowHeight:0}
type Projection=typeof projectionDefaults
function ProjectionControls({show,stageId,meni,effect}:{
  show:ShowStatus;stageId:string;meni:boolean;effect:(values:object)=>Promise<boolean>
}){
  const key='gakustage.projection.v1.'+stageId
  const snapshot=():Projection=>({
    shadows:!!show.shadows,size:show.size??1,shadowAngle:show.shadowAngle??0,shadowLength:show.shadowLength??100,
    shadowDensity:show.shadowDensity??100,shadowHeight:meni?0:show.shadowHeight??0
  })
  const [value,display]=useState(snapshot)
  const [note,message]=useState('')
  const edits=React.useRef(0)
  const current=React.useRef(snapshot)
  current.current=snapshot
  React.useEffect(()=>{
    if(!edits.current)display(snapshot())
  },[show.shadows,show.size,show.shadowAngle,show.shadowLength,show.shadowDensity,show.shadowHeight])
  async function update(delta:Partial<Projection>,notice=''){
    message('')
    display(v=>({...v,...delta}))
    ++edits.current
    const applied=await effect(delta)
    if(!--edits.current){
      if(applied)message(notice)
      else display(current.current())
    }
  }
  function save(){
    try{localStorage.setItem(key,JSON.stringify(value));message('已保存本舞台的投影设置')}
    catch{message('无法保存投影设置')}
  }
  function restore(){
    try{
      const data=JSON.parse(localStorage.getItem(key)||'null')
      if(!data){message('这个舞台还没有保存的投影设置');return}
      const {shadows,size,shadowAngle,shadowLength,shadowDensity,shadowHeight}=data
      if(typeof shadows!=='boolean'||!Number.isFinite(size)||size<.1||size>3||
         ![shadowAngle,shadowLength,shadowDensity,shadowHeight].every(Number.isInteger)||
         Math.abs(shadowAngle)>180||shadowLength<0||shadowLength>250||shadowDensity<0||shadowDensity>150||Math.abs(shadowHeight)>100)
        throw Error()
      void update({shadows,size,shadowAngle,shadowLength,shadowDensity,shadowHeight:meni?0:shadowHeight},'已读取投影设置')
    }catch{message('投影设置无效，已保留当前值')}
  }
  function range(field:Exclude<keyof Projection,'shadows'>,label:string,lo:number,hi:number,unit='%'){
    const scale=field==='size'?100:1
    const number=Math.round(value[field]*scale)
    return <label>{label} {number}{unit}
      <input aria-label={label} type="range" min={lo} max={hi} value={number}
        onChange={e=>void update({[field]:e.target.valueAsNumber/scale})}/></label>
  }
  return <>
    <label><input type="checkbox" checked={value.shadows} onChange={e=>void update({shadows:e.target.checked})}/> 人物地面投影</label>
    {!meni&&<small>在「材质转移」中将水平部件设为地面，即可接收人物投影。</small>}
    {value.shadows&&<>
      <div className="ext-roles">
        {range('size','投影范围',10,300)}{range('shadowDensity','投影浓度',0,150)}
        {range('shadowAngle','投影方向',-180,180,'°')}{range('shadowLength','投影长度',0,250)}
        {!meni&&range('shadowHeight','地面相对高度',-100,100,' cm')}
      </div>
      <small>投影采样点 {show.contacts??0}{!meni&&' · 高度以人物站立面为零点，只校准投影。'}</small>
    </>}
    <div className="btn-row">
      <button className="btn btn-outline btn-sm" onClick={save}>保存投影</button>
      <button className="btn btn-outline btn-sm" onClick={restore}>读取投影</button>
      <button className="btn btn-outline btn-sm" onClick={()=>void update(projectionDefaults,'已恢复默认投影')}>重置投影</button>
    </div>
    {note&&<small role="status">{note}</small>}
  </>
}

export function ExternalShow({show, pack, meni, follow, onError,time,duration,profile,stageId}:Playback & {pack?:Package}) {
  const durationKey='gakustage.duration.v1.'+stageId
  const [seconds,setSeconds]=useState(()=>{
    if(meni||profile||duration>0)return ''
    try{return localStorage.getItem(durationKey)||''}catch{return ''}
  })
  const limit=show.frameLimit??Math.max(1,Math.ceil(duration*30))
  const [busy,setBusy]=useState(false)
  const [slots,setSlots]=useState(show.motions)
  const [audio,setAudio]=useState(show.audio)
  const [camera,setCamera]=useState(show.camera)
  const [message,setMessage]=useState('')
  const [dirty,setDirty]=useState(false)
  const signature=JSON.stringify([show.motions,show.audio,show.camera])
  const previous=React.useRef(signature)
  React.useEffect(()=>{
    if(previous.current===signature||busy)return
    previous.current=signature
    if(!dirty&&!busy&&!follow){setSlots(show.motions);setCamera(show.camera);setAudio(show.audio)}
  },[signature,dirty,busy,follow])
  const files = pack?.files || []
  const presetKey=meni?'gakustage.tracks.v1.'+pack?.id:'gakustage.tracks.v2.'+stageId
  function trackPreset(save:boolean){
    try{
      if(save){
        localStorage.setItem(presetKey,JSON.stringify({slots:Array.from(slots,v=>v||''),camera,audio}))
        setMessage('轨道选择已保存到本机。')
        return
      }
      const data=JSON.parse(localStorage.getItem(presetKey)||'null')
      if(!data){setMessage('这个舞台包还没有保存的轨道选择。');return}
      if(!Array.isArray(data.slots)||data.slots.length>10||
        [...data.slots,data.audio,data.camera].some(path=>path!==''&&!files.includes(path))){
        setMessage('已保存的文件与当前舞台包不匹配，已保留当前选择。')
        return
      }
      setSlots(data.slots);setAudio(data.audio);setCamera(data.camera)
      setDirty(true);setMessage('已读取，应用后生效。')
    }catch{setMessage('无法访问本机轨道设置。')}
  }
  const active = show.rig?.filter(a=>a.taken ?? a.grounded) ?? []
  const synced = active.filter(a=>a.physicsDriver==="stage" && a.graph?.verified).length
  const options=(folder:string,extension:string)=>files.filter(f=>f.startsWith(folder+'/') && f.endsWith(extension)).sort()
    .map(f=><option key={f} value={f}>{f.slice(folder.length+1)}</option>)
  async function send(method:string,fields:object) {
    onError('')
    try { await requestStage(method,fields,30000); return true }
    catch(e) { onError(String(e));return false }
  }
  const [release,setRelease]=useState(false)
  async function apply(clear=false,keepPosition=false) {
    setBusy(true)
    try {
      const next=clear?[]:Array.from(slots,f=>f||'')
      const params=Object.fromEntries(next.map((file,i)=>['motion'+i,file]))
      if(await send('stage.external.tracks',{ ...params,stageId,keepPosition,camera:clear?'':camera,audio:clear?'':audio })) {
        setDirty(false)
        if(clear){setSlots([]);setAudio('');setCamera('')}
        setRelease(false)
        setMessage(keepPosition?'轨道已更新，保留当前进度和播放状态。':clear?'已释放动作、镜头和音频。':'已切换到新轨道，点击播放舞台开始。')
      }
    } finally {setBusy(false)}
  }
  const effect=(values:object)=>send('stage.external.transport',{stageId,operation:'effects',...values})
  const toggle=(field:'suppressCostumeShadow'|'ground'|'props'|'first'|'second',label:string)=>
    <label><input type="checkbox" checked={!!show[field]} onChange={e=>void effect({[field]:e.target.checked})}/> {label}</label>
  function tuning(key:'lipOffsetMs'|'lipStrength'|'beamStrength',label:string,min:number,max:number,unit='%',fallback=100){
    const value=show[key]??fallback
    return <label>{label} {value}{unit}
      <input aria-label={label} type="range" min={min} max={max} defaultValue={value}
        onChange={e=>void effect({[key]:e.target.valueAsNumber})}/></label>
  }
  const rig=show.rig??[]
  const people=performerOptions(rig)
  const assigned=Array.from({length:10},(_,i)=>rig.find(a=>a.slot===i)?.id??0)
  async function assign(slot?:number,id=0){
    const fields:Record<string,number|boolean>={}
    if(slot===undefined)fields.automatic=true
    else{
      const old=id?assigned.indexOf(id):-1
      if(old>=0)assigned[old]=assigned[slot]
      assigned[slot]=id
      assigned.forEach((v,i)=>fields['actor'+i]=v)
    }
    setBusy(true)
    try{await send('stage.external.transport',{stageId,operation:'cast',...fields})}
    finally{setBusy(false)}
  }
  return <>
    {!profile&&<>
    {show.issue && <p role="alert" className="notice notice-danger">{show.issue}</p>}
    {createPortal(<section className="sub-box externalBox">
    <div className="sub-label"><h3>演出同步</h3>
      <span className="pill">{show.bound} / {show.motions.filter(Boolean).length} 个动作已绑定</span></div>
    <div className="btn-row">
      <span className="pill">摄影人物 {show.actors}</span>
      <span className="pill">{show.cameraActive?'包内镜头':'摄影镜头'}</span>
      <span className="pill">{show.audioReady?'包内音频':'无独立音频'}</span>
      {!!show.directors && <span className="pill">场景时间轴 {show.directors}</span>}
      {!!show.bound && show.rig && <>
        {!!show.autoLayout && <span className="pill">默认错排队形</span>}
        <span className="pill">自动落地 {show.rig.filter(a=>a.grounded).length} / {show.bound}</span>
        <span className="pill">原生物理同步 {synced} / {show.bound}</span>
        {!!show.forces?.active && <span className="pill">{show.forces.linked===show.bound &&
          show.forces.verified===show.forces.managers && !show.forces.shared && show.forces.disabled===show.forces.sources
          ? (show.forces.packageWind ? '已应用包内风力' : '环境外力已隔离') : '环境外力隔离未确认'}</span>}
        {show.rig.some(a=>a.chains>0) && <span className="pill">裙摆碰撞修正已启用</span>}
      </>}
    </div>
    {show.bound>synced && <p className="muted">有 {show.bound-synced} 名角色的物理姿势尚未同步，发束和衣物可能偏离动作。</p>}
    {!show.manualCast&&show.actors<show.motions.length && <p className="muted">已按包内顺序分配现有人物，空缺位置保留。</p>}
    </section>,document.getElementById('external-plugins')!)}
    {createPortal(<section className="sub-box externalBox">
      <div className="sub-label"><h3>动作、镜头与音频</h3><small>{follow?'由 Motion 控制':dirty?'尚未应用':show.bound+' 人已绑定'}</small></div>
      {!meni&&<div className="btn-row">
        <label className="extDuration">编排时长（秒） <input type="number" min={1} max={86400} step="any" value={seconds}
          placeholder={String(duration||60)} onChange={e=>setSeconds(e.target.value)}/></label>
        <button className="btn btn-outline" onClick={async()=>{
          const value=Number(seconds||duration||60)
          if(await send('stage.external.transport',{operation:'duration',stageId,seconds:value})){
            setSeconds('')
            try{localStorage.setItem(durationKey,String(value))}catch{setMessage('时长已应用，本机存储不可用')}
          }
        }}>{duration?'设置时长':'创建时间轴'}</button>
      </div>}
      {!meni&&!duration&&<small>场景没有播放时钟。设置时长后即可编排人物、道具和灯光。</small>}
      {!follow&&show.motions.some(Boolean)&&<div className="track-detail">
        <div className="sub-label"><h3>场景人物绑定</h3>
          <button className="btn btn-outline btn-sm" disabled={busy||!show.manualCast} onClick={()=>void assign()}>恢复自动分配</button></div>
        <small>{!people.length?'未找到场景人物，请先在摄影场景中添加人物。':'选择已占用的人物会交换动作槽。分配仅用于当前场景。'}</small>
        {show.motions.map((file,i)=>{
          const actor=rig.find(a=>a.slot===i)
          return !!file&&<div key={i} className="btn-row">
            <label title={file}>动作 {i+1} <select aria-label={'动作 '+(i+1)+' 的人物'} disabled={busy||!people.length} value={assigned[i]} onChange={e=>void assign(i,Number(e.target.value))}>
              <option value={0}>不绑定</option>
              {people.map(({id,label})=><option key={id} value={id}>{label}</option>)}
            </select></label>
            {actor?.taken?<small>{actor.mouthMatched?'口型写入 '+actor.mouthApplied+'/'+actor.mouthMatched+' · '+Math.round(actor.mouthPeak)+'%':'未匹配口型'}{actor.mouthFailures?' · 写入失败 '+actor.mouthFailures:''}</small>:null}
          </div>
        })}
        <div className="btn-row">{tuning('lipStrength','口型强度',0,200)}{tuning('lipOffsetMs','口型延迟',-500,500,' ms',0)}</div>
        <small>负值提前，正值延后。仅调整嘴部，不移动动作和音频。</small>
      </div>}
      <MediaTimeline show={show} duration={duration} time={time} seek={follow?undefined:f=>seekFrame(f,onError,false,stageId)}/>
      {follow&&<p className="muted">应用轨道将退出 Motion 联动，回到演出开头。</p>}
      {!pack&&<p className="muted">当前场景没有可选择的舞台包轨道。</p>}
      {pack&&<fieldset disabled={busy} className="trackFields" onChange={()=>{setRelease(false);setDirty(true);setMessage('')}}>
      <div className="ext-roles">
        {Array.from({length:Math.min(10,Math.max(1,show.actors,slots.length,meni?10:0))},(_,i)=>
          <label key={i}>人物 {i+1}<select value={slots[i]||''} onChange={e=>{
            const next=[...slots];next[i]=e.target.value;setSlots(next)
          }}><option value="">不接管</option>{options('Motions','.gkclip')}</select></label>)}
        <label>镜头<select value={camera} onChange={e=>setCamera(e.target.value)}><option value="">摄影镜头</option>{options('Cameras','.gkcamera')}</select></label>
        <label>音频<select value={audio} onChange={e=>setAudio(e.target.value)}><option value="">关闭</option>{options('Audio','.wav')}</select></label>
      </div>
      <div className="btn-row">
        {!follow&&<button type="button" className="btn btn-primary" disabled={!dirty} onClick={()=>void apply(false,true)}>应用并保留进度</button>}
        <button type="button" className="btn btn-outline" onClick={()=>void apply()}>应用并回到开头</button>
        {dirty&&<button className="btn btn-outline" onClick={()=>{setSlots(show.motions);setCamera(show.camera);setAudio(show.audio);setDirty(false);setMessage('')}}>放弃选轨修改</button>}
        <button type="button" className="btn btn-outline" onClick={()=>trackPreset(true)}>保存选择</button>
        <button type="button" className="btn btn-outline" onClick={()=>trackPreset(false)}>读取选择</button>
        <button type="button" className="btn btn-outline" disabled={busy} onClick={()=>release?void apply(true):setRelease(true)}>{release?'确认释放动作、镜头和音频':'释放轨道'}</button>
        {release&&<button className="btn btn-outline" onClick={()=>setRelease(false)}>取消释放</button>}
        {message && <span role="status">{message}</span>}
      </div>
    </fieldset>}
    </section>,document.getElementById('external-tracks')!)}
    {createPortal(<ExternalMaterials key={stageId} stageId={stageId}/>,document.getElementById('external-materials')!)}
    </>}
    {createPortal(<section className="sub-box externalBox">
      <h3>{profile?'角色灯光':'灯光与接触阴影'}</h3>
      {!meni&&!show.lightCount&&<small>当前场景未发现可写的角色光照参数，可先编辑并保存灯光。</small>}
      <ExternalLighting time={time} stageId={stageId} meni={meni} limit={limit} seek={follow?undefined:f=>seekFrame(f,onError,profile,stageId)}>
      {meni&&tuning('beamStrength','舞台灯色映射',0,200,'%',65)}
      </ExternalLighting>
      <span className="muted">已写入 {show.lit} 个角色灯光参数</span>
    {!profile && <>
      <ProjectionControls show={show} stageId={stageId} meni={meni} effect={effect}/>
      {meni&&<div className="btn-row">{toggle('ground','地面暗纹')}{toggle('suppressCostumeShadow','隐藏原服装阴影')}</div>}
    </>}
    </section>,document.getElementById('external-effects')!)}
    {(meni||duration>0) && createPortal(<>
      <div className="sub-box externalBox"><div className="btn-row">{!profile&&(meni||!!show.propNames?.length)&&toggle('props','道具轨道')}{meni&&<>{toggle('first','前段人物显隐')}{toggle('second','后段人物显隐')}</>}</div>
      <p className="muted">道具 {show.propCount} · 隐藏人物 {show.hidden}</p></div>
      <PropsEditor stageId={stageId} profile={profile} meni={meni} time={time} duration={duration} show={show} onError={onError} follow={follow}/>
    </>,document.getElementById('external-cues')!)}
  </>
}
