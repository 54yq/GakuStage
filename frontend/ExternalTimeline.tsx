import React, { useState } from 'react'
import type { ShowStatus } from './ExternalShow'
import './external-timeline.css'

export type Span = {first:number;last:number}
export type Clip = Span & {label:string; detail:string; id?:number; off?:boolean}
export const groups=['前 7/8','前 10','后 7/8/10']
export const frameOf=(time:number)=>Math.max(0,Math.floor(time*30+.0005))

export function Timeline({clips,frames,time,seek,selected,select,edit}:{
  clips:Clip[];frames:number;time:number;seek?:(frame:number)=>void
  selected?:number;select?:(id:number)=>void;edit?:(span:Span)=>void
}){
  const [zoom,setZoom]=useState(1)
  const drag=React.useRef<{x:number;scale:number;span:Span;edge:string}|null>(null)
  function start(e:React.PointerEvent<HTMLButtonElement>,clip:Clip){
    if(e.button!==0||clip.id===undefined)return
    select?.(clip.id)
    const el=e.currentTarget
    const rect=el.getBoundingClientRect()
    const edge=selected===clip.id&&rect.width>=20?Math.min(9,rect.width/3):0
    el.setPointerCapture(e.pointerId)
    drag.current={x:e.clientX,scale:frames/el.parentElement!.clientWidth,span:{first:clip.first,last:clip.last},
      edge:e.clientX-rect.left<edge?'first':rect.right-e.clientX<edge?'last':'move'}
  }
  function move(e:React.PointerEvent<HTMLButtonElement>){
    const d=drag.current
    if(!d||!e.currentTarget.hasPointerCapture(e.pointerId))return
    const {first,last}=d.span
    const delta=Math.round((e.clientX-d.x)*d.scale)
    const siblings=clips.filter(c=>c.id!==selected&&c.label===clips.find(s=>s.id===selected)?.label)
    const min=Math.max(0,...siblings.filter(c=>c.last<=first).map(c=>c.last))
    const max=Math.min(frames,...siblings.filter(c=>c.first>=last).map(c=>c.first))
    const shift=Math.max(min-first,Math.min(max-last,delta))
    edit?.(d.edge==='first'?{first:Math.max(min,Math.min(last-1,first+delta)),last}:
      d.edge==='last'?{first,last:Math.max(first+1,Math.min(max,last+delta))}:{first:first+shift,last:last+shift})
  }
  const scroll=React.useRef<HTMLDivElement>(null)
  const [scrub,setScrub]=useState<number|null>(null)
  function target(e:React.PointerEvent<HTMLButtonElement>){
    const rect=e.currentTarget.getBoundingClientRect()
    return Math.min(frames-1,Math.max(0,Math.floor((e.clientX-rect.left)/rect.width*frames)))
  }
  const current=scrub??Math.min(frames-1,frameOf(time))
  const percent=(f:number)=>100*Math.max(0,Math.min(frames,f))/frames+'%'
  const lanes=new Map<string,Clip[]>()
  for(const c of clips){
    if(!lanes.has(c.label))lanes.set(c.label,[])
    lanes.get(c.label)!.push(c)
  }
  if(!clips.length||frames<1)return null
  function focus(frame:number){
    const box=scroll.current
    if(!box)return
    box.scrollLeft=box.scrollWidth*frame/frames-box.clientWidth/2
  }
  return <div className="extTimeline">
    <div className="sub-label">
      <strong>{current} 帧 · {(current/30).toFixed(2)} 秒</strong>
      <div className="btn-row">
        {[1,4,12].map(x=><button key={x} className="chip" aria-pressed={zoom===x}
          onClick={()=>{setZoom(x);requestAnimationFrame(()=>focus(clips.find(c=>selected!==undefined&&c.id===selected)?.first??current))}}>{x===1?'全曲':x+'×'}</button>)}
        {zoom>1&&<button className="chip" onClick={()=>focus(current)}>回到播放头</button>}
      </div>
    </div>
    <div className="extSheet">
      <div className="extNames"><span>秒</span>{[...lanes.keys()].map(k=><span key={k} title={k}>{k}</span>)}</div>
      <div className="extScroll" ref={scroll}>
        <div className="extScale" style={{width:zoom*100+'%'}}>
          <button className="extRuler" disabled={!seek} aria-label="按秒定位并暂停"
            onPointerDown={e=>{
              if(e.button!==0||!seek)return
              e.currentTarget.setPointerCapture(e.pointerId)
              setScrub(target(e))
            }}
            onPointerMove={e=>{if(e.currentTarget.hasPointerCapture(e.pointerId))setScrub(target(e))}}
            onPointerUp={e=>{if(e.currentTarget.hasPointerCapture(e.pointerId))seek?.(target(e));setScrub(null)}}
            onLostPointerCapture={()=>setScrub(null)}
            onKeyDown={e=>{
              if(e.key!=='ArrowLeft'&&e.key!=='ArrowRight')return
              e.preventDefault()
              seek?.(Math.max(0,Math.min(frames-1,current+(e.key==='ArrowRight'?1:-1)*(e.shiftKey?30:1))))
            }}>
            {Array.from({length:zoom*4},(_,i)=><span key={i}>{+(frames*i/(120*zoom)).toFixed(1)}</span>)}
          </button>
          {[...lanes].map(([key,items])=><div className="extLane" key={key}>
            {items.map((c,i)=>{
              const tip=c.detail+' · '+c.first+'–'+(c.last-1)+' 帧'
              const style={left:percent(c.first),width:percent(c.last-c.first)}
              const cls='extSegment'+(c.off?' off':current>=c.first&&current<c.last?' now':'')
              return c.id===undefined?<span key={i} className={cls} style={style} title={tip}>{c.detail}</span>:
                <button key={c.id} title={tip} aria-label={tip} aria-pressed={selected===c.id}
                  className={cls} style={style} onClick={()=>select?.(c.id!)}
                  onPointerDown={e=>start(e,c)} onPointerMove={move}
                  onPointerCancel={()=>{if(drag.current)edit?.(drag.current.span)}}
                  onLostPointerCapture={()=>{drag.current=null}} />
            })}
          </div>)}
          <i style={{left:percent(current)}}/>
        </div>
      </div>
    </div>
    <small>{seek?'拖标尺松开后暂停定位，方向键逐帧调整':'进度由 Motion 控制'}{select?' · 点选不跳转，拖动移动片段，放大后可拖两端调整时长':''}</small>
  </div>
}

export function MediaTimeline({show,time,duration,seek}:{show:ShowStatus;time:number;duration:number;seek?:(frame:number)=>void}){
  const clips:Clip[]=[]
  function track(label:string,file:string,seconds?:number){
    if(!file||!seconds)return
    clips.push({label,detail:file+' · '+seconds.toFixed(2)+' 秒',first:0,last:Math.ceil(seconds*30)})
  }
  show.motions.forEach((file,i)=>track('人物 '+(i+1),file,show.motionSeconds?.[i]))
  track('镜头',show.camera,show.cameraSeconds)
  track('音频',show.audio,show.audioSeconds)
  track('场景','场景动画',show.directorSeconds)
  return <Timeline clips={clips} frames={Math.ceil(duration*30)} time={time} seek={seek}/>
}
