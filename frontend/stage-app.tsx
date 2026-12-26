import React, { useEffect, useState } from 'react'
import { createPortal } from 'react-dom'
import { ExternalShow, PackageFiles, Nudge, type ShowStatus, type Package } from './ExternalShow'
import { createRoot } from 'react-dom/client'
import { ExternalStagePage } from './ExternalStagePage'
import './panel.css'
import './stage-filter.css'
import './compact-dock.css'
import './lyric-editor.css'
import './hero-banner.css'
import { changeStage, currentStageStatus, setPackageLabels, requestStage } from './app.js'

type StageStatus = { time:number; duration:number; externalProfile?:string; external?:ShowStatus; sourceKind: number; mountStatus: number; activeStageId: string
  meni: boolean; meniFollow: boolean; meniMotion: boolean; meniColor: number
  meniStrength: number; meniGrade: boolean; meniMaterials: number; meniPlacement: number[]
}

function MeniControls({ stage, onError }: { stage: StageStatus; onError: (message: string) => void }) {
  const [confirmFollow,setConfirmFollow]=useState(false)
  const [placeNote,setPlaceNote]=useState('')
  const [place, setPlace] = useState(stage.meniPlacement)
  async function send(operation: string, fields: object) {
    onError('')
    try {
      await requestStage('stage.meni.transport', { operation, ...fields })
    } catch (e) {
      onError(String(e))
      setPlace(stage.meniPlacement)
    }
  }
  const placementQueue=React.useRef<{busy:boolean;next?:number[]}>({busy:false})
  useEffect(()=>()=>{placementQueue.current.next=undefined},[])
  async function move(values: number[]) {
    setPlaceNote('')
    setPlace(values)
    const queue=placementQueue.current
    queue.next=values
    if(queue.busy)return
    queue.busy=true
    try {
      while(queue.next){
        const [x,y,z,yaw]=queue.next
        queue.next=undefined
        await send('place', { x,y,z,yaw })
      }
    } finally {queue.busy=false}
  }
  return <>
    {createPortal(<section className="sub-box externalBox">
    <div className="card-head"><h3>播放控制 · {stage.meniFollow?'Motion 联动':'Stage 独立'}</h3>
      {stage.meniFollow?<button className="btn btn-outline" onClick={()=>void send('follow',{value:false})}>切回 Stage 独立控制</button>:
        <div className="btn-row">
          <button className="btn btn-outline" onClick={()=>{
            if(!confirmFollow){setConfirmFollow(true);return}
            setConfirmFollow(false);void send('follow',{value:true})
          }}>{confirmFollow?'释放包内轨道并联动':'使用 Motion 联动'}</button>
          {confirmFollow&&<button className="btn btn-outline" onClick={()=>setConfirmFollow(false)}>取消</button>}
        </div>}
    </div>
    <p className="muted">{stage.meniFollow ? stage.meniMotion ? '由 Motion 控制播放和进度，轨道镜头自动处理前景遮挡。' :
      '等待 Motion 加载动作，舞台停在起点。' : confirmFollow?'联动会暂停播放并释放动作、镜头和音频。切回后需要重新应用轨道。':'使用舞台时间轴独立播放。'}</p>
    </section>,document.getElementById('external-plugins')!)}
    {createPortal(<section className="sub-box externalBox">
    <div className="sub-label">
      <h3>位置与朝向</h3>
      <button className="btn btn-outline btn-sm" onClick={() => move([0,0,0,0])}>恢复初始位置</button>
    </div>
    <div className="meni-position">{['X（厘米）','Y（厘米）','Z（厘米）','朝向（度）'].map((label,i) =>
      <Nudge live key={label} label={label} value={place[i]} limit={i===3?180:2000} step={1}
        commit={n=>move(place.map((v,j)=>i===j?n:v))}/>)}</div>
    <p className="muted">以接入时的脚下位置为基准。Y 正值升高，负值降低。朝向绕竖轴旋转。</p>
    <div className="btn-row">
      <button className="btn btn-outline" onClick={()=>{
        try{localStorage.setItem('gakustage.meni.place.v1',JSON.stringify(place));setPlaceNote('已保存到本机')}
        catch{setPlaceNote('无法保存定位')}
      }}>保存定位</button>
      <button className="btn btn-outline" onClick={()=>{
        try{
          const values=JSON.parse(localStorage.getItem('gakustage.meni.place.v1')||'null')
          if(Array.isArray(values)&&values.length===4&&values.every((v,i)=>Number.isInteger(v)&&Math.abs(v)<=(i===3?180:2000))) move(values)
          else setPlaceNote('暂无已保存的定位')
        }catch{setPlaceNote('无法读取定位')}
      }}>读取定位</button>
      <span role="status">{placeNote}</span>
    </div>
    <small>左右拖动数值 · Shift 精调 · Ctrl / Alt 加速 · Esc 取消</small>
    </section>,document.getElementById('external-alignment')!)}
  </>
}

