import React,{useEffect,useRef,useState} from 'react'
import {requestStage} from './app.js'

type Settings={
  mode:number; gain:number; rough:number; yaw:number; tile:number; source:number; rgb:number
  base:number; brightness:number; floor:number; receive:number
}
type Target=Settings&{
  name:string; key?:string; lamps:number; texture:number; attached:number; pending:number
  tintable:number; overlay:number; nativeFloor:number
}
type Data={targets:Target[];skipped:number;error:string}
const reflection={gain:85,rough:32,yaw:0,tile:100,rgb:0xffffff}
const tint={base:0xffffff,brightness:100}
const original={...reflection,...tint,mode:0,source:-1,floor:0,receive:100}
const defaults=(t:Target):Settings=>({...original,floor:t.nativeFloor})
const fields=Object.keys(original) as (keyof Settings)[]
const settings=(t:Settings)=>Object.fromEntries(fields.map(k=>[k,t[k]])) as Settings
const changed=(t:Target,s=defaults(t))=>fields.some(k=>t[k]!==s[k])
const identity=({name,key}:Target,index:number)=>({name,key,index})
const label=(t:Target,i:number)=>(t.floor?'地面 · ':'')+(i+1)+' · '+t.name
const modes=['关闭反光','柔光反射','舞台灯倒影','贴图反射']
const finishes=[
  {title:'磨砂',rough:88,gain:22},
  {title:'半哑光',rough:52,gain:55},
  {title:'亮面',rough:18,gain:88}
]

// V1 stored only names and texture indices. Match the donor in the original
// order first, then translate both indices into the newly enumerated scene.
function remap(saved:Target[],list:Target[],legacy:boolean){
  if(!Array.isArray(saved)||!saved.length)return
  const mapping=saved.map(entry=>{
    const matches=list.flatMap((t,i)=>(entry.key?t.key===entry.key:t.name===entry.name)?[i]:[])
    return matches.length===1?matches[0]:-1
  })
  const mapped=mapping.filter(i=>i!==-1)
  if(!mapped.length||new Set(mapped).size!==mapped.length)return
  const next=list.slice()
  for(const [i,entry] of saved.entries()){
    const index=mapping[i],t=list[index]
    // V1 included unused, hidden meshes. Refuse missing active entries and
    // texture donors. Do not clear newer base colors when reading V1.
    if(!t){if(legacy&&entry.mode===0)continue;return}
    const value=settings({...t,...entry})
    if(!fields.every(k=>Number.isInteger(value[k]))||value.mode<0||value.mode>3||
       (value.mode===2&&!t.lamps)||(!t.overlay&&(value.floor||value.mode))||
       (!t.tintable&&(value.base!==tint.base||value.brightness!==100))||
       ![0,1].includes(value.floor)||t.nativeFloor&&!value.floor)return
    value.source=mapping[value.source]??-1
    if(value.mode===3&&!list[value.source]?.texture)return
    next[index]={...t,...value}
  }
  return next
}

