export function initMovie(request,onSaved) {
  let active = false, timer, inFlight = false, checked = false, queued
  const get = id => document.getElementById(id)
  const [still, movie, work, action, fps, sound, result, label, time, format, stats] =
    ['mode-still','mode-movie','movie-work','movie-toggle','movie-rate','movie-audio',
      'movie-result','movie-label','movie-time','movie-format','movie-stats'].map(get)
  const nav = document.querySelector('[data-page="photo"]')
  const [source, size, width, height, container, encoder] =
    ['source','size','width','height','container','encoder'].map(id => get('movie-'+id))
  const [mode,begin,end,markIn,markOut,all,span] =
    ['mode','in','out','mark-in','mark-out','all','span'].map(id=>get('movie-'+id))
  const control=get('movie-control'),mbps=get('movie-mbps'),kbps=get('movie-kbps')
  const peak=get('movie-peak'),cq=get('movie-cq')
  const picks=[0,1,2].map(i=>get('movie-pick-'+i))
  const vbr=()=>control.value==='vbr',custom=()=>control.value==='cq'
  const target=()=>control.value==='target'||vbr()
  const baseCq=()=>encoder.value==='hevc_nvenc'?14:18
  const valid=(field,min,max)=>Number.isInteger(field.valueAsNumber)&&field.valueAsNumber>=min&&field.valueAsNumber<=max
  function suggestions(){
    const nv=encoder.value==='auto'||encoder.value.endsWith('_nvenc')
    const option=Array.from(control.options).find(o=>o.value==='cq')
    if(option)option.disabled=!nv
    if(!nv && custom())control.value='quality'
    const preset=encoder.value==='auto'?'优先 H.264 CQ 18 · HEVC CQ 14':nv?'CQ '+baseCq():
      encoder.value.endsWith('_amf')?'CQP 18':encoder.value.endsWith('_qsv')?'全局质量 18':'CRF 18'
    const quality=Array.from(control.options).find(o=>o.value==='quality')
    if(quality)quality.text='画质优先 · '+(encoder.value==='auto'?'自动':preset)
    get('movie-preset').textContent='预设  '+preset
    get('movie-preset').hidden=target()||custom()
    get('movie-rate-box').hidden=!target()
    get('movie-peak-box').hidden=!vbr()
    get('movie-cq-box').hidden=!custom()
    get('movie-rate-title').textContent=vbr()?'平均（Mbps）':'码率（Mbps）'
    peak.disabled=active||!vbr()
    cq.disabled=active||!custom()
    get('movie-suggestions').hidden=active||(!target()&&!custom())
    if(active||(!target()&&!custom()))return
    const h=size.value==='custom'?Math.sqrt(width.valueAsNumber*height.valueAsNumber*9/16):Number(size.value)||1080
    const hevc=encoder.value.startsWith('hevc')||encoder.value==='libx265'
    const base=h<=720?6:h<=1080?12:h<=1440?20:h<=1602?25:40
    const rate=Math.min(120,Math.round(base*(Number(fps.value)<=30 ? 0.65 : Number(fps.value)<=60 ? 1 : 1.5)*(hevc?1:1.5)))
    const q=baseCq()
    get('movie-suggest-title').textContent=custom()?'推荐 CQ · 越小越清晰':
      (size.value==='source'?'按 1080p 参考':'推荐')+(vbr()?' · 平均 / 峰值 Mbps':' · Mbps')
    picks.forEach((button,i)=>{
      const step=rate>=40?5:1
      const n=custom()?[q+4,q,q-3][i]:Math.round(rate*[2/3,1,4/3][i]/step)*step
      const limit=Math.min(200,Math.round(n*[1.5,5/3,1.75][i]/step)*step)
      button.textContent=(i===0?'省空间':i===1?(custom()?'默认':'均衡'):'高画质')+' '+n+(vbr()?' / '+limit:'')
      button.setAttribute('aria-pressed',String(custom()?cq.valueAsNumber===n:mbps.valueAsNumber===n&&(!vbr()||peak.valueAsNumber===limit)))
      button.onclick=()=>{
        if(custom())cq.value=n
        else {mbps.value=n;if(vbr())peak.value=limit}
        remember();estimate()
      }
    })
  }
  const lossless=()=>kbps.value==='alac' && sound.value!=='mute'
  const audioLabel=()=>sound.value==='mute'?'静音':lossless()?'ALAC · 48 kHz / 24 bit':'AAC · '+kbps.value+' kbps'
  function clock(seconds){
    const n=Math.max(0,Math.floor(seconds||0))
    return [Math.floor(n/60),n%60].map(v=>String(v).padStart(2,'0')).join(':')
  }
  function estimate(){
    const alac=Array.from(kbps.options).find(o=>o.value==='alac')
    if(alac)alac.disabled=container.value!=='mp4'
    if(container.value!=='mp4' && kbps.value==='alac')kbps.value='256'
    kbps.title=container.value==='mp4'?'ALAC 无损保存当前音源，不会增加原始细节。':'ALAC 无损音频需选择 MP4。'

    if(biliSelected() && !usingBili()){
      profile.value='custom'
      previousProfile=null
    }
    profile.title=usingBili()?'P7 · 全分辨率双遍 · 前瞻最多 31 帧，显存占用和导出时间会增加。':'选择 B站预设自动切换至离线导出。'
    suggestions()
    mbps.disabled=active || !target()
    kbps.disabled=active || sound.value==='mute'
    const line=get('movie-estimate')
    if(custom()){
      line.textContent=valid(cq,1,51)?'CQ 1–51 · 无固定码率 · 文件大小随画面变化'+(encoder.value==='auto'?' · 仅使用 NVENC':''):'CQ 请输入 1 至 51 的整数。'
      return
    }
    if(!target()){line.textContent='按画质自动分配码率 · 文件大小随画面变化';return}
    if(vbr()&&!valid(peak,mbps.valueAsNumber+1,200)){line.textContent='峰值须高于平均码率，最高 200 Mbps。';return}
    if(!mbps.checkValidity() || !mbps.valueAsNumber){line.textContent='请输入 1 至 200 之间的整数。';return}
    const seconds=end.valueAsNumber-begin.valueAsNumber
    const bounded=range()&&seconds>0
    const rate=mbps.valueAsNumber+(sound.value==='mute'||lossless()?0:Number(kbps.value)/1000)
    const mb=rate*(bounded?seconds:60)/8
    line.textContent=(lossless()?'预计视频大小 ':'预计大小 ')+(mb>=1000?(mb/1000).toFixed(2)+' GB':mb.toFixed(1)+' MB')+
      (bounded?'':' / 分钟')+(lossless()?' · 另加无损音轨':'')+
      (usingBili()?' · P7 双遍 · 前瞻最多 31 帧':'')+
      (lightSelected()?' · 轻锐化 0.22':'')
  }
  const sync=get('movie-sync')
  const syncPlay=()=>sync.checked && !get('movie-sync-row').hidden
  const player=get('transport-position')
  const duration=()=>Number(player.max)
  const offline=()=>mode.value==='offline'
  const range=()=>mode.value==='range'||offline()
  const fast=get('movie-fast'),bars=get('movie-bars'),lyrics=get('movie-lyrics')
  let sampling=0,qualitySnapshot
  function renderQuality(){
    const line=get('movie-quality')
    const aa=qualitySnapshot?.antialiasing
    const graphics=qualitySnapshot?.frameRate
    const names={none:'关闭',game:'跟随游戏',fxaa:'FXAA',smaa:'SMAA',taa:'TAA'}
    const parts=[]
    if(aa){
      const current=aa.active&&names[aa.current]
      const selected=names[aa.mode]||'未知'
      const mismatch=current&&aa.mode!=='game'&&aa.current!==aa.mode
      parts.push('相机抗锯齿 '+(current?current+(mismatch?'（所选 '+selected+' 未应用）':aa.mode==='game'?'（跟随游戏）':''):selected+'（未读回）'))
    }
    if(graphics){
      const state=graphics.fsrStatus
      const detail=({waiting:'等待舞台',unsupported:'不可用',conflict:'已被改写',restore:'恢复失败',readback:'参数已读回',offline:'离线暂停'})[state]||'未读回'
      const ssaa=graphics.ssaa,fsr=graphics.fsr
      parts.push('SSAA '+(ssaa?(ssaa===2?'2×':'1.5×')+'（'+detail+'）':'关闭'))
      const preset=['','超高 83%','质量 67%','平衡 59%','性能 50%'][fsr]
      const status=offline()&&state!=='restore'?(active?'离线暂停':'导出时暂停'):detail
      parts.push('FSR 1.0 '+(fsr?preset+'（'+status+'）':'关闭'))
    }
    line.hidden=!parts.length
    line.textContent=parts.join('　·　')
  }
  function renderSampling(){
    const notice=get('movie-sampling')
    notice.hidden=!offline()||!sampling
    notice.textContent=notice.hidden?'':'已选择超采样，降倍率提速不可用。'
    get('movie-fast-row').hidden=!offline()||!!sampling
    fast.disabled=active||!!sampling
  }
  let realtime
  function applyMode(){
    if(!offline() && previousProfile)leaveProfile()
    if(offline()){
      if(!realtime)realtime={fps:fps.value,source:source.value,sound:sound.value,sync:sync.checked,a:begin.value,b:end.value}
      if(fps.value!=='120')fps.value='60'
      source.value='clean'
      sync.checked=true
    }else if(realtime){
      fps.value=realtime.fps
      source.value=realtime.source
      sound.value=realtime.sound
      sync.checked=realtime.sync
      begin.value=realtime.a
      end.value=realtime.b
      realtime=null
    }
    sound.options[0].text=offline()?'当前 Live 原声':'游戏进程混音'
    renderSampling()
    for(const field of [bars,lyrics]){
      get(field.id+'-row').hidden=source.value!=='clean'
      field.disabled=active
    }
    for(const option of fps.options){
      option.hidden=option.disabled=offline() && !['60','120'].includes(option.value)
    }
    fps.disabled=active
    source.disabled=sync.disabled=active||offline()
  }
  const profile=get('movie-profile')
  function lightSelected(){
    return profile.value==='bili-light' || profile.value==='bili-light-60'
  }
  function biliFields(){
    const compact=profile.value==='bili-light-60'
    return [[size,'2160'],[fps,'120'],[container,'mp4'],[encoder,'hevc_nvenc'],
      [control,'vbr'],[mbps,compact?'60':'80'],[peak,compact?'90':'120'],[sound,'game'],[kbps,'alac']]
  }
  let previousProfile, previousFast, previousMode
  function biliSelected(){
    return profile.value==='bili' || lightSelected()
  }
  function usingBili(){
    return biliSelected() && !fast.checked && offline() && biliFields().every(([field,value])=>String(field.value)===value)
  }
  function leaveProfile(){
    if(previousProfile)for(const [field,value] of previousProfile)field.value=value
    if(previousProfile)fast.checked=previousFast
    previousProfile=null
    profile.value='custom'
  }
  profile.onchange=()=>{
    if(biliSelected()){
      if(!previousProfile){
        previousMode=mode.value
        previousFast=fast.checked
      }
      fast.checked=false
      if(!offline()){
        mode.value='offline'
        restoreOverlay()
        applyMode()
      }
      const bili=biliFields()
      previousProfile??=bili.map(([field])=>[field,field.value])
      for(const [field,value] of bili)field.value=value
      if(!end.value)whole()
    }else if(previousProfile){
      mode.value=previousMode
      leaveProfile()
      restoreOverlay()
      applyMode()
    }
    interval()
    describe()
  }
  const fields = [control,peak,cq,mbps,kbps,sync,get('movie-choose'),fps, sound, source, size, width, height, container, encoder, mode, begin, end, markIn, markOut, all]
  function interval() {
    estimate()
    get('movie-from').hidden=get('movie-to').hidden=span.hidden=!range()
    const length=end.valueAsNumber-begin.valueAsNumber
    span.querySelector('span').textContent = length>0 ? '成片时长 '+clock(length)+(length<1?'（'+length.toFixed(3)+' 秒）':'') : '出点须晚于入点'
    if(!active) action.textContent=offline()?'离线导出':range()?'准备区间录制':syncPlay()?'播放并录制':'开始录制'
  }
  function whole() {
    begin.value='0'
    end.value=duration()>0?duration().toFixed(3):''
    interval()
  }
  markIn.onclick=()=>{begin.value=player.valueAsNumber.toFixed(3);interval();rememberRange()}
  markOut.onclick=()=>{end.value=player.valueAsNumber.toFixed(3);interval();rememberRange()}
  all.onclick=()=>{whole();rememberRange()}
  begin.oninput=end.oninput=interval
  const help = get('movie-help')
  const codecs = {
    auto:'自动 · 优先 NVENC',
    h264_nvenc:'H.264 · NVIDIA NVENC', hevc_nvenc:'HEVC · NVIDIA NVENC',
    h264_amf:'H.264 · AMD AMF', hevc_amf:'HEVC · AMD AMF',
    h264_qsv:'H.264 · Intel QSV', hevc_qsv:'HEVC · Intel QSV',
    libx264:'H.264 · CPU (x264)', libx265:'HEVC · CPU (x265)'
  }
  function choices(value) {
    const list=Object.keys(codecs)
    encoder.replaceChildren(...list.map(id => new Option(codecs[id],id)))
    encoder.value=list.includes(value)?value:'auto'
  }
  const key='stage.movie.preferences.v1'
  const selects=[control,kbps,fps,sound,source,size,container,mode,encoder]
  function load(name) {
    try { return JSON.parse(localStorage.getItem(name)) || {} } catch { return {} }
  }
  function store(name,data) {
    try { localStorage.setItem(name,JSON.stringify(data)) }
    catch { result.textContent='无法保存录像设置，请检查本地存储。' }
  }
  function dimensions(w,h) {
    return [w,h].every(n=>Number.isInteger(n)&&n>=64&&n<=4096&&n%2===0) && w*h<=4096*2160
  }
  const overlayKey=()=>key+(offline()?'.overlay':'.realtimeOverlay')
  function restoreOverlay(){
    const saved=load(overlayKey())
    bars.checked=saved.bars===true
    lyrics.checked=saved.lyrics===true
  }
  bars.onchange=lyrics.onchange=()=>store(overlayKey(),{bars:bars.checked,lyrics:lyrics.checked})
  function restore() {
    const data=load(key)
    choices('auto')
    const savedAudio=load(key+'.audio').codec
    if(savedAudio)data[kbps.id]=savedAudio
    for(const field of selects)
      if(Array.from(field.options).some(o=>o.value===data[field.id]))field.value=data[field.id]
    if(Number.isInteger(data.mbps) && data.mbps>=1 && data.mbps<=200)mbps.value=data.mbps
    if(Number.isInteger(data.peak))peak.value=data.peak
    cq.value=Number.isInteger(data.cq)?data.cq:baseCq()
    if(typeof data.sync==='boolean')sync.checked=data.sync
    if(dimensions(data.w,data.h)){width.value=data.w;height.value=data.h}
  }
  function remember() {
    if(offline())return
    const data=Object.fromEntries(selects.map(field=>[field.id,field.value]))
    data.sync=sync.checked
    const previous=load(key)
    data.peak=valid(peak,2,200)?peak.valueAsNumber:previous.peak
    data.cq=valid(cq,1,51)?cq.valueAsNumber:previous.cq
    data.mbps=Number.isInteger(mbps.valueAsNumber) && mbps.valueAsNumber>=1 && mbps.valueAsNumber<=200 ? mbps.valueAsNumber : previous.mbps
    const w=width.valueAsNumber,h=height.valueAsNumber
    if(dimensions(w,h))Object.assign(data,{w,h})
    else if(dimensions(previous.w,previous.h))Object.assign(data,{w:previous.w,h:previous.h})
    store(key,data)
  }
  const rangeKey=()=>key+'.range.'+stage
  function rememberRange() {
    if(offline())return
    const a=begin.valueAsNumber,b=end.valueAsNumber
    if(stage && range() && a>=0 && b-a+.00001>=1/Number(fps.value) && b<=duration()+.00051)
      store(rangeKey(),{a,b})
  }
  function restoreRange() {
    const {a,b}=stage?load(rangeKey()):{}
    if(Number.isFinite(a)&&Number.isFinite(b)&&a>=0&&b-a+.00001>=1/Number(fps.value)&&b<=duration()+.00051){
      begin.value=a.toFixed(3);end.value=b.toFixed(3);interval()
    }else whole()
  }
  function describe() {
    renderQuality()
    estimate()
    get('movie-custom').hidden = size.value !== 'custom'
    const audio = audioLabel()
    const dim = size.value==='custom' ? width.value+' × '+height.value : size.selectedOptions[0].text
    format.textContent = [container.value.toUpperCase(), codecs[encoder.value], dim, audio].join(' · ')
    const tips=[]
    if(offline()){
      tips.push(active?'导出期间请勿切换角色或音源。':'绑定主位角色后自动定位至入点。导出期间请勿切换角色或音源。')
    }else{
      if(range())tips.push(active?'暂停不计时，拖动将结束录制。':'请定位到入点或更早。'+(syncPlay()?'':'等待入点时开始播放。')+'拖动将结束录制。')
      else tips.push('暂停和拖动也会录入。')
      if(source.value!=='clean')tips.push('录制时请勿调整窗口大小。')
      if(!active && (encoder.value.startsWith('libx')||Number(fps.value)>60||Number(size.value)>=1440))tips.push('高负载时可能重复帧。')
    }
    help.textContent=tips.join('')
  }
  restore()
  restoreOverlay()
  applyMode()
  fast.onchange=describe
  peak.oninput=cq.oninput=mbps.oninput=()=>{remember();estimate()}
  width.oninput=height.oninput=()=>{remember();estimate()}
  describe()
  for(const field of fields) field.onchange = () => {
    if(field===encoder && !custom())cq.value=baseCq()
    if(field===mode || field===source){
      restoreOverlay()
      applyMode()
      if(offline()){whole();sound.value='game'}
    }
    estimate()
    if(field===kbps||field===container)store(key+'.audio',{codec:kbps.value})
    remember()
    if(field===begin || field===end)rememberRange()
    if(field===mode && range() && !end.value) whole()
    interval()
    describe()
  }
  function select(video) {
    work.hidden = !video
    get('still-work').hidden = video
    still.setAttribute('aria-pressed', String(!video))
    movie.setAttribute('aria-pressed', String(video))
  }
  const field=id=>get('movie-'+id)
  const samples=[]
  let startedAt, summary, lastEta, lastSlow=0
  function updateProgress(s,wasActive,live,paused,ending){
    const now=performance.now()/1000
    const elapsed=Math.max(0,s.elapsed||0)
    if(active&&!wasActive){
      startedAt=now-elapsed
      samples.length=0
      lastEta=undefined
      lastSlow=0
      summary=null
    }
    if(active)lastSlow=s.slowReads||0
    if(!active&&wasActive&&s.path&&!s.message&&s.encoded>0)
      summary={duration:s.encoded/s.fps,spent:Math.max(.001,now-startedAt)}
    if(!s.path)summary=null
    if(!active&&!s.path)lastSlow=0
    const done=!active&&summary
    const bounded=active&&s.range&&s.outPoint>s.inPoint
    const frames=s.frames||0
    const total=bounded?Math.max(1,Math.ceil((Math.round(s.outPoint*1000)-Math.round(s.inPoint*1000))*s.fps/1000)):0
    const duration=total/s.fps
    const position=done?done.duration:s.offline?frames/s.fps:elapsed
    const fraction=bounded?Math.min(1,position/duration):0
    const progress=field('progress')
    progress.hidden=!bounded
    progress.value=fraction
    field('percent').textContent=bounded?(fraction*100).toFixed(1)+'%':''
    field('position-label').textContent=done?'成片时长':active&&s.offline?'已导出':'录制时长'
    time.textContent=clock(bounded?Math.min(position,duration):position)
    field('total').textContent=bounded?'/ '+clock(duration):''
    field('spent-cell').hidden=!(bounded||done)
    field('spent-label').textContent=done?'总耗时':'已用时间'
    field('spent').textContent=clock(done?done.spent:ending?Math.max(elapsed,now-startedAt):elapsed)
    field('eta-cell').hidden=done?!s.offline:!bounded
    field('eta-label').textContent=done?'平均倍速':'预计剩余'
    // Measure throughput from the native active clock, not UI polling frequency.
    if(live&&!paused&&s.offline&&elapsed>0){
      samples.push({elapsed,frames})
      while(samples.length>1&&elapsed-samples[0].elapsed>8)samples.shift()
    }
    const first=samples[0]
    const spanSec=first?elapsed-first.elapsed:0
    const recent=spanSec>=2?(frames-first.frames)/spanSec:null
    const rate=recent??(elapsed>=.5?frames/elapsed:0)
    if(!paused&&bounded){
      lastEta=s.offline?(recent>0?(total-frames)/recent:undefined):duration-position
    }
    field('eta').textContent=done?(done.duration/done.spent).toFixed(2)+'×':
      ending||fraction>=1?'收尾中':!live||lastEta==null?'估算中…':clock(Math.ceil(lastEta))
    if(ending||live&&fraction>=1)label.textContent=s.audio?'正在合成音视频':'正在写入文件'
    if(active&&s.width){
      const codec=(codecs[s.codec]||s.codec||codecs[encoder.value]).split(' · ')[0]
      format.textContent=[s.width+' × '+s.height,s.fps+' FPS',codec,audioLabel().replace('ALAC · 48 kHz / ','ALAC ')].join(' · ')
      format.title=[s.gpuTransport,s.codec,s.inputW?s.inputW+' × '+s.inputH:''].filter(Boolean).join(' · ')
    }else format.title=''
    const counters=[]
    if(active&&frames){
      if(rate>0)counters.push(rate.toFixed(1)+' FPS')
      if(s.offline&&rate>0)counters.push((rate/s.fps).toFixed(2)+'×')
      counters.push(frames+(bounded&&s.offline?' / '+total:'')+' 帧')
    }
    stats.textContent=counters.join('　·　')
    const warnings=[]
    if(s.repeats)warnings.push('重复 '+s.repeats+' 帧')
    if(s.pressure)warnings.push('跳过 '+s.pressure+' 帧')
    if(lastSlow)warnings.push('读回超时 '+lastSlow+' 次')
    field('warnings').hidden=!warnings.length
    field('warnings').textContent=warnings.join(' · ')
  }
  function render(s) {
    const paused=s.phase==='paused', waiting=s.phase==='waiting'
    const live = s.phase === 'recording' || paused, ending = s.phase === 'finishing'
    const wasActive=active
    active = s.phase !== 'idle'
    if(wasActive && !active)restoreOverlay()
    if (active) {
      select(true)
      mode.value=s.offline?'offline':s.range?'range':'manual'
      if(s.offline)fast.checked=!!s.fast
      if(s.clean){bars.checked=!!s.bars;lyrics.checked=!!s.lyrics}
      applyMode()
      if(typeof s.syncPlay==='boolean')sync.checked=s.syncPlay
      if(s.range){begin.value=Number(s.inPoint).toFixed(3);end.value=Number(s.outPoint).toFixed(3)}
      fps.value = String(s.fps)
      sound.value = s.audio ? 'game' : 'mute'
      if(Number.isFinite(s.bitrateMbps)){
        control.value=s.rateControl||(s.bitrateMbps?'target':'quality')
        if(s.customCq)cq.value=s.customCq
        if(s.peakMbps)peak.value=s.peakMbps
        if(s.bitrateMbps)mbps.value=s.bitrateMbps
      }
      if(s.audioCodec==='alac')kbps.value='alac'
      else if(s.audioKbps)kbps.value=s.audioKbps
      if (s.format) {
        source.value=s.clean?'clean':'game'
        size.value=s.size
        if(s.size==='custom'){width.value=s.customW;height.value=s.customH}
        if(container.value!==s.format || encoder.value!==s.encoder) {
          container.value=s.format
          choices(s.encoder)
        }
      }
    }
    nav.classList.toggle('movie-running', active)
    work.classList.toggle('is-recording', live)
    still.disabled = active
    profile.disabled=active
    if(active){
      const lightProfile=s.bitrateMbps===60 && s.peakMbps===90?'bili-light-60':'bili-light'
      profile.value=s.lightSharpen?lightProfile:s.nvencP7?'bili':'custom'
    }
    for (const field of fields) field.disabled = active
    applyMode()
    action.disabled = ending
    action.classList.toggle('danger', active)
    action.classList.toggle('primary', !active)
    action.textContent = ending ? '正在写入文件…' : live ? (s.offline?'停止导出':'停止录制') : active ? '取消准备' : '开始录制'
    interval()
    label.textContent = s.phase==='starting' ? '正在等待演出播放' : paused ? '已暂停 · 随演出继续' : waiting ? '等待入点' : live ? '录制中' : ending ? '正在收尾' : active ? '正在检测编码器' : s.message ? '录制提示' : s.path ? '已保存' : '待录制'
    if(s.offline && live && !paused)label.textContent='正在离线导出'
    describe()
    updateProgress(s,wasActive,live,paused,ending)
    if(wasActive && !active && s.path)onSaved(s.path)
    result.textContent = [s.message,s.path].filter(Boolean).join(' · ')
  }
  async function call(op) {
    if (inFlight) {
      if (op !== 'status') queued = op
      return
    }
    clearTimeout(timer)
    inFlight = true
    if (op !== 'status') action.disabled = true
    try {
      if(op==='start' && size.value==='custom' && (!width.checkValidity() || !height.checkValidity() ||
         !width.valueAsNumber || !height.valueAsNumber || width.valueAsNumber*height.valueAsNumber>4096*2160))
        throw new Error('宽高须为 64 至 4096 的偶数，总像素不超过 4096 × 2160。')
      const points={}
      if(op==='start'){
        if(source.value==='clean')Object.assign(points,{bars:bars.checked,lyrics:lyrics.checked})
        if(target()){
          if(!mbps.checkValidity() || !mbps.valueAsNumber)throw new Error('视频码率须为 1 至 200 Mbps 的整数。')
          points.bitrateMbps=mbps.valueAsNumber
          if(vbr()){
            if(!valid(peak,mbps.valueAsNumber+1,200))throw new Error('峰值须高于平均码率，最高 200 Mbps。')
            Object.assign(points,{rateControl:'vbr',peakMbps:peak.valueAsNumber})
          }
        }else if(custom()){
          if(!valid(cq,1,51))throw new Error('CQ 请输入 1 至 51 的整数。')
          Object.assign(points,{rateControl:'cq',customCq:cq.valueAsNumber})
        }
        if(lossless())points.audioCodec='alac'
        else if(sound.value!=='mute' && kbps.value!=='256')points.audioKbps=Number(kbps.value)
      }
      if(op==='start' && range()){
        const a=begin.valueAsNumber,b=end.valueAsNumber
        if(!Number.isFinite(a) || !Number.isFinite(b) || a<0 || b-a+0.00001<1/Number(fps.value) || b>duration()+0.00051)
          throw new Error('请在演出时长内设置入点和出点，至少保留一帧。')
        Object.assign(points,{range:true,inPoint:a,outPoint:b})
        if(offline()){
          if(!stage)throw new Error('请先接入 Live。')
          if(usingBili()){
            points.nvencP7=true
            if(lightSelected())points.lightSharpen=true
          }
          Object.assign(points,{offline:true,fast:!sampling&&fast.checked,syncPlay:true})
          await request('stage.native.transport',{stageId:stage,operation:'seek',seconds:a,pause:true})
        }
      }
      if(op==='start'){remember();rememberRange()}
      const s = await request('stage.movie',{ op, ...points, ...(op==='start' && syncPlay()?{syncPlay:true}:{}), fps:Number(fps.value), audio:sound.value==='game',
        size:size.value, width:Number(width.value),height:Number(height.value),clean:source.value==='clean',
        format:container.value,encoder:encoder.value })
      if (!s?.phase) throw new Error('当前插件未提供录像服务。')
      render(s)
    } catch(e) {
      result.textContent = e.message
      action.disabled = false
    } finally {
      inFlight = false
      if (queued) {
        const next = queued
        queued = null
        void call(next)
      } else if (active) timer = setTimeout(()=>call('status'),500)
    }
  }
  still.onclick = ()=>select(false)
  movie.onclick = ()=>{select(true);call('status')}
  action.onclick = ()=>call(active?'stop':'start')
  let stage
  return { update(disabled,id,canPlay,ssaa=0,snapshot) {
    qualitySnapshot=snapshot
    renderQuality()
    if(sampling!==ssaa){sampling=ssaa;renderSampling()}
    if(!active && get('movie-sync-row').hidden===!!canPlay){
      get('movie-sync-row').hidden=!canPlay
      interval()
      describe()
    }
    if(stage!==id && !active && !disabled && duration()>0){
      if(offline()){mode.value='manual';restoreOverlay();applyMode();describe()}
      stage=id;restoreRange()
    }
    if (!checked && !disabled) { checked=true;call('status') }
  } }
}