function ExternalStage() {
  const [stage, setStage] = useState<StageStatus | null>(currentStageStatus)
  const [library,setLibrary] = useState<Package[]>([])
  const [packages, setPackages] = useState<string[] | null>(null)
  const [meniScene, setMeniScene] = useState<boolean>()
  const [error, setError] = useState('')
  const [switching, setSwitching] = useState(false)

  async function refreshPackages() {
    const catalog = await requestStage('stage.packages.list')
    setLibrary(catalog.library || [])
    setPackageLabels(catalog.library || [])
    setMeniScene(catalog.meniScene)
    setPackages(catalog.packages)
  }

  useEffect(() => {
    const listener = (event: Event) => setStage((event as CustomEvent<StageStatus>).detail)
    document.addEventListener('stage-status', listener)
    setStage(currentStageStatus())
    void refreshPackages().catch(error => setError(error.message))
    return () => document.removeEventListener('stage-status', listener)
  }, [])

  async function command(action: string, fields: { value?: string | boolean } = {}) {
    setError('')
    try {
      if (action === 'externalStage.openFolder') {
        await requestStage('stage.packages.openFolder', {id:fields.value || ''})
      } else if (action === 'externalStage.importBundle') {
        await refreshPackages()
      } else if (action === 'externalStage.play') {
        setSwitching(true)
        return await changeStage('stage.external.playPackage',{fileName:fields.value})
      } else if (action === 'externalStage.mount') {
        const fileName = typeof fields.value === 'string' ? fields.value : ''
        setSwitching(true)
        return await changeStage(fileName ? 'stage.mountExternal' : 'stage.mountMeniGeometry',
          fileName ? { fileName } : {}, async () => {
            await requestStage('stage.packages.select', { fileName })
          })
      } else if (action === 'externalStage.enable' && fields.value === false) {
        setSwitching(true)
        return await changeStage('stage.unmount')
      } else return false
      return true
    } catch (error) {
      setError(error instanceof Error ? error.message : String(error))
      return false
    } finally {
      setSwitching(false)
    }
  }

  const pack=library.find(p=>p.id===(stage?.externalProfile?.split('/')[0]||(stage?.meni?'meni-shuki-rush':stage?.activeStageId?.split('/')[0])))
  return (
    <div className="stage-stack">
      {stage?.mountStatus===1 && (stage.sourceKind===2 || stage.externalProfile) && createPortal(
        <section className="sub-box externalBox">
          <div className="sub-label"><h3>舞台包管理</h3>
            <div className="btn-row">
            <button type="button" className="btn btn-outline" onClick={()=>void command('externalStage.importBundle')}>刷新目录</button>
            <button type="button" className="btn btn-outline" onClick={()=>void command('externalStage.openFolder')}>打开目录</button>
            </div>
          </div>
          {pack?<PackageFiles key={pack.id} pack={pack} open={()=>void command('externalStage.openFolder',{value:pack.id})}/>:<p className="muted">当前加载的是独立场景。</p>}
        </section>,document.getElementById('external-plugins')!)}
      {error && <p role="alert" className="notice notice-danger">{error}</p>}
      {stage?.external && stage.mountStatus === 1 && (stage.sourceKind === 2 || stage.externalProfile) &&
        createPortal(<>
          {error && <p role="alert" className="notice notice-danger">{error}</p>}
          <ExternalShow stageId={stage.activeStageId} profile={!!stage.externalProfile} time={stage.time} duration={stage.duration} key={stage.sourceKind+':'+stage.activeStageId} show={stage.external} meni={stage.meni} follow={stage.meniFollow} onError={setError} pack={pack}/>
          {stage.meni && <MeniControls key={'meni:'+stage.activeStageId} stage={stage} onError={setError} />}
        </>, document.getElementById('external-console')!)}
      <ExternalStagePage library={library} packages={packages} meniScene={meniScene} command={command}
        status={stage?.sourceKind === 2 || stage?.externalProfile ? stage.mountStatus : 0}
        activeStageId={stage?.activeStageId ?? ''} switching={switching || stage?.mountStatus === 2} />
    </div>
  )
}

createRoot(document.getElementById('external-stage-root')!).render(<ExternalStage />)
