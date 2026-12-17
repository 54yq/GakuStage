import React,{useState} from 'react'
import {requestStage} from './app.js'
import {frameOf} from './ExternalTimeline'

type Key={frame:number;r:number;g:number;b:number}
type Settings={fixed:boolean;grade:boolean;color:number;strength:number;follow:boolean;ambient:number;lamps:{rgb:number;power:number;x:number;y:number}[];keys:Key[]}
const hex=(rgb:number)=>'#'+rgb.toString(16).padStart(6,'0')
const swatch=(k:Key)=>'rgb('+[k.r,k.g,k.b].map(x=>Math.round(255*x)).join(',')+')'
export function ExternalLighting({time,seek,children,stageId,meni,limit}:{stageId:string;meni:boolean;limit:number;time:number;seek?:(frame:number)=>void;children:React.ReactNode}){
  const store=meni?'gakustage.meni.lighting.v1':'gakustage.external.lighting.v1.'+stageId
  const tintStore=meni?'gakustage.meni.tint.v1':'gakustage.external.tint.v1.'+stageId
  const end=Math.max(1,limit-1)
  const [data,setData]=useState<Settings>()
  const [index,select]=useState(0)
  const [notice,note]=useState('')
  const [waiting,wait]=useState(true)
  const [confirm,ask]=useState(false)
  const queue=React.useRef(Promise.resolve())
  const revision=React.useRef(0)
  const request=(args:object)=>requestStage('stage.external.lighting',{...args,stageId})
  async function load(args:object={}){
    wait(true)
    ask(false)
    ++revision.current
    try{
      await queue.current
      const next=await request(args)
      if(!next.keys?.length||next.lamps?.length!==3)throw new Error('请重新加载 Stage 插件')
      setData(next);select(0);note('')
    }catch(e){note(String(e))}finally{wait(false)}
  }
  React.useEffect(()=>{void load();return ()=>{++revision.current}},[])
  if(!data)return <div role="status">{waiting?'读取灯光…':notice}{!waiting&&<button className="btn btn-outline" onClick={()=>void load()}>重试</button>}</div>
  const {fixed,lamps,keys}=data
  const frame=Math.min(end,frameOf(time))
  const key=keys[index]
  function update(change:Partial<Settings>){
    const settings={...data!,...change}
    setData(settings);ask(false)
    const id=++revision.current
    queue.current=queue.current.then(async()=>{
      if(id!==revision.current)return
      try{
        await request({settings})
        if(id===revision.current)note('已应用，尚未保存')
      }catch(e){if(id===revision.current)note('未应用 · '+String(e))}
    })
  }
  function add(){
    const right=keys.findIndex(k=>k.frame>=frame)
    if(right>=0&&keys[right].frame===frame){select(right);return}
    const at=right<0?keys.length:right
    const a=keys[Math.max(0,at-1)],b=keys[Math.min(keys.length-1,at)]
    const t=a===b?0:(frame-a.frame)/(b.frame-a.frame)
    const sample=(k:'r'|'g'|'b')=>a[k]+(b[k]-a[k])*t
    const list=keys.slice()
    list.splice(at,0,{frame,r:sample('r'),g:sample('g'),b:sample('b')})
    update({keys:list});select(at)
  }
  function range(label:string,value:number,commit:(n:number)=>void,lo=0,hi=300){
    return <label>{label} {value}{lo<0?'°':'%'}<input aria-label={label} type="range" min={lo} max={hi}
      value={value} onChange={e=>commit(e.target.valueAsNumber)}/></label>
  }
  return <fieldset className="trackFields" disabled={waiting}>
    <div className="track-detail">
      <div className="btn-row">
        <label><input type="checkbox" checked={data.grade} onChange={e=>update({grade:e.target.checked})}/> 舞台调色板</label>
        <input type="color" aria-label="舞台颜色" value={hex(data.color)} onChange={e=>update({grade:true,color:parseInt(e.target.value.slice(1),16)})}/>
        {['#e0b8d6','#ffcf99','#b6dfff','#acf1ce','#c7baff','#ffffff'].map(c=>
          <button type="button" key={c} className="chip" aria-label={'舞台颜色 '+c} aria-pressed={data.grade&&hex(data.color)===c}
            style={{backgroundColor:c}} onClick={()=>update({grade:true,color:parseInt(c.slice(1),16)})}/>)}
      </div>
      <div className="btn-row">
        <button className="btn btn-outline btn-sm" onClick={()=>{try{
          localStorage.setItem(tintStore,JSON.stringify({value:data.grade,color:data.color,strength:data.strength}))
          note('已保存调色')
        }catch{note('无法保存调色')}}}>保存调色</button>
        <button className="btn btn-outline btn-sm" onClick={()=>{try{
          const t=JSON.parse(localStorage.getItem(tintStore)||'null')
          if(typeof t?.value==='boolean'&&Number.isInteger(t.color)&&Number.isInteger(t.strength))
            update({grade:t.value,color:t.color,strength:t.strength})
          else note('暂无已保存的调色')
        }catch{note('无法读取调色')}}}>读取调色</button>
        <button className="btn btn-outline btn-sm" onClick={()=>update({grade:false,color:0xe0b8d6,strength:100})}>恢复原色</button>
      </div>
      {range('调色强度',data.strength,strength=>update({strength,grade:true}),0,200)}
      <div className="btn-row">
        <label><input type="checkbox" checked={!fixed&&data.follow} onChange={e=>update({fixed:false,follow:e.target.checked})}/> 角色跟随舞台调光</label>
        <label><input type="checkbox" checked={fixed} onChange={e=>update({fixed:e.target.checked})}/> 角色固定打光</label>
      </div>
      <fieldset className="trackFields" disabled={fixed||!data.follow}>
        {range('跟随调光强度',data.ambient,ambient=>update({ambient}),0,200)}
      </fieldset>
    </div>
    {fixed?<div className="track-detail">
      <small>以接入时的角色灯光为基准。方向为相对角度，白色、100% 和 0° 保留原值。</small>
      {lamps.map((lamp,i)=>{
        const name=['主光','补光','轮廓光'][i]
        const set=(fields:Partial<typeof lamp>)=>update({lamps:lamps.map((l,j)=>i===j?{...l,...fields}:l)})
        return <div className="btn-row" key={name}>
          <input type="color" aria-label={name+'颜色'} value={hex(lamp.rgb)} onChange={e=>set({rgb:parseInt(e.target.value.slice(1),16)})}/>
          {range(name,lamp.power,power=>set({power}))}
          {i!==1&&<>{range(name+' X',lamp.x,x=>set({x}),-180,180)}{range(name+' Y',lamp.y,y=>set({y}),-180,180)}</>}
        </div>
      })}
    </div>:<>
      {children}
      <details className="ext-files">
        <summary>角色调光时间轴 · {keys.length} 个关键帧</summary>
        <div className="track-detail">
          <div className="lightStrip" style={{background:'linear-gradient(to right,'+keys.map(k=>swatch(k)+' '+k.frame*100/end+'%').join(',')+')',backgroundColor:swatch(keys[0])}}>
            <i style={{left:frame*100/end+'%'}}/>
          </div>
          <select aria-label="灯光关键帧" value={index} onChange={e=>select(+e.target.value)}>
            {keys.map((k,i)=><option key={k.frame} value={i}>{k.frame} 帧 · {(k.frame/30).toFixed(2)} 秒</option>)}
          </select>
          <div className="btn-row">
            <button className="btn btn-outline" disabled={!seek} onClick={()=>seek?.(key.frame)}>定位关键帧</button>
            <button className="btn btn-outline" disabled={keys.length>=256} onClick={add}>{keys.some(k=>k.frame===frame)?'选中当前帧':'在当前帧插入'}</button>
            <button className="btn btn-outline" disabled={keys.length===1} onClick={()=>{update({keys:keys.filter((_,i)=>i!==index)});select(Math.max(0,index-1))}}>移除关键帧</button>
          </div>
          {(['r','g','b'] as const).map((c,i)=><div className="btn-row" key={c}>
            {range(['红','绿','蓝'][i],Math.round(key[c]*100),v=>update({keys:keys.map((k,j)=>j===index?{...k,[c]:v/100}:k)}))}
          </div>)}
        </div>
      </details>
    </>}
    <div className="btn-row">
      <button className="btn btn-outline" onClick={()=>{try{localStorage.setItem(store,JSON.stringify(data));note('已保存调色、跟光和固定打光')}catch{note('无法保存灯光')}}}>保存灯光</button>
      <button className="btn btn-outline" onClick={()=>{try{const value=localStorage.getItem(store);if(value)void load({settings:{ambient:Number(localStorage.getItem(meni?"gakustage.ambient":"gakustage.ambient."+stageId)??100),...JSON.parse(value)}});else note('暂无灯光存档')}catch{note('无法读取灯光')}}}>读取灯光</button>
      <button className="btn btn-outline" onClick={()=>confirm?void load({reset:true}):ask(true)}>{confirm?'确认恢复两种模式':'恢复原灯光'}</button>
      {confirm&&<button className="btn btn-outline" onClick={()=>ask(false)}>取消</button>}
      <span role="status">{notice}</span>
    </div>
  </fieldset>
}