export const ExternalMaterials=React.memo(function ExternalMaterials({stageId}:{stageId:string}){
  const [data,set]=useState<Data>()
  const [selection,select]=useState(0)
  const [both,link]=useState<boolean>()
  const [query,search]=useState('')
  const [filter,filterBy]=useState('all')
  const [note,message]=useState('')
  const [waiting,wait]=useState(false)
  const version=useRef(0)
  const tail=useRef<{channel:string;skip:boolean}|null>(null)
  const live=useRef(true)
  const queue=useRef(Promise.resolve())
  const history=useRef<{list:Target[];channel:string;time:number}[]>([])
  const request=(params:object={})=>requestStage('stage.external.materials',{stageId,...params})
  const storage='gakustage.materials.v2.'+stageId
  function apply(changes:object[],success='',channel=''){
    // Only adjacent, unsent changes to the same control can supersede one another.
    if(channel&&tail.current?.channel===channel)tail.current.skip=true
    const task={channel,skip:false}
    tail.current=task
    const rev=++version.current
    message('')
    queue.current=queue.current.then(async()=>{
      try{
        if(task.skip||!live.current)return
        let next
        for(const change of changes){
          if(!live.current)return
          next=await request(change)
        }
        if(rev!==version.current)return
        if(!next?.targets)next=await request()
        for(let tries=0;tries<6&&next.targets?.some((a:Target)=>a.pending);tries++){
          await new Promise(resolve=>setTimeout(resolve,80))
          if(rev!==version.current)return
          next=await request()
        }
        if(rev!==version.current)return
        if(!next.targets)throw Error('请重新加载 Stage 插件')
        set(next)
        message(next.error||(next.targets.some((a:Target)=>a.pending)?'正在等待舞台更新':success))
      }catch(e){
        if(rev!==version.current)return
        // A multi-target operation can stop after only some of the edits.
        try{const next=await request();if(rev===version.current&&next.targets)set(next)}catch{}
        if(rev===version.current)message(String(e))
      }finally{if(rev===version.current)wait(false)}
    })
  }
  useEffect(()=>{live.current=true;apply([]);return ()=>{live.current=false;++version.current}},[stageId])
  const list=data?.targets||[]
  const needle=query.trim().toLowerCase()
  const choices=list.flatMap((a,i)=>label(a,i).toLowerCase().includes(needle)&&
    (filter==='all'||(filter==='floor'?a.floor:changed(a)))?[i]:[])
  const index=choices.includes(selection)?selection:choices[0]
  const t=list[index]
  const donors=list.flatMap((a,i)=>a.texture?[i]:[])
  const floors=list.filter(a=>a.floor)
  const linked=!!t?.floor&&(both??floors.every(a=>a.nativeFloor))&&floors.length>1
  const lamps=!!t?.lamps&&(!linked||floors.every(a=>a.lamps))
  function remember(channel=''){
    const time=Date.now(),stack=history.current
    const last=stack[stack.length-1]
    if(channel&&last?.channel===channel&&time-last.time<500)last.time=time
    else stack.push({list,channel,time})
    if(stack.length>20)stack.shift()
  }
  function edit(delta:Partial<Settings>,control=''){
    const floors=linked&&delta.floor===undefined
    const channel=control?(floors?'floors':index)+':'+control:''
    remember(channel)
    select(index)
    set({...data!,targets:list.map((a,i)=>i===index||floors&&a.floor?
      {...a,...delta,receive:a.nativeFloor?a.receive:(delta.receive??a.receive)}:a)})
    apply([{...identity(t,index),...delta,floors}],'',channel)
  }
  function reflectionMode(mode:number):Partial<Settings>{
    return mode===3?{mode,source:list[t.source]?.texture?t.source:donors[0]}:{mode}
  }
  function finish(rough:number,gain:number){
    const mode=t.mode===2&&!lamps?1:t.mode||(lamps?2:1)
    edit({...reflectionMode(mode),rough,gain})
  }
  function batch(next:Target[],success:string,undo=false){
    const changes=next.flatMap((a,i)=>changed(list[i],a)?[{...identity(a,i),...settings(a)}]:[])
    if(!undo&&changes.length)remember()
    wait(true)
    apply(changes,success)
  }
  function range(key:'gain'|'rough'|'yaw'|'tile'|'brightness'|'receive',title:string,lo:number,hi:number){
    return <label>{title} {t[key]}{key==='yaw'?'°':'%'}
      <input aria-label={title} type="range" min={lo} max={hi} value={t[key]} onChange={e=>edit({[key]:e.target.valueAsNumber},key)}/></label>
  }
  function color(key:'rgb'|'base',title:string){
    return <label>{title} <input type="color" aria-label={title} value={'#'+t[key].toString(16).padStart(6,'0')}
      onChange={e=>edit({[key]:parseInt(e.target.value.slice(1),16)},key)}/></label>
  }
  function save(){
    try{
      localStorage.setItem(storage,JSON.stringify(list.map(a=>({key:a.key,name:a.name,...settings(a)}))))
      message('已保存本舞台的材质设置')
    }catch{message('无法保存材质设置')}
  }
  function restore(){
    try{
      const current=localStorage.getItem(storage)
      const saved=JSON.parse(current??localStorage.getItem('gakustage.materials.v1.'+stageId)??'null')
      const next=remap(saved,list,current===null)
      if(!next){message(saved?'材质或贴图来源无法唯一匹配，已保留当前设置。':'本舞台还没有保存的材质设置。');return}
      batch(next,'已读取本舞台设置')
    }catch{message('无法读取材质设置')}
  }
  if(list.length && list[0].overlay===undefined)
    return <p className="notice">界面已更新。请重启游戏后再调整外部舞台材质。</p>
  return <section className="sub-box externalBox">
    <div className="sub-label"><h3>材质与地面</h3><small>已叠加 {list.filter(a=>a.attached).length} / {list.length}</small></div>
    {list.length?<fieldset disabled={waiting} className="field-stack">
      <div className="ext-roles">
        <input type="search" aria-label="搜索材质" placeholder="搜索部件或材质名" value={query} onChange={e=>search(e.target.value)}/>
        <select aria-label="筛选材质" value={filter} onChange={e=>filterBy(e.target.value)}>
          <option value="all">全部部件 · {list.length}</option>
          <option value="floor">地面 · {floors.length}</option>
          <option value="edited">已修改 · {list.filter(a=>changed(a)).length}</option>
        </select>
      </div>
      {t?<><label className="field-stack">目标部件
        <select aria-label="目标部件" title={t.name} value={index} onChange={e=>select(Number(e.target.value))}>
          {choices.map(i=><option key={i} value={i}>{changed(list[i])?'● ':''}{label(list[i],i)}</option>)}
        </select>
      </label>
      {!!t.overlay&&<div className="btn-row">
        {t.nativeFloor?<span className="pill">自带地面投影</span>:
          <label><input type="checkbox" checked={!!t.floor} onChange={e=>edit({floor:Number(e.target.checked)})}/> 设为地面</label>}
        {!!t.floor&&floors.length>1&&<label><input type="checkbox" checked={linked} onChange={e=>link(e.target.checked)}/> 同步调整全部地面</label>}
      </div>}
      {!!t.tintable&&<div className="track-detail">
        <div className="btn-row">{color('base','底色')}{range('brightness','亮度',0,200)}
          <button className="btn btn-outline btn-sm" onClick={()=>edit(tint)}>恢复底色和亮度</button>
        </div>
      </div>}
      {t.overlay?<div className="track-detail">
        {!!t.floor&&<>
          <div className="btn-row"><strong>地面质感</strong>
            {finishes.map(({title,rough,gain})=><button key={title} className="btn btn-outline btn-sm"
              onClick={()=>finish(rough,gain)}>{title}</button>)}
          </div>
          {!t.nativeFloor&&<>
            {range('receive','阴影接收强度',0,150)}
            <small>关闭反光也能接收投影。方向、范围和高度在灯光面板调整。</small>
          </>}
        </>}
        <div className="chips">{modes.map((name,mode)=>(mode!==2||lamps||t.mode===2)&&(mode!==3||!!donors.length)&&
          <button key={mode} className={t.mode===mode?'chosen':''} aria-pressed={t.mode===mode} disabled={mode===2&&!lamps}
            onClick={()=>edit(reflectionMode(mode))}>{name}</button>)}</div>
        {!!t.lamps&&!lamps&&<small>取消同步调整全部地面后，可单独选择舞台灯倒影。</small>}
        {t.mode===3&&<label className="field-stack">反光贴图来源
          <select aria-label="反光贴图来源" value={t.source} onChange={e=>edit({source:Number(e.target.value)})}>
            {donors.map(i=><option key={i} value={i}>{label(list[i],i)}</option>)}
          </select>
        </label>}
        {t.mode!==0&&<>
          <small>{['','模拟两盏柔光灯，旋转可改变高光位置。','按灯笼和门楼位置映射舞台灯色，跟随演出时间。','将来源材质的主贴图映射到反射方向，保留目标原贴图。'][t.mode]}</small>
          <div className="ext-roles">{range('gain','反光强度',0,200)}{range('rough','粗糙度',0,100)}
            {range('yaw','反射旋转',-180,180)}{t.mode===3&&range('tile','贴图重复',25,400)}</div>
          <div className="btn-row">{color('rgb','反光色')}
            <button className="btn btn-outline btn-sm" onClick={()=>edit(reflection)}>重置反光参数</button></div>
        </>}
      </div>:<small>此材质槽仅支持底色和亮度。反光和地面投影需要单材质不透明网格。</small>}
      </>:<div className="btn-row"><small>没有匹配的部件</small>
        <button className="btn btn-outline btn-sm" onClick={()=>{search('');filterBy('all')}}>清除筛选</button>
      </div>}
      <div className="btn-row">
        <button className="btn btn-outline btn-sm" onClick={save}>保存材质</button>
        <button className="btn btn-outline btn-sm" onClick={restore}>读取材质</button>
        <button className="btn btn-outline btn-sm" disabled={!history.current.length}
          onClick={()=>batch(history.current.pop()!.list,'已撤销上次材质修改',true)}>撤销</button>
      </div>
      <div className="btn-row">
        <button className="btn btn-outline btn-sm" disabled={!t||!changed(t)} onClick={()=>edit(defaults(t))}>恢复此部件</button>
        <button className="btn btn-outline btn-sm" disabled={!list.some(a=>a.mode)}
          onClick={()=>batch(list.map(a=>({...a,mode:0})),'已保留底色与地面投影')}>移除全部反光层</button>
        <button className="btn btn-outline btn-sm" disabled={!list.some(a=>changed(a))}
          onClick={()=>{remember();wait(true);apply([{reset:true}],'已恢复全部材质，可撤销')}}>恢复全部材质</button>
      </div>
    </fieldset>:<small>{data?'当前场景没有可调整的材质。':'正在读取舞台材质…'}</small>}
    {!!data?.skipped&&<small>已略过 {data.skipped} 个不兼容的目标。</small>}
    {note&&<div role="status">{note} <button className="btn btn-outline btn-sm" onClick={()=>apply([])}>刷新</button></div>}
  </section>
})

