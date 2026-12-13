import React,{useEffect,useRef,useState} from 'react'
import {requestStage} from './app.js'

type Target={name:string;mode:number;floor:number;lamps:number;texture:number;gain:number;rough:number;yaw:number;tile:number;source:number;rgb:number;attached:number;pending:number}
type Data={targets:Target[];skipped:number;error:string}
const label=(t:Target,i:number)=>(t.floor?'地面 '+(i+1)+' · ':'')+t.name
const modes=['原材质','柔光反射','舞台灯倒影','贴图反射']

export function ExternalMaterials({stageId}:{stageId:string}){
  const [data,set]=useState<Data>()
  const [index,select]=useState(0)
  const [both,link]=useState(true)
  const [note,message]=useState('')
  const [waiting,wait]=useState(false)
  const version=useRef(0)
  const latest=useRef(new Map<string,number>())
  const live=useRef(true)
  const queue=useRef(Promise.resolve())
  const request=(params:object={})=>requestStage('stage.external.materials',{stageId,...params})
  const storage='gakustage.materials.v1.'+stageId
  function apply(changes:object[],success='',channel=''){
    if(!channel||!latest.current.has(channel))latest.current.clear()
    const rev=++version.current
    if(channel)latest.current.set(channel,rev)
    message('')
    queue.current=queue.current.then(async()=>{
      try{
        if(channel&&latest.current.has(channel)&&latest.current.get(channel)!==rev)return
        for(const change of changes){
          if(!live.current)return
          await request(change)
        }
        if(rev!==version.current)return
        let next=await request()
        for(let tries=0;tries<6&&next.targets?.some((a:Target)=>a.pending);tries++){
          await new Promise(resolve=>setTimeout(resolve,80))
          if(rev!==version.current)return
          next=await request()
        }
        if(rev!==version.current)return
        if(!next.targets)throw Error('请重新加载 Stage 插件')
        set(next)
        message(next.error||(next.targets.some((a:Target)=>a.pending)?'正在等待舞台更新':success))
      }catch(e){if(rev===version.current)message(String(e))}
      finally{if(rev===version.current)wait(false)}
    })
  }
  useEffect(()=>{live.current=true;apply([]);return ()=>{live.current=false;++version.current}},[stageId])
  const list=data?.targets||[]
  const t=list[index]
  const donors=list.map((item,i)=>({...item,i})).filter(a=>a.texture)
  const floors=list.filter(a=>a.floor)
  const linked=!!t?.floor&&both&&floors.length>1
  function edit(delta:Partial<Target>){
    const value={...t,...delta}
    set({...data!,targets:list.map((a,i)=>i===index||linked&&a.floor?{...a,...delta}:a)})
    apply([{...value,index,floors:linked}],'',linked?'floors':String(index))
  }
  function range(key:'gain'|'rough'|'yaw'|'tile',title:string,lo:number,hi:number){
    return <label className="field-stack">{title} {t[key]}{key==='yaw'?'°':'%'}
      <input aria-label={title} type="range" min={lo} max={hi} value={t[key]} onChange={e=>edit({[key]:e.target.valueAsNumber})}/></label>
  }
  function save(){
    try{
      localStorage.setItem(storage,JSON.stringify(list.map(({name,mode,gain,rough,yaw,tile,rgb,source})=>({name,mode,gain,rough,yaw,tile,rgb,source}))))
      message('已保存本舞台的材质设置')
    }catch{message('无法保存材质设置')}
  }
  function restore(){
    try{
      const saved=JSON.parse(localStorage.getItem(storage)||'null')
      if(!Array.isArray(saved)||saved.length!==list.length||list.some((a,i)=>a.name!==saved[i].name)){
        message('没有与当前舞台匹配的材质设置');return
      }
      wait(true)
      apply(saved.flatMap((v,i)=>v.mode||list[i].mode?[{...v,index:i,floors:false}]:[]),'已读取本舞台设置')
    }catch{message('无法读取材质设置')}
  }
  return <section className="sub-box externalBox">
    <div className="sub-label"><h3>反光层</h3><small>已叠加 {list.filter(a=>a.attached).length} / {list.length}</small></div>
    {t?<fieldset disabled={waiting} className="field-stack" style={{minWidth:0}}>
      <label className="field-stack">目标部件
        <select aria-label="目标部件" value={index} onChange={e=>select(Number(e.target.value))}>
          {list.map((a,i)=><option key={i} value={i}>{a.mode?'● ':''}{label(a,i)}</option>)}
        </select>
      </label>
      {!!t.floor&&floors.length>1&&<label><input type="checkbox" checked={both} onChange={e=>link(e.target.checked)}/> 同步调整全部地面</label>}
      <div className="btn-row">{modes.map((name,mode)=>(mode!==2||!!t.lamps)&&(mode!==3||!!donors.length)&&
        <button key={mode} className={'chip'+(t.mode===mode?' chosen':'')} aria-pressed={t.mode===mode}
          onClick={()=>edit({mode,source:mode===3&&!list[t.source]?.texture?donors[0].i:t.source})}>{name}</button>)}</div>
      {t.mode===3&&<label className="field-stack">反光贴图来源
        <select aria-label="反光贴图来源" value={t.source} onChange={e=>edit({source:Number(e.target.value)})}>
          {donors.map(a=><option key={a.i} value={a.i}>{label(a,a.i)}</option>)}
        </select>
      </label>}
      {t.mode!==0&&<>
        <small>{['','模拟两盏柔光灯，转动角度改变高光位置。','按灯笼和门楼位置映射舞台灯色，跟随演出时间。','将来源材质的主贴图映射到反射方向，保留目标原贴图。'][t.mode]}</small>
        <div className="ext-roles">{range('gain','反光强度',0,200)}{range('rough','粗糙度',0,100)}
          {range('yaw','反射旋转',-180,180)}{t.mode===3&&range('tile','贴图重复',25,400)}</div>
        <div className="btn-row"><label>反光色 <input type="color" value={'#'+t.rgb.toString(16).padStart(6,'0')} onChange={e=>edit({rgb:parseInt(e.target.value.slice(1),16)})}/></label>
          <button className="btn btn-outline btn-sm" onClick={()=>edit({rough:32,gain:85,yaw:0,tile:100,rgb:0xffffff})}>重置参数</button></div>
      </>}
      <div className="btn-row">
        <button className="btn btn-outline btn-sm" onClick={save}>保存材质</button>
        <button className="btn btn-outline btn-sm" onClick={restore}>读取材质</button>
        <button className="btn btn-outline btn-sm" onClick={()=>{wait(true);apply([{reset:true}],'已恢复原材质')}}>移除全部反光层</button>
      </div>
    </fieldset>:<small>{data?'当前场景没有可叠加的单材质不透明网格。':'正在读取舞台材质…'}</small>}
    {!!data?.skipped&&<small>已略过 {data.skipped} 个透明、多材质或不兼容的网格。</small>}
    {note&&<div role="status">{note} <button className="btn btn-outline btn-sm" onClick={()=>apply([])}>刷新</button></div>}
  </section>
}

