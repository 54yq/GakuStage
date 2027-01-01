import { transportClock } from './transport-clock.js'
import { initPhoto } from './stage-photo.js'
import { createModelScale } from './model-scale.js'
import { place } from './ending-songs.js'
import { identity, endingActor, matchEndingSinger, sharesEndingPerformance } from './ending-session.js'
import { initSubtitleStyle } from './subtitle-style.js'
import { createTrackInspector } from "./track-inspector.js"
import { I } from './icons.js'
import { liveArt, toggleLiveArt, coverSrc } from './live-art.js'
import stageArt from './stage-art.json'
import { performerOptions, performerName, faceName, characterName } from './stage-characters.js'
export { stageCharacters } from './stage-characters.js'
function placementControl(input, preview){
 const wrap=document.createElement('div')
 wrap.className='placementStep'
 function step(sign){
  const b=document.createElement('button')
  b.type='button';b.innerHTML=I(sign>0?'plus':'minus',14)
  b.title=sign>0?'增加':'减少'
  b.onclick=()=>{
   if(input.disabled)return
   input.stepUp(sign)
   input.dispatchEvent(new Event('change'))
  }
  return b
 }
 wrap.append(step(-1),input,step(1))
 let start=null
 input.onpointerdown=e=>{
  if(e.button!==0)return
  input.focus();input.setPointerCapture(e.pointerId)
  const value=input.valueAsNumber||0
  start={id:e.pointerId,x:e.clientX,value,last:value}
 }
 input.onpointermove=e=>{
  if(start?.id!==e.pointerId||input.disabled)return
  const delta=Math.round((e.clientX-start.x)/(e.shiftKey?20:5))*(e.ctrlKey||e.altKey?5:1)
  const value=Number(Math.min(+input.max,Math.max(+input.min,start.value+delta*input.step)).toFixed(2))
  if(value===start.last)return
  input.value=String(value)
  start.last=value
  preview(value)
 }
 function cancelDrag(){
  if(!start)return
  const {value,last,id}=start
  start=null
  input.value=String(value)
  if(!input.disabled&&last!==value)preview(value)
  if(input.hasPointerCapture(id))input.releasePointerCapture(id)
 }
 let initial
 input.onfocus=()=>{initial=input.value}
 input.onchange=()=>{initial=input.value}
 input.onkeydown=e=>{
  if(e.key==='Escape'){if(start)cancelDrag();else input.value=initial;input.blur()}
  if(e.key==='Enter')input.blur()
 }
 input.onpointercancel=cancelDrag
 input.onlostpointercapture=()=>{
  if(start)initial=input.value
  start=null
 }
 return wrap
}
function formatTime(value, seconds) {
  const t = Number(value) || 0
  return seconds ? t.toFixed(2) + ' 秒' :
    [Math.floor(t/60), Math.floor(t%60)].map(x => String(x).padStart(2, '0')).join(':')
}

function plainLyric(text) {
  return text.replace(/<br>/gi, ' ').replace(/<\/?size(?:=[^>]*)?>/gi, '').trim()
}

export function vocalCoverCharacter(version, singer) {
  if (typeof singer === 'string' && /^[a-z]{4}$/.test(singer)) return singer
  return typeof version === 'string' && /^vocal-[a-z]{4}$/.test(version) ? version.slice(6) : ''
}

const trackMatrix = [
  { track: 0, label: '灯光轨道' },
  { track: 1, label: '设备与机关' },
  { track: 2, label: '舞台特效' },
  { track: 3, label: '环境与场景' },
  { track: 4, label: 'Gobo 图案投影' },
  { track: 6, label: '实体屏幕' },
  { track: 5, label: '道具灯效与显隐' },
  { track: 7, label: 'Titan 演出叠层' },
]

const lightingGroups = ['主光与方向光', '灯具直射光', '激光射线', '体积光束', '镜头光晕', '舞台贴花投光', '舞台雾']

const byId = id => document.getElementById(id)

const groupIcons = {
  'ext-materials':'layers', 'ext-tracks':'person', 'ext-alignment':'locate', 'ext-cues':'layers', 'ext-plugins':'sliders',
  'stage-performance':'person', 'acc-camera':'camera',
  'acc-lighting':'sun', 'acc-inspector':'track', 'standalone-venue-marks':'locate'
}
function makeAccordion(id, title, pills = []) {
  const wrap = document.createElement('section')
  wrap.className = 'accordion open'
  wrap.id = id
  const header = document.createElement('button')
  header.type = 'button'
  header.className = 'acc-header'
  const left = document.createElement('div')
  left.className = 'acc-left'
  const groupIcon = document.createElement('span')
  groupIcon.className = 'acc-groupIcon'
  groupIcon.innerHTML = I(groupIcons[id] || 'person', 17)
  const titleEl = document.createElement('span')
  titleEl.className = 'acc-title'
  titleEl.textContent = title
  left.append(groupIcon, titleEl)
  const summary = document.createElement('div')
  summary.className = 'acc-summary'
  const pillEls = pills.map(({ id: pillId, text, on }) => {
    const el = document.createElement('span')
    el.className = on ? 'pill on' : 'pill'
    if (pillId) el.id = pillId
    el.textContent = text
    summary.append(el)
    return el
  })
  header.append(left, summary)
  header.setAttribute('aria-expanded', 'true')
  const reveal = document.createElement('div')
  reveal.className = 'acc-reveal'
  header.addEventListener('click', () => {
    const expanded = wrap.classList.toggle('open')
    header.setAttribute('aria-expanded', String(expanded))
    reveal.inert = !expanded
  })
  const body = document.createElement('div')
  body.className = 'acc-body'
  const clip = document.createElement('div')
  clip.className = 'acc-clip'
  clip.append(body)
  reveal.append(clip)
  wrap.append(header, reveal)
  return { wrap, body, pillEls, titleEl }
}

function makeSwitch(parent, id, labelText, onChange, muted = false) {
  const label = document.createElement('label')
  label.className = muted ? 'switch-row muted' : 'switch-row'
  const wrap = document.createElement('span')
  wrap.className = 'switch'
  const input = document.createElement('input')
  input.id = id
  input.type = 'checkbox'
  input.disabled = true
  input.addEventListener('change', () => onChange(input.checked))
  const track = document.createElement('span')
  track.className = 'switch-track'
  wrap.append(input, track)
  label.append(wrap, document.createTextNode(labelText))
  parent.append(label)
  return input
}

export function createStageConsole({ requestStage, applyMountStatus, changeStage, repairCurrentStage, setEndingAutomatic }) {
  const photo = initPhoto(requestStage)
  const position = byId('transport-position')
  const elapsed = byId('transport-time')
  const durationLabel = byId('duration')
  let showSeconds = false
  function updateTime() {
    elapsed.textContent = formatTime(position.value, showSeconds)
    durationLabel.textContent = formatTime(position.max, showSeconds)
  }
  function updateTimeHint() {
    position.parentElement.classList.toggle('showSeconds', showSeconds)
    const hint = showSeconds ? '点击显示分秒' : '点击显示总秒数'
    elapsed.title = '当前时间 · ' + hint
    durationLabel.title = (position.dataset.clock === 'music' ? '配乐时长 · ' : '演出时长 · ') + hint
  }
  for (const button of [elapsed, durationLabel]) {
    button.addEventListener('click', () => {
      showSeconds = !showSeconds
      updateTime()
      updateTimeHint()
    })
  }
  updateTimeHint()
  position.addEventListener('input', updateTime)
  const fpsCam = byId('transport-fps-cam')
  const fpsLive = byId('transport-fps-live')
  const fpsLiveLabel = byId('transport-fps-live-label')
  const formatFps = value => Number.isFinite(value) ? value.toFixed(1) + ' FPS' : '— FPS'
  const play = byId('transport-play')
  const prevFrame = byId('transport-prev-frame')
  const nextFrame = byId('transport-next-frame')
  const loop = byId('transport-loop')
  const stageSubtitles = byId('stage-subtitles')
  const subtitleOverlay = byId('stage-subtitle-overlay')
  const subtitleOverlayRow = byId('transport-subtitle-overlay-row')
  subtitleOverlayRow?.insertAdjacentHTML('afterbegin', I('layers',16))
  initSubtitleStyle(byId('stage-subtitle-style'), requestStage)
  const lyrics = byId('stage-subtitle-text')
  const lyricsJp = byId('stage-subtitle-jp')
  const lyricsZh = byId('stage-subtitle-zh')
  const reduceMotion = matchMedia('(prefers-reduced-motion: reduce)')
  const lyricFrame = lyrics.parentElement
  const lyricBar = lyricFrame.parentElement
  function updateLyrics(jp, zh, visible, sameStage) {
    const newLine = lyricsJp.textContent !== jp
    const stable = sameStage && lyrics.hidden === !visible
    if (stable && !newLine && lyricsZh.textContent === zh) return
    const fade = stable && visible && !lyricBar.hidden && !dragging && !reduceMotion.matches
    const exits = lyricBar.querySelectorAll('.lyricExit')
    if (!fade) {
      for (const old of exits) old.remove()
      for (const animation of lyricFrame.getAnimations()) animation.cancel()
    } else if (newLine) {
      // Keep the preview's live text current. Only visual copies survive a cue change.
      const copy = lyricFrame.cloneNode(true)
      for (const node of copy.querySelectorAll('[id]')) node.removeAttribute('id')
      copy.classList.add('lyricExit')
      copy.setAttribute('aria-hidden', 'true')
      // A single blank status between cues should not flash the placeholder.
      const timing = {duration:150, delay:jp ? 0 : 320, easing:'ease-in-out', fill:'both'}
      // Rebase interrupted fades on their displayed weights before cancelling them.
      const layers = [...exits, lyricFrame]
      const weights = layers.map(layer => Number(getComputedStyle(layer).opacity))
      layers.forEach((layer, i) => {
        for (const animation of layer.getAnimations()) animation.cancel()
        const old = layer === lyricFrame ? copy : layer
        if (weights[i] < 0.001) {
          old.remove()
          return
        }
        if (old === copy) lyricBar.append(old)
        old.animate({opacity:[weights[i], 0]}, timing).onfinish = () => old.remove()
      })
      lyricFrame.animate({opacity:[0, 1]}, {...timing, fill:'backwards'})
    }
    lyrics.hidden = !visible
    if (newLine) lyricsJp.textContent = lyricsJp.title = jp
    if (lyricsZh.textContent !== zh) lyricsZh.textContent = lyricsZh.title = zh
    lyricsZh.hidden = !zh
  }
  const unload = byId('console-unmount')
  const groupsHost = byId('console-groups')
  // Keep external portals mounted when sections collapse.
  const externalPanels = {}
  for (const [id,title] of Object.entries({
    tracks:'演出与轨道', alignment:'舞台定位', cues:'道具与显隐时间轴', materials:'材质转移', plugins:'插件控制'
  })) {
    const panel=makeAccordion('ext-'+id,title,
      id==='tracks'||id==='cues'?[{id:'sum-ext-'+id,text:'',on:false}]:[])
    panel.body.id='external-'+id
    panel.wrap.hidden=true
    panel.wrap.classList.add('externalPanel')
    externalPanels[id]=panel.wrap
    groupsHost.append(panel.wrap)
  }

  let lyricsDict = {}
  fetch('./lyrics_zh.json').then(r => r.ok ? r.json() : {}).then(data => {
    if (data && typeof data === 'object') lyricsDict = data
  }).catch(() => {})

  let snapshot = null
  let dragging = false
  let operating = 0
  let commands = Promise.resolve()
  let changing = false
  let activeSlot = 0
  let autoFilledStage = ''
  let endingSong=null, manualEndingActor, syncEndingActor=true, matchingSinger=false
  function endingBound(version,actor){
    manualEndingActor=actor
    autoFilledStage=actor===0?version:''
  }
  function switchEndingSinger(version,auto=false,actor){
    const current=endingSong?.ending
    if(!current||changing||current.version!==snapshot.performanceVersion)return
    const choice=auto?(matchEndingSinger(endingSong,current.number,snapshot,manualEndingActor)??current):
      endingSong.endingChoices.find(v=>v.version===version&&v.number===current.number)
    if(!choice||choice.number!==current.number)return
    if(auto)syncEndingActor=true
    if(choice.version===current.version){
      setEndingAutomatic(auto)
      return
    }
    if(sharesEndingPerformance(current,choice)){
      setEndingAutomatic(auto)
      if(actor!==undefined)void command('stage.performance.set',{target:'actor',slot:0,actor})
      void command('stage.performance.set',{target:'vocalVersion',version:choice.version})
      return
    }
    void changeStage('stage.mountNative',{id:choice.scene,version:choice.version},undefined,auto)
  }

  function feedback(message) {
    const element = byId('console-feedback')
    element.hidden = !message
    element.textContent = message
  }

  // Merge adjacent unsent edits only. Other commands preserve their order.
  let queuedEdit = null
  let restartVocal = null
  function command(method, params) {
    if (changing || !snapshot?.activeStageId) return
    const stageId = snapshot.activeStageId
    const offset = method === 'stage.performance.set' && (
      (params.target === 'placement' && ['x','y','z','yaw'].some(key => key in params)) ||
      params.target === 'modelScale' ||
      (params.target?.startsWith('camera') && 'value' in params))
    const volume = (method === 'stage.console.settings' && params.key === 'volume') ||
      (method === 'stage.external.transport' && params.operation === 'effects' && 'gain' in params)
    const edit = offset || volume
    if (edit && queuedEdit?.stageId === stageId && queuedEdit.method === method &&
        queuedEdit.params.slot === params.slot && queuedEdit.params.target === params.target &&
        queuedEdit.params.actor === params.actor) {
      Object.assign(queuedEdit.params, params)
      return
    }
    queuedEdit = edit ? {stageId, method, params} : null
    ++operating
    commands = commands.then(async () => {
      if (queuedEdit?.params === params) queuedEdit = null
      if (changing || snapshot.activeStageId !== stageId) return
      if (params.target === 'modelScale' && (activeSlot !== params.slot ||
          snapshot.presetCast?.[activeSlot] !== params.actor ||
          snapshot.actorFineTuning?.[activeSlot]?.modelScale?.actor !== params.actor)) return
      feedback('')
      try {
        const vocal = method === 'stage.performance.set' && params.target === 'vocalVersion'
        const restart = vocal && (snapshot.finalFrameHeld || restartVocal) && !snapshot.playing &&
          params.version !== snapshot.performanceVersion
        if (vocal || (method === 'stage.native.transport' && ['play','seek'].includes(params.operation))) restartVocal = null
        let next = await requestStage(method, params)
        if (restart && !changing && snapshot.activeStageId === stageId && next.activeStageId === stageId && !next.playing) {
          // The native timeline does not process queued vocals while holding its final frame.
          if (next.finalFrameHeld) next = await requestStage('stage.native.transport', {operation:'seek', seconds:0})
          restartVocal = {stageId, version:params.version}
        }
        if (!changing && snapshot.activeStageId === stageId) applyMountStatus(next)
      } catch (error) {
        feedback(error.message)
      }
    }).finally(() => { --operating })
  }

  function transport(operation, fields) {
    if (!snapshot) return
    void command(snapshot.sourceKind === 2 ? 'stage.external.transport' : 'stage.native.transport', { operation, ...fields })
  }

  function settings(key, value, track) {
    void command('stage.console.settings', { key, value, ...(track === undefined ? {} : { track }) })
  }

  const STAGE_ICON_SVG = `<svg width="22" height="22" viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><polygon points="4.5,3.5 14.5,17.5 8.5,18.2 3.5,4.5" fill="url(#stageBeamL)"/><polygon points="19.5,3.5 9.5,17.5 15.5,18.2 20.5,4.5" fill="url(#stageBeamR)"/><circle cx="4.5" cy="3.8" r="1.35" fill="#93c5fd"/><circle cx="19.5" cy="3.8" r="1.35" fill="#d8b4fe"/><path d="M12 5.4L13.35 8.85L16.8 10.2L13.35 11.55L12 15L10.65 11.55L7.2 10.2L10.65 8.85L12 5.4Z" fill="url(#stageStar)"/><path d="M2.8 19.2C5.8 17.2 8.9 16.3 12 16.3C15.1 16.3 18.2 17.2 21.2 19.2" stroke="url(#stageArc)" stroke-width="2.1" stroke-linecap="round"/><ellipse cx="12" cy="19.8" rx="6.2" ry="1.2" fill="url(#stageArc)" opacity="0.32"/></svg>`

  // =========================================================================
  // 1. 演出与站位（接入后默认展开，未接入时收纳）
  // =========================================================================
  const accCast = makeAccordion('stage-performance', '演出与站位', [
    { id: 'sum-cast', text: '未选角色', on: false },
  ])

  const presetStatus = document.createElement('p')
  presetStatus.className = 'muted'
  presetStatus.setAttribute('role', 'status')
  const presetStatusRow = document.createElement('div')
  presetStatusRow.className = 'stage-preset-status-row'
  const repairPreset = document.createElement('button')
  repairPreset.type = 'button'
  repairPreset.className = 'btn btn-outline btn-sm'
  repairPreset.textContent = '补齐并重试'
  repairPreset.hidden = true
  let repairingPreset = false
  repairPreset.addEventListener('click', async () => {
    if (repairingPreset || changing || !snapshot) return
    repairingPreset = true
    repairPreset.disabled = true
    repairPreset.textContent = '正在补齐…'
    feedback('')
    try {
      await repairCurrentStage(snapshot)
    } catch (error) {
      feedback(error.message)
    } finally {
      repairingPreset = false
      repairPreset.textContent = '补齐并重试'
      repairPreset.disabled = changing
    }
  })
  presetStatusRow.append(presetStatus, repairPreset)
  accCast.body.append(presetStatusRow)

  const slotToolbar = document.createElement('div')
  slotToolbar.className = 'toolbar-row'
  const slotSeg = document.createElement('div')
  slotSeg.className = 'segmented'
  const slotButtons = ['角色位 1', '角色位 2', '角色位 3'].map((name, idx) => {
    const btn = document.createElement('button')
    btn.type = 'button'
    btn.className = idx === 0 ? 'seg-btn active' : 'seg-btn'
    btn.textContent = name
    btn.addEventListener('click', () => selectSlot(idx))
    slotSeg.append(btn)
    return btn
  })
  slotToolbar.append(slotSeg)
  accCast.body.append(slotToolbar)

  function triggerAutoFill(state) {
    if (!state || state.mountStatus !== 1) return
    const roster = state.performers ?? []
    if (!roster.length) return
    const currentCast = state.presetCast ?? [0, 0, 0]
    const used = new Set(currentCast.filter(Boolean))
    let cursor = 0
    for (let slot = 0; slot < cast.length; ++slot) {
      const ready = state.performanceActorSlots?.[slot] ?? (slot < 2 && state.actorPresetReady)
      if (!ready || currentCast[slot]) continue
      while (cursor < roster.length && used.has(roster[cursor].id)) ++cursor
      if (cursor >= roster.length) break
      const actorId = roster[cursor].id
      used.add(actorId)
      void command('stage.performance.set', { target: 'actor', slot, actor: actorId })
    }
  }

  const cast = []
  const faces = []
  const placements = []
  function updateCount(pill, label, value) {
    const text = label + ' ' + (Number.isInteger(value) ? value : '—')
    if (pill.textContent === text) return
    pill.textContent = text
    pill.className = value > 0 ? 'pill on' : 'pill'
  }
  const characterCounts = []
  const slotBoxes = ['角色位 1', '角色位 2', '角色位 3'].map((name, slot) => {
    const box = document.createElement('div')
    box.className = 'sub-box'
    box.hidden = slot !== 0

    const topGrid = document.createElement('div')
    topGrid.className = 'castBinding'

    const actorField = document.createElement('label')
    actorField.className = 'field-stack'
    const select = document.createElement('select')
    select.id = `performance-actor-${slot}`
    select.addEventListener('change', () => {
      const actor = Number(select.value)
      const boundActor = snapshot?.presetCast?.[slot] ?? 0
      select.value = String(boundActor)
      if(actor!==boundActor && slot===0 && endingSong && !changing){
        manualEndingActor=actor
        autoFilledStage=endingSong.ending.version
        const selected=snapshot.performers?.find(p=>p.id===actor)
        const match=actor && syncEndingActor && endingSong.endingChoices.find(v=>
          v.number===endingSong.ending.number && v.actorName===identity(selected))
        if(match&&match.version!==snapshot.performanceVersion){
          switchEndingSinger(match.version,matchingSinger,actor)
          return
        }
      }
      if (actor !== boundActor) void command('stage.performance.set', { target: 'actor', slot, actor })
    })
    const castHeading = document.createElement('div')
    castHeading.className = 'castHeading'
    const title = document.createElement('label')
    title.htmlFor = select.id
    title.textContent = '绑定摄影角色'
    const counts = document.createElement('span')
    counts.className = 'pill'
    counts.title = '按已识别的角色身份去重'
    characterCounts.push(counts)
    castHeading.append(title, counts)
    topGrid.append(castHeading)
    actorField.append(select)
    topGrid.append(actorField)
    cast.push(select)

    const faceLabel = document.createElement('label')
    faceLabel.className = 'field-stack'
    faceLabel.hidden = true
    const face = document.createElement('select')
    face.id = 'performance-face-' + slot
    face.addEventListener('change', () => void command('stage.performance.set',
      { target: 'actorFace', slot, face: face.value }))
    faceLabel.append('表情与口型', face)
    faceLabel.classList.add('castFace')
    faces.push({ label: faceLabel, select: face })

    box.append(topGrid)

    const placement = document.createElement('fieldset')
    placement.className = 'performer-placement'
    placement.id = `performance-placement-${slot}`
    const send = fields => void command('stage.performance.set', { target: 'placement', slot, ...fields })

    const row = document.createElement('div')
    row.className = 'toolbar-row'
    const switches = document.createElement('div')
    switches.className = 'performer-placement-switches'
    row.append(switches)
    const followLayout = makeSwitch(switches, `performance-layout-${slot}`, '跟随原演出站位',
      checked => send({ followLayout: checked }))
    const hideUnbound = makeSwitch(topGrid, `performance-hide-unbound-${slot}`, '隐藏未接管角色（全舞台）',
      enabled => void command('stage.performance.set', { target: 'hideUnboundActors', enabled }))
    topGrid.append(faceLabel)
    hideUnbound.checked = true
    const digitalEffect = slot === 1 ? makeSwitch(switches, 'performance-virtual-actor-effect', '数码特效',
      checked => void command('stage.performance.set', { target: 'virtualActorEffect', slot, enabled: checked })) : null
    if (digitalEffect) digitalEffect.closest('label').hidden = true
    const reset = document.createElement('button')
    reset.className = 'btn btn-outline btn-sm'
    reset.type = 'button'
    reset.textContent = '还原站位'
    reset.addEventListener('click', () => send({ reset: true }))
    row.append(reset)
    const heading=document.createElement('div')
    heading.className='positionHead'
    heading.innerHTML='<h3>站位调整</h3><small>左右拖动数值 · Shift 精调 · Ctrl / Alt 加速</small>'
    placement.append(heading,row)

    const reason = document.createElement('small')
    reason.className = 'muted'
    placement.append(reason)

    const fields = document.createElement('div')
    fields.className = 'grid-4'
    const inputs = [['x', 'X 左右 (m)'], ['y', 'Y 高度 (m)'], ['z', 'Z 前后 (m)'], ['yaw', '转向 (°)']].map(([key, title]) => {
      const field=document.createElement('div')
      field.className = 'field-stack'
      const input = document.createElement('input')
      input.type = 'number'
      input.id = `performance-placement-${slot}-${key}`
      input.min = key === 'yaw' ? '-360' : '-100'
      input.max = key === 'yaw' ? '360' : '100'
      input.step = key === 'yaw' ? '1' : '0.01'
      input.addEventListener('change', () => {
        if (Number.isFinite(input.valueAsNumber)) send({ [key]: input.valueAsNumber })
      })
      input.setAttribute('aria-label',title);field.append(title,placementControl(input, value => send({ [key]: value })))
      fields.append(field)
      return [key, input]
    })
    placement.append(fields)
    box.append(placement)
    placements.push({ follow: followLayout, hideUnbound, reset, fields, digitalEffect, reason, inputs })
    accCast.body.append(box)
    return box
  })

  // 人物表现微调子折叠区
  const actorFine = document.createElement('details')
  actorFine.className = 'sub-details'
  actorFine.open = true
  const actorFineSummary = document.createElement('summary')
  actorFineSummary.textContent = '人物表现微调'
  const propCount = document.createElement('span')
  propCount.title = '当前演出已就绪的角色道具总数'
  actorFineSummary.append(propCount)
  actorFine.append(actorFineSummary)
  const fineGrid = document.createElement('div')
  fineGrid.className = 'grid-2'

  const propWrap = document.createElement('div')
  propWrap.style.display = 'flex'
  propWrap.style.alignItems = 'center'
  propWrap.style.gap = '8px'
  const fineTuning = target => enabled =>
    void command('stage.performance.set', { target, slot: activeSlot, enabled })
  const actorProportion = makeSwitch(propWrap, 'performance-actor-proportion', '适配演出人物比例',
    fineTuning('actorProportion'))
  const actorProportionStatus = document.createElement('output')
  actorProportionStatus.className = 'pill'
  actorProportionStatus.setAttribute('for', actorProportion.id)
  propWrap.append(actorProportionStatus)
  fineGrid.append(propWrap)

  const stagePupils = makeSwitch(fineGrid, 'performance-stage-pupils', '瞳孔跟随舞台动作',
    fineTuning('stagePupils'))
  stagePupils.title = '开启后沿用舞台动作的瞳孔朝向，暂停时锁定在当前演出帧。关闭后恢复摄影注视。'

  const renderModelScale = createModelScale(fineGrid, command)

  const freezeHead = makeSwitch(fineGrid, 'performance-freeze-paused-head', '暂停时定格头部、眼睛和嘴巴',
    fineTuning('freezePausedHead'))

  const actorProps = makeSwitch(fineGrid, 'stage-actor-props', '使用原演出角色道具',
    fineTuning('actorProps'))
  const dropEnabled = makeSwitch(fineGrid, 'stage-actor-drop-props', '使用特殊掉落道具',
    fineTuning('actorProps'))
  const dropField = document.createElement('label')
  const dropSelect = document.createElement('select')
  dropSelect.addEventListener('change', () => void command('stage.performance.set',
    { target: 'actorDropProp', slot: activeSlot, version: dropSelect.value }))
  dropField.append('特殊掉落道具', dropSelect)
  fineGrid.append(dropField)

  const actorSweat = makeSwitch(fineGrid, 'stage-actor-sweat', '使用原演出出汗曲线',
    fineTuning('actorSweat'))
  const actorWind = makeSwitch(fineGrid, 'stage-actor-wind', '跟随 Live 风力',
    fineTuning('actorWind'))
  actorWind.closest('label').title = '只影响当前角色位，关闭后仍保留动作带来的自然摆动'

  actorFine.append(fineGrid)
  slotBoxes[0].append(actorFine)

  function renderFineTuning() {
    const info = snapshot?.actorFineTuning?.[activeSlot]
    const hasActor = Boolean(snapshot?.presetCast?.[activeSlot])
    actorFine.hidden = !hasActor || !info
    renderModelScale(snapshot, activeSlot, changing)
    const proportion = info?.proportion
    propWrap.hidden = !proportion
    actorProportion.disabled = changing || !hasActor || !proportion
    // An external actor shows its actual percentage in the size control.
    // The raw body factor alone would give a second, conflicting value.
    actorProportionStatus.hidden = Boolean(info?.modelScale)
    actorProportion.checked = Boolean(proportion?.enabled && !info?.modelScale?.manual)
    actorProportionStatus.textContent = proportion
      ? proportion.active ? `×${proportion.factor.toFixed(3)}` : '未应用'
      : ''
    freezeHead.disabled = stagePupils.disabled = changing || !hasActor || !info
    freezeHead.checked = Boolean(info?.freezePausedHead)
    stagePupils.checked = Boolean(info?.stagePupils)
    actorSweat.closest('label').hidden = !info?.actorSweatReady
    actorSweat.disabled = changing || !hasActor || !info?.actorSweatReady
    actorSweat.checked = Boolean(info?.actorSweatEnabled)
    actorWind.closest('label').hidden = !info?.actorWindReady
    actorWind.disabled = changing || !hasActor || !info?.actorWindReady
    actorWind.checked = info?.actorWindEnabled !== false
    const drop = info?.actorDropProp
    actorProps.closest('label').hidden = !info?.actorPropsReady || Boolean(drop)
    actorProps.disabled = changing || !hasActor || !info?.actorPropsReady
    actorProps.checked = Boolean(info?.actorPropsEnabled)
    dropEnabled.closest('label').hidden = !drop
    dropEnabled.disabled = changing || !hasActor || !drop
    dropEnabled.checked = Boolean(info?.actorPropsEnabled)
    dropField.hidden = !drop
    dropSelect.disabled = changing || !hasActor || !drop || !info?.actorPropsEnabled
    const choices = JSON.stringify(drop?.options ?? [])
    if (dropSelect.dataset.choices !== choices) {
      dropSelect.dataset.choices = choices
      dropSelect.replaceChildren(...(drop?.options ?? []).map(item => new Option(item.label, item.id)))
    }
    dropSelect.value = drop?.selected ?? ''
  }

  function selectSlot(slot) {
    activeSlot = slot
    slotButtons.forEach((button, index) => button.classList.toggle('active', index === slot))
    slotBoxes.forEach((box, index) => { box.hidden = index !== slot })
    slotBoxes[slot].append(actorFine)
    renderFineTuning()
  }
  groupsHost.append(accCast.wrap)

  const accHif = makeAccordion('hif-actor-track', '角色动作轨')
  accHif.wrap.hidden = true
  const hifSet = (operation, value) => command('stage.performance.set', { target: 'hifActor', operation, value })
  const hifFields = document.createElement('div')
  hifFields.className = 'grid-2'
  function hifField(text, control) {
    const label = document.createElement('label')
    label.className = 'field-stack'
    label.append(text, control)
    hifFields.append(label)
    return control
  }
  const hifActor = hifField('摄影角色', document.createElement('select'))
  hifActor.addEventListener('change', () =>
    command('stage.performance.set', { target: 'actor', slot: 0, actor: Number(hifActor.value) }))
  const hifMotion = hifField('动作槽', document.createElement('select'))
  hifMotion.append(...Array.from('ABCD', (label, index) => new Option(`循环待机 ${label}`, index)))
  hifMotion.addEventListener('change', () => hifSet('motion', Number(hifMotion.value)))
  const hifMark = hifField('角色站位', document.createElement('select'))
  hifMark.append(new Option('舞台中央（00）', 0),
    ...Array.from({ length: 4 }, (_, index) => new Option(`舞台站位 0${index + 1}`, index + 1)))
  hifMark.addEventListener('change', () => hifSet('mark', Number(hifMark.value)))
  const hifOffset = hifField('跟随偏移（秒，正值提前）', document.createElement('input'))
  hifOffset.type = 'number'
  hifOffset.min = '-3600'
  hifOffset.max = '3600'
  hifOffset.step = '0.01'
  hifOffset.addEventListener('change', () => {
    if (hifOffset.validity.valid && Number.isFinite(hifOffset.valueAsNumber))
      hifSet('offset', hifOffset.valueAsNumber)
    else hifOffset.value = String(snapshot?.hifActor?.offset ?? 0)
  })
  accHif.body.append(hifFields)
  const hifMode = document.createElement('div')
  hifMode.className = 'toolbar-row'
  const hifFollow = makeSwitch(hifMode, 'hif-follow-stage', '跟随舞台时间轴', value => hifSet('follow', value))
  const hifPlay = document.createElement('button')
  hifPlay.type = 'button'
  hifPlay.className = 'btn btn-sm'
  hifPlay.addEventListener('click', () => hifSet('play', !snapshot?.hifActor?.playing))
  hifMode.append(hifPlay)
  const hifCamera = makeSwitch(hifMode, 'hif-camera', '使用对应原生镜头',
    enabled => command('stage.performance.set', { target: 'camera', enabled }))
  const hifMic = makeSwitch(hifMode, 'hif-microphone', '使用原生麦克风',
    enabled => settings('actorProps', enabled))
  accHif.body.append(hifMode)
  const hifProgress = document.createElement('input')
  hifProgress.type = 'range'
  hifProgress.className = 'timeline-range'
  hifProgress.min = '0'
  hifProgress.step = '0.001'
  hifProgress.setAttribute('aria-label', '角色动作进度')
  let hifScrubbing = false
  hifProgress.addEventListener('input', () => { hifScrubbing = true })
  hifProgress.addEventListener('change', () => {
    hifScrubbing = false
    hifSet('seek', Number(hifProgress.value))
  })
  hifProgress.addEventListener('blur', () => { hifScrubbing = false })
  const hifStatus = document.createElement('p')
  hifStatus.className = 'muted'
  accHif.body.append(hifProgress, hifStatus)
  groupsHost.append(accHif.wrap)

  const accVenue = makeAccordion('standalone-venue-marks', '摄影站位')
  accVenue.wrap.hidden = true
  const venueGrid = document.createElement('div')
  venueGrid.className = 'grid-2'
  const venueSelects = ['舞台中央', '左侧站位', '右侧站位'].map((name, slot) => {
    const label = document.createElement('label')
    label.className = 'field-stack'
    const select = document.createElement('select')
    select.addEventListener('change', () => command('stage.performance.set',
      { target: 'venueActor', slot, actor: Number(select.value) }))
    label.append(name, select)
    venueGrid.append(label)
    return select
  })
  accVenue.body.append(venueGrid)
  groupsHost.append(accVenue.wrap)

  function renderVenueMarks(next, visible, roster, currentCast) {
    accVenue.wrap.hidden = !visible
    if (!visible) return
    const signature = JSON.stringify(roster.map(({ id, label }) => [id, label]))
    for (const [slot, select] of venueSelects.entries()) {
      if (select.dataset.choices !== signature) {
        select.dataset.choices = signature
        select.replaceChildren(new Option('不绑定角色', '0'),
          ...roster.map(actor => new Option(actor.label, actor.id)))
      }
      select.disabled = changing || !next.venueMarksReady || !roster.length
      select.value = String(currentCast[slot] ?? 0)
    }
  }

  function renderHifActor(next, standalone, roster, actorId) {
    accHif.wrap.hidden = !standalone
    if (!standalone) return
    const clock = next.hifActor
    const signature = JSON.stringify(roster.map(({ id, label }) => [id, label]))
    if (hifActor.dataset.choices !== signature) {
      hifActor.dataset.choices = signature
      hifActor.replaceChildren(new Option('不绑定角色', '0'), ...roster.map(actor => new Option(actor.label, actor.id)))
    }
    hifActor.value = String(actorId || 0)
    const ready = Boolean(clock?.ready) && !changing
    hifActor.disabled = !ready || !roster.length
    hifMotion.disabled = hifMark.disabled = hifFollow.disabled = !ready
    hifCamera.disabled = !ready || !next.cameraPresetReady || Boolean(next.presetCameraSuspended)
    hifCamera.checked = Boolean(next.presetCameraRequested)
    hifMic.disabled = !ready || !next.actorPropsReady
    hifMic.checked = Boolean(next.actorPropsReady && next.actorPropsEnabled)
    hifOffset.disabled = !ready || !clock.follow
    hifMotion.value = String(clock?.motion ?? 0)
    for (const [index, option] of Array.from(hifMark.options).entries())
      option.hidden = index >= (clock?.markCount ?? 5)
    hifMark.value = String(Math.max(0, clock?.mark ?? 0))
    hifFollow.checked = clock?.follow ?? true
    if (document.activeElement !== hifOffset) hifOffset.value = String(clock?.offset ?? 0)
    hifPlay.hidden = hifFollow.checked
    hifPlay.disabled = hifProgress.disabled = !ready || hifFollow.checked || !actorId
    hifPlay.textContent = clock?.playing ? '暂停动作' : '播放动作'
    hifProgress.max = String(clock?.duration || 1)
    if (!hifScrubbing) hifProgress.value = String(clock?.time ?? 0)
    hifStatus.textContent = next.performanceError || (clock?.ready
      ? `${(clock.time ?? 0).toFixed(2)} / ${clock.duration.toFixed(2)} 秒`
      : '角色动作轨尚未就绪')
  }

  // =========================================================================
  // 2. 镜头与光学（默认展开）
  // =========================================================================
  const accCamera = makeAccordion('acc-camera', '镜头与光学', [
    { id: 'sum-cam', text: '预设镜头', on: false },
  ])

  function cameraSection(title) {
    const section = document.createElement('section')
    section.className = 'cameraSection'
    const heading = document.createElement('h3')
    heading.textContent = title
    const grid = document.createElement('div')
    grid.className = 'grid-2 cameraOptions'
    section.append(heading, grid)
    accCamera.body.append(section)
    return grid
  }
  const camTop = cameraSection('镜头接管')
  const camOptGrid = cameraSection('光学效果')
  const framing = cameraSection('画面构图')
  const presetCamera = makeSwitch(camTop, 'performance-camera', '使用场景预设镜头',
    enabled => void command('stage.performance.set', { target: 'camera', enabled }))
  presetCamera.title = '开启时让 Stage 接管镜头。若镜头已交给 Motion，再开启即可取回。'


  const panoramaRow = document.createElement('div')
  panoramaRow.className = 'cameraSection cameraPosition'
  panoramaRow.hidden = true
  const panoramaSelect = document.createElement('select')
  panoramaSelect.id = 'stage-panorama'
  panoramaSelect.setAttribute('aria-label', '全景机位')
  const panoramaLabel = document.createElement('label')
  panoramaLabel.htmlFor = panoramaSelect.id
  panoramaLabel.textContent = '全景机位'
  const panoramaNames = ['原曲自动', '正面 · 胸像', '正面 · 半身', '正面 · 全身',
    '左摇臂', '右摇臂', '无人机', '舞台左侧', '舞台右侧']
  panoramaSelect.addEventListener('change', () => void command('stage.performance.set',
    { target: 'panorama', index: Number(panoramaSelect.value) }))
  const exclusiveHint = document.createElement('small')
  exclusiveHint.hidden = true
  const panoramaHeading = document.createElement('h3')
  panoramaHeading.append(panoramaLabel, exclusiveHint)
  const panoramaField = document.createElement('div')
  panoramaField.className = 'panoramaField'
  const timeTag = document.createElement('span')
  timeTag.className = 'cameraTime'
  panoramaField.append(panoramaSelect, timeTag)
  panoramaRow.append(panoramaHeading, panoramaField)
  const heightWrap = document.createElement('div')
  heightWrap.style.display = 'flex'
  heightWrap.style.alignItems = 'center'
  heightWrap.style.gap = '8px'
  const nativeCameraHeight = makeSwitch(heightWrap, 'performance-native-camera-height', '原曲镜头高度校正',
    enabled => void command('stage.performance.set', { target: 'nativeCameraHeight', enabled }))
  const nativeCameraHeightStatus = document.createElement('output')
  nativeCameraHeightStatus.className = 'pill'
  nativeCameraHeightStatus.setAttribute('for', nativeCameraHeight.id)
  heightWrap.append(nativeCameraHeightStatus)
  framing.append(heightWrap)

  const liveDepth = makeSwitch(camOptGrid, 'performance-camera-live-depth', '使用原 Live 景深',
    enabled => void command('stage.performance.set', { target: 'cameraDepth', enabled }))
  liveDepth.title = '关闭时停用舞台景深，保留摄影原有的对焦设置。'

  const liveZoom = makeSwitch(camOptGrid, 'performance-camera-live-zoom', '使用原 Live 镜头倍率',
    enabled => void command('stage.performance.set', { target: 'cameraZoom', enabled }))
  liveZoom.title = '开启时保留原 Live 的横向取景，摄影画幅在上下扩展。'

  const letterbox = makeSwitch(framing, 'performance-camera-letterbox', '显示上下黑边 (Letterbox)',
    enabled => void command('stage.performance.set', { target: 'cameraLetterbox', enabled }))
  letterbox.title = '使用原 Live 的宽幅显示区域。'

  const isolateColliders = makeSwitch(camTop, 'performance-isolate-colliders', '隔离原摄影背景碰撞',
    enabled => settings('suppressOriginalColliders', enabled), true)

  camTop.parentElement.after(panoramaRow)
  const endingRow = document.createElement('div')
  endingRow.className = panoramaRow.className
  endingRow.hidden = true
  const endingLabel = document.createElement('label')
  endingLabel.textContent = '结局机位'
  const endingSelect = document.createElement('select')
  endingLabel.htmlFor = endingSelect.id = 'stage-ending-camera'
  endingSelect.addEventListener('change', () => void command('stage.performance.set',
    {target:'endingCamera', index:Number(endingSelect.value)}))
  const endingField = document.createElement('div')
  endingField.className = panoramaField.className
  const endingMode = document.createElement('span')
  endingMode.className = 'pill'
  endingField.append(endingSelect, endingMode)
  const endingTitle = document.createElement('h3')
  endingTitle.append(endingLabel)
  endingRow.append(endingTitle, endingField)
  const variantRow = document.createElement('div')
  variantRow.className = panoramaRow.className
  variantRow.hidden = true
  const variantField = document.createElement('div')
  variantField.className = panoramaField.className
  const variant = document.createElement('select')
  variant.id = 'stage-ending-version'
  variant.setAttribute('aria-label','结局版本')
  variant.addEventListener('change',()=>{
    const entry=endingSong?.endingChoices.find(v=>v.version===variant.value && v.actor===endingSong.ending.actor)
    if(!entry || changing || entry.version===snapshot.performanceVersion)return
    void changeStage('stage.mountNative',{id:entry.scene,version:entry.version},undefined,matchingSinger)
  })
  const variantTitle=document.createElement('h3')
  variantTitle.textContent='结局版本'
  variantField.append(variant)
  variantRow.append(variantTitle,variantField)
  panoramaRow.after(variantRow,endingRow)
  const fineCamera = cameraSection('镜头微调')
  fineCamera.classList.add('cameraFine')
  const resetCamera = document.createElement('button')
  resetCamera.type = 'button'
  resetCamera.className = 'btn btn-outline btn-sm'
  resetCamera.textContent = '还原微调'
  resetCamera.onclick = () => command('stage.performance.set', {target:'cameraFineReset'})
  fineCamera.previousElementSibling.append(resetCamera)
  const lensInputs = [
    ['cameraHeightCm','高度偏移','cm',-100,100,1,0,'正值升高，负值降低'],
    ['cameraMagnification','画面倍率','×',0.5,2,0.01,1,'大于 1 放大，小于 1 缩小'],
    ['cameraFocusM','焦点偏移','m',-5,5,0.01,0,'正值移远，负值移近'],
    ['cameraBlur','虚化强度','%',0,200,1,100,'100% 沿用原曲虚化半径']
  ].map(([target,title,unit,min,max,step,base,hint]) => {
    const field=document.createElement('div')
    field.className='field-stack'
    const label=document.createElement('label')
    const input=document.createElement('input')
    input.type='number'
    input.id=label.htmlFor='fine-'+target
    Object.assign(input,{min,max,step,value:base})
    label.textContent=title+' · '+unit
    field.title=hint+'。左右拖动，Shift 精调，Ctrl / Alt 加速'
    const scale=target==='cameraBlur'?100:1
    const send=value=>command('stage.performance.set',{target,value:value/scale})
    input.addEventListener('change',()=>{
      if(input.value!=='' && input.validity.valid) send(input.valueAsNumber)
      else input.value=input.dataset.last
    })
    field.append(label,placementControl(input,send))
    fineCamera.append(field)
    return {input,target,base,scale}
  })
  const fineHint=document.createElement('small')
  fineHint.className='muted'
  fineCamera.append(fineHint)
  groupsHost.append(accCamera.wrap)

  // =========================================================================
  // 3. 灯光与舞台环境（默认折叠）
  // =========================================================================
  const accLighting = makeAccordion('acc-lighting', '灯光与环境', [
    { id: 'sum-environment', text: '', on: false },
    { id: 'sum-lights', text: '灯光组', on: true },
    { id: 'sum-tracks', text: '原生轨道', on: false },
  ])

  const conflictBox = document.createElement('div')
  conflictBox.className = 'sub-box'
  const conflictLabel = document.createElement('div')
  conflictLabel.className = 'sub-label'
  conflictLabel.textContent = '光影冲突处理'
  conflictBox.append(conflictLabel)
  const preservePhotography = makeSwitch(conflictBox, 'preserve-photography', '屏蔽导入舞台自带的灯效',
    checked => settings('preservePhotography', checked))

  const lightChipBox = document.createElement('div')
  lightChipBox.className = 'sub-box'
  const lightChipLabel = document.createElement('div')
  lightChipLabel.className = 'sub-label'
  lightChipLabel.textContent = '灯光分组快捷开关'
  const chipGrid = document.createElement('div')
  chipGrid.className = 'chip-grid'
  const lightGroupInputs = lightingGroups.map((label, index) => {
    const chip = document.createElement('label')
    chip.className = 'toggle-chip'
    const input = document.createElement('input')
    input.id = 'lighting-group-' + index
    input.type = 'checkbox'
    input.disabled = true
    input.addEventListener('change', () => settings('lightingGroup', input.checked, index))
    chip.append(input, document.createTextNode(label))
    chipGrid.append(chip)
    return input
  })
  lightChipBox.append(lightChipLabel, chipGrid)

  const trackBox = document.createElement('div')
  trackBox.className = 'sub-box'
  const trackLabel = document.createElement('div')
  trackLabel.className = 'sub-label'
  trackLabel.textContent = '原生舞台轨道矩阵'
  const trackGrid = document.createElement('div')
  trackGrid.className = 'grid-3'
  const trackInputs = trackMatrix.map(item => ({
    ...item,
    input: makeSwitch(trackGrid, `stage-track-${item.track}`, item.label,
      enabled => settings('track', enabled, item.track)),
  }))
  trackBox.append(trackLabel, trackGrid)

  accLighting.body.append(conflictBox, lightChipBox, trackBox)
  const externalEffects=document.createElement('div')
  externalEffects.id='external-effects'
  accLighting.body.prepend(externalEffects)
  groupsHost.append(accLighting.wrap)

  // Share the player source selector with the library and the details dialog.
  const vocalRow = document.createElement('div')
  vocalRow.className = 'dockVocal'
  vocalRow.hidden = true
  const vocalField = document.createElement('label')
  vocalField.innerHTML = I('mic', 15)
  let examTracks = null
  const vocalVersion = document.createElement('select')
  vocalVersion.id = 'performance-vocal-version'
  vocalVersion.setAttribute('aria-label','演出音源')
  vocalVersion.addEventListener('change', () => {
    if(examTracks)return command('stage.performance.set',{target:'examMusic',version:vocalVersion.value})
    if(endingSong)return switchEndingSinger(vocalVersion.value,vocalVersion.value==="")
    void command('stage.performance.set',{target:'vocalVersion',version:vocalVersion.value})
  })
  vocalField.append(vocalVersion)
  vocalRow.append(vocalField)
  const vocalSync = document.createElement('label')
  vocalSync.className = 'switch'
  vocalSync.title = '选人时自动切换音源'
  vocalSync.innerHTML = I('vocalSync', 16)
  const autoVocalActor = document.createElement('input')
  autoVocalActor.type = 'checkbox'
  autoVocalActor.id = 'performance-auto-vocal-actor'
  autoVocalActor.addEventListener('change', () => {
    if(endingSong){syncEndingActor=autoVocalActor.checked;return}
    void command('stage.performance.set',{target:'autoVocalActor',enabled:autoVocalActor.checked})
  })
  vocalSync.append(autoVocalActor)
  autoVocalActor.setAttribute('aria-label', vocalSync.title)
  byId('console-stage-name').parentElement.after(vocalRow)

  // Keep the settings checkbox connected for native change events.
  const volRow = document.createElement('div')
  volRow.className = 'transport-row'
  let audibleGain=100, gainStage=''
  const stageMute = makeSwitch(volRow, 'stage-mute', '歌曲静音', checked => {
    if(snapshot?.sourceKind===2)transport('effects',{gain:checked?0:audibleGain})
    else settings('mute',checked)
  })
  const stageVolume = document.createElement('input')
  stageVolume.id = 'stage-volume'
  stageVolume.type = 'range'
  stageVolume.className = 'timeline-range'
  stageVolume.min = '0'
  stageVolume.max = '100'
  stageVolume.step = '1'
  stageVolume.value = '100'
  stageVolume.disabled = true
  const volLabel = document.createElement('span')
  volLabel.className = 'mono'
  volLabel.textContent = '100%'
  stageVolume.addEventListener('input', () => {
    const gain = stageVolume.valueAsNumber
    volLabel.textContent = `${gain}%`
    if (snapshot?.sourceKind === 2) transport('effects', {gain})
    else settings('volume', gain / 100)
  })
  const speaker=document.createElement('button')
  speaker.className='icon'
  speaker.onclick=()=>stageMute.click()
  volRow.hidden=true
  const volumePanel = byId('volume-controls')
  stageVolume.setAttribute('aria-label', '舞台音量')
  vocalRow.append(vocalSync)
  volumePanel.append(volRow,speaker,stageVolume,volLabel)
  volumePanel.setAttribute('aria-label', '调整音量')
  volumePanel.setAttribute('role', 'group')

  // =========================================================================
  // 5. 高级 · 原生轨道检查器（默认折叠）
  // =========================================================================
  const accInspector = makeAccordion('acc-inspector', '轨道检查器', [
    { id: 'sum-inspector', text: '原生轨道', on: false },
  ])
  groupsHost.append(accInspector.wrap, externalPanels.plugins)

  const inspector = createTrackInspector({
    seek: seconds => transport('seek', { seconds }),
    settings,
    setSweat: (slot, enabled) => void command('stage.performance.set', { target: 'actorSweat', slot, enabled }),
  })
  const inspectorCard = byId('stage-track-inspector')
  if (inspectorCard) {
    inspectorCard.classList.remove('panel-card')
    accInspector.body.append(inspectorCard)
  }

  let actorOptions = ''
  let rosterKey = ''
  let roster = []

  position.addEventListener('pointerdown', () => { dragging = true })
  for (const event of ['pointerup', 'pointercancel', 'blur']) {
    position.addEventListener(event, () => { dragging = false })
  }
  position.addEventListener('change', () => {
    dragging = false
    const seconds = position.valueAsNumber
    if (transportClock(snapshot).music) transport('seekMusic', {seconds, examMusic:snapshot.examMusic})
    else transport('seek', {seconds})
  })
  play.addEventListener('click', () => transport('play', { value: !snapshot?.playing }))
  stageSubtitles?.addEventListener('change', () => settings('subtitles', stageSubtitles.checked))
  subtitleOverlay?.addEventListener('change', () => settings('subtitleOverlay', subtitleOverlay.checked))
  function stepFrame(delta) {
    if (!snapshot || !snapshot.duration) return
    const fps = Number(snapshot.presetCameraUpdateFps) === 30 ? 30 : 60
    const base = Number.isFinite(snapshot.time) ? snapshot.time : position.valueAsNumber
    const target = Math.max(0, Math.min(snapshot.duration, base + delta / fps))
    if (snapshot.playing) transport('play', { value: false })
    transport('seek', { seconds: target })
  }
  prevFrame?.addEventListener('click', () => stepFrame(-1))
  nextFrame?.addEventListener('click', () => stepFrame(1))
  loop.addEventListener('change', () => settings('loop', loop.checked))
  unload.addEventListener('click', () => {
    if (!operating) void changeStage('stage.unmount')
  })

  function setFoldState(button, expanded, label) {
    button.setAttribute('aria-expanded', String(expanded))
    button.title = (expanded ? '收起' : '展开') + label
    button.setAttribute('aria-label', button.title)
  }

  const lyricsBar = byId('stage-lyrics-bar')
  const dockBtn = byId('dock-toggle')
  function foldLyrics(collapsed) {
    lyricsBar.hidden = collapsed
    setFoldState(dockBtn, !collapsed, '舞台歌词栏')
  }
  dockBtn.addEventListener('click', () => foldLyrics(!lyricsBar.hidden))

  function render(next, catalogItem, busy, versions = [], autoEnding=false) {
    const sameStage = snapshot?.activeStageId === next.activeStageId
    snapshot = next
    changing = busy || next.mountStatus === 2
    if (restartVocal) {
      const {stageId, version} = restartVocal
      if (changing || next.activeStageId !== stageId || next.playing || next.mountStatus !== 1 ||
          (!next.finalFrameHeld && next.time > 0)) restartVocal = null
      else if (!next.vocalSwitchPending && !next.finalFrameHeld) {
        restartVocal = null
        if (next.audioReady && !next.performanceError && (version === next.performanceVersion ||
            (!next.performanceVersion && version === 'vocal-' + next.performanceSinger))) {
          transport('play', {value:true})
        }
      }
    }
    const mounted = next.mountStatus === 1
    endingSong=mounted && catalogItem?.ending ? catalogItem : null
    matchingSinger=autoEnding&&!!endingSong
    if(!changing&&!endingSong){manualEndingActor=undefined;syncEndingActor=true}
    const native = mounted && next.sourceKind === 1
    const hifStage = native && (Boolean(next.hifActor?.ready) ||
      next.activeStageId === 'env_3d_prod_hifstage-00-00-noon' ||
      next.activeStageId === 'env_3d_prod_hifstage-00-00-noon-exam-final02')
    const endingStage = native && !catalogItem?.ending && catalogItem?.category === '结局舞台'
    const standalone = native && (hifStage || endingStage || catalogItem?.category === '考试舞台')
    const roar = native && Boolean(next.nativeTimeline)
    const meni = mounted && next.sourceKind === 2 && Boolean(next.meni)
    const external = mounted && next.sourceKind === 2
    const timeline = (roar || external) && next.duration > 0
    const locked = changing || (meni && next.meniFollow)

    inspector.render(next, roar && timeline && !next.externalProfile, locked, catalogItem?.ending?.timeline)
    accInspector.wrap.hidden = mounted ? !(roar && timeline) || !!next.externalProfile : false

    const name = next.externalPackageName || (native ? (catalogItem?.musicTitle || catalogItem?.displayName || next.activeStageId) :
      meni ? 'Meni Shuki Rush' : next.activeStageId?.replace(/\.(bundle|unity3d)$/i, ''))
    const stageName = byId('console-stage-name')
    const stageTitle = mounted ? (name ?? '') :
      changing ? '正在切换舞台' : next.mountStatus === -1 ? '舞台接入失败' : '未接入舞台'
    if (stageName.textContent !== stageTitle) stageName.textContent = stageName.title = stageTitle
    const source = byId('console-stage-source')
    const externalStage = external || Boolean(next.externalProfile)
    const assetId = mounted && byId('stage-show-asset-id').checked ? (next.activeStageId ?? '') : ''
    const asset = byId('console-asset-id')
    asset.hidden = !assetId
    if (asset.textContent !== assetId) asset.textContent = asset.title = assetId
    const stageCategory = catalogItem?.category?.replace(/ Live 舞台$/, ' Live') || '内置舞台'
    const metadata = externalStage ? (next.externalProfile ? '外部演出' : '外部舞台') : stageCategory
    if (source.textContent !== metadata) source.textContent = source.title = metadata

    const thumb = byId('console-thumb')
    if (thumb) {
      thumb.classList.toggle('externalThumb',!!(external||next.externalProfile))
      if (native && catalogItem?.id) {
        const item = {id:catalogItem.id,art:catalogItem.art ?? stageArt[catalogItem.id]?.art}
        const singer = catalogItem.ending?.actor || vocalCoverCharacter(next.performanceVersion,next.performanceSinger)
        const cover = liveArt(item,singer,'jacket')
        thumb.dataset.coverKey = cover.key
        const url = coverSrc(cover.key)
        if (thumb.dataset.cover !== url || !thumb.style.backgroundImage) {
          thumb.dataset.cover = url
          thumb.style.backgroundImage = (url ? `url('${url}'), ` : '')+'linear-gradient(135deg, #3b82f6, #8b5cf6)'
        }
        let swap = thumb.querySelector('button')
        if (cover.alternate && catalogItem.timelineAssetKey && !catalogItem.ending) {
          if (!swap) {
            swap = document.createElement('button')
            swap.type = 'button'
            swap.className = 'artSwitch'
            swap.innerHTML = I('layers',16)
            thumb.replaceChildren(swap)
          }
          swap.title = swap.ariaLabel = cover.common ? '切换到歌手封面' : '切换到通用封面'
          swap.onclick = () => {
            toggleLiveArt(item.id,singer)
            document.dispatchEvent(new Event('stage-cover-change'))
          }
        } else if (thumb.firstChild) thumb.replaceChildren()
      } else if (mounted) {
        delete thumb.dataset.coverKey
        thumb.style.backgroundImage = ''
        thumb.innerHTML = external || next.externalProfile ? I('layers',28) : STAGE_ICON_SVG
      } else {
        delete thumb.dataset.coverKey
        thumb.style.backgroundImage = ''
        thumb.innerHTML = STAGE_ICON_SVG
      }
    }

    unload.disabled = changing || !mounted
    photo.update(next.activeStageId || next.stageId, unload.disabled, byId('console-stage-name').textContent, timeline && !locked, next.frameRate?.ssaa, next)
    byId('stage-transport').hidden = !timeline
    const dock = byId('console-dock')
    if (dock) dock.classList.toggle('dock-disabled', !mounted)
    dockBtn.hidden = !mounted || !timeline || !next.subtitlesReady
    if (!mounted || !sameStage) foldLyrics(false)
    const lightingTitle = meni ? '灯光与调色' : '灯光与环境'
    if (accLighting.titleEl.textContent !== lightingTitle) accLighting.titleEl.textContent = lightingTitle
    if(externalStage && next.external){
      updateCount(byId('sum-ext-tracks'),'绑定人物',next.external.bound)
      updateCount(byId('sum-ext-cues'),'显示道具',next.external.propCount)
    }
    externalPanels.materials.hidden=!external
    externalPanels.tracks.hidden=!external
    externalPanels.plugins.hidden=!(external || (mounted && next.externalProfile))
    externalPanels.alignment.hidden=!meni
    const arrangement = mounted && externalStage && !!next.external && (meni || next.duration>0)
    externalPanels.cues.hidden=!arrangement
    externalEffects.hidden=!(mounted && externalStage && next.external)
    accCast.wrap.hidden = external || standalone
    accCamera.wrap.hidden = external || hifStage || (standalone && !next.cameraPresetReady)
    groupsHost.classList.toggle('console-idle', !mounted)

    const performers = next.performers ?? []
    const key = JSON.stringify(performers.map(({ id, label }) => [id, label]))
    if (key !== rosterKey) {
      rosterKey = key
      roster = performerOptions(performers)
    }
    const identities = new Set(performers.map(({label}) => performerName(label)).filter(Boolean))
    for (const pill of characterCounts) updateCount(pill, '已识别角色', identities.size)
    updateCount(propCount, '演出道具', next.actorPropsReady)
    const currentCast = next.presetCast ?? [0, 0]
    const selectedCount = currentCast.filter(Boolean).length
    renderHifActor(next, hifStage, roster, currentCast[0])
    renderVenueMarks(next, standalone && !hifStage, roster, currentCast)
    if (!mounted) {
      autoFilledStage = ''
    } else if (!next.nativeAutoCast && !standalone && !changing && next.activeStageId && autoFilledStage !== (catalogItem?.ending?.version || next.activeStageId) && roster.length > 0) {
      const anySlotReady = cast.some((_, slot) => next.performanceActorSlots?.[slot] ?? (slot < 2 && next.actorPresetReady))
      if (anySlotReady) {
        autoFilledStage = catalogItem?.ending?.version || next.activeStageId
        if (selectedCount === 0) {
          if (catalogItem?.ending) {
            const matched=matchingSinger&&matchEndingSinger(endingSong,catalogItem.ending.number,next,manualEndingActor)
            if(matched&&matched.version!==next.performanceVersion){
              queueMicrotask(()=>switchEndingSinger(matched.version,true))
              return
            }
            const actor=endingActor(next,catalogItem.ending,manualEndingActor)
            if(actor){
              if(next.autoVocalActor)void command('stage.performance.set',{target:'autoVocalActor',enabled:false})
              void command('stage.performance.set',{target:'actor',slot:0,actor})
            }
          } else triggerAutoFill(next)
          // Auto-binding slot 0 queues a singer match. Keep the explicit solo
          // version for this initial binding without changing future actor swaps.
          if (native && !catalogItem?.ending && stageArt[next.activeStageId]?.slots === 1 && next.autoVocalActor &&
              vocalCoverCharacter(next.performanceVersion)) {
            void command('stage.performance.set', { target: 'vocalVersion', version: next.performanceVersion })
          }
        }
      }
    }
    const sumCast = byId('sum-cast')
    if (sumCast) {
      sumCast.textContent = selectedCount ? `已选 ${selectedCount} 人` : '未选角色'
      sumCast.classList.toggle('on', selectedCount > 0)
    }

    const noPreset = !next.actorPresetReady && !next.cameraPresetReady &&
      !next.performanceActorSlots?.some(Boolean) && !next.presetActorsActive && !next.presetCameraActive
    const optionsKey = JSON.stringify([roster, currentCast, noPreset])
    if (actorOptions !== optionsKey) {
      actorOptions = optionsKey
      cast.forEach((select, slot) => {
        if (noPreset) {
          select.replaceChildren(new Option('当前舞台没有可用的演出动作或镜头预设。', '0'))
          return
        }
        select.replaceChildren(new Option('不绑定角色', '0'))
        for (const actor of roster) {
          const occupiedSlot = currentCast.indexOf(actor.id)
          const option = new Option(actor.label, String(actor.id))
          if (occupiedSlot >= 0) option.dataset.badge = `角色位 ${occupiedSlot + 1}`
          select.add(option)
        }
        select.value = String(currentCast[slot] ?? 0)
      })
    }
    cast.forEach((select, slot) => {
      const ready = next.performanceActorSlots?.[slot] ?? (slot < 2 && next.actorPresetReady)
      slotButtons[slot].hidden = !ready
      select.disabled = changing || !ready || !roster.length
    })
    slotToolbar.hidden = slotButtons.every(button => button.hidden)
    if (slotButtons[activeSlot].hidden) {
      const firstReady = slotButtons.findIndex(button => !button.hidden)
      if (firstReady >= 0) selectSlot(firstReady)
    }
    faces.forEach(({ label, select }, slot) => {
      const data = next.actorFaceOptions?.[slot]
      const choices = data?.choices ?? []
      label.hidden = !choices.length
      select.disabled = changing
      const signature = JSON.stringify([data?.vocalFace, choices])
      if (select.dataset.choices !== signature) {
        select.dataset.choices = signature
        const vocal = data?.vocalFace
        const automatic = vocal === 'none' ? '跟随音源（原版共用表情）'
          : vocal ? `跟随音源（${faceName(vocal, choices.indexOf(vocal))}）` : '自动匹配摄影角色'
        select.replaceChildren(new Option(automatic, 'auto'), new Option('沿用该角色位原版表情', 'none'),
          ...choices.map((code, index) => new Option(faceName(code, index), code)))
      }
      select.value = data?.selected ?? 'auto'
    })
    placements.forEach(({ follow: followLayout, hideUnbound, reset, fields, digitalEffect, reason, inputs }, slot) => {
      const info = next.performancePlacements?.[slot]
      const selected = Boolean(currentCast[slot])
      const editPlacement = selected && !changing && Boolean(info?.ready)
      fields.closest('fieldset').hidden = !selected && !(digitalEffect && next.virtualActorEffectAvailable)
      fields.hidden = !selected
      reset.hidden = !selected
      reset.disabled = !editPlacement
      followLayout.closest('label').hidden = !selected
      followLayout.disabled = !editPlacement || !info?.hasLayout
      hideUnbound.disabled = changing
      hideUnbound.checked = next.hideUnboundActors !== false
      followLayout.checked = Boolean(info?.hasLayout && info.followLayout)
      if (digitalEffect) {
        digitalEffect.closest('label').hidden = !next.virtualActorEffectAvailable
        digitalEffect.disabled = changing || !next.virtualActorEffectAvailable
        digitalEffect.checked = Boolean(next.virtualActorEffectEnabled)
      }
      reason.textContent = !info?.ready ? '当前角色的根节点尚未确认。' :
        catalogItem?.musicTitle === 'Roar' && slot === 1 && followLayout.checked ? '开场从舞台下方出现' : ''
      reason.hidden = !selected || !reason.textContent
      for (const [key, input] of inputs) {
        input.disabled = !editPlacement
        if (document.activeElement !== input) input.value = String(Number((info?.[key] ?? 0).toFixed(2)))
      }
    })

    // Audio & vocal
    examTracks = roar && !catalogItem?.ending ? catalogItem?.examTracks : null
    vocalVersion.setAttribute('aria-label',examTracks?'考试配乐':'演出音源')
    const canSwitchVocal = !examTracks && roar && versions.length >= 2
    const fixedVocal = !canSwitchVocal && (roar || (external && timeline && next.external?.audioReady))
    const fixedLabel = fixedVocal && !external
      ? endingSong?.ending.actorName || characterName(vocalCoverCharacter(next.performanceVersion, next.performanceSinger)) || versions[0]?.label || '固定音源'
      : '固定音源'
    vocalRow.hidden = !canSwitchVocal && !fixedVocal
    source.parentElement.hidden = !mounted || !vocalRow.hidden
    vocalSync.hidden = !!examTracks || vocalRow.hidden || (!fixedVocal && next.autoVocalActor === undefined)
    const syncTitle = fixedVocal ? '固定音源，不支持切换演唱者' : '选人时自动切换音源'
    if (vocalSync.title !== syncTitle) {
      vocalSync.title = syncTitle
      autoVocalActor.setAttribute('aria-label', syncTitle)
    }
    const versionSignature = JSON.stringify(examTracks ?? (canSwitchVocal ? versions : fixedLabel))
    if (vocalVersion.dataset.choices !== versionSignature) {
      vocalVersion.dataset.choices = versionSignature
      const options = examTracks ? examTracks.map(([id,label])=>new Option(label,id)) : canSwitchVocal
        ? versions.map(({ id, label }) => new Option(id === '' ? '自动匹配' : label, id))
        : [new Option(fixedLabel, '')]
      if (globalThis.CSS?.supports?.('appearance', 'base-select')) {
        const trigger = document.createElement('button')
        trigger.type = 'button'
        trigger.append(document.createElement('selectedcontent'))
        vocalVersion.replaceChildren(trigger, ...options)
      } else {
        vocalVersion.replaceChildren(...options)
      }
    }
    vocalVersion.value = examTracks ? next.examMusic ?? '' : canSwitchVocal && !matchingSinger && !next.automaticVocal ? (next.performanceVersion ?? '') : ''
    vocalVersion.disabled = changing || (!examTracks && (!canSwitchVocal || !next.audioReady))
    autoVocalActor.checked = canSwitchVocal && (endingSong ? syncEndingActor : next.autoVocalActor !== false)
    autoVocalActor.disabled = !canSwitchVocal || changing || !next.actorPresetReady

    renderFineTuning()

    // Camera & Optics
    presetCamera.disabled = changing || !next.cameraPresetReady || Boolean(next.presetCameraSuspended)
    presetCamera.checked = mounted && Boolean(next.presetCameraRequested)
    variantRow.hidden=!endingSong
    variantRow.style.display=endingSong?'':'none'
    if(endingSong){
      const entries=endingSong.endingChoices.filter(v=>v.actor===endingSong.ending.actor)
      if(variant.dataset.version!==next.performanceVersion){
        variant.dataset.version=next.performanceVersion
        variant.replaceChildren(...entries.map(v=>new Option('结局 '+v.number+' · '+place(v),v.version)))
      }
      variant.value=next.performanceVersion
      variant.disabled=changing||entries.length<2
    }
    const endingCount = mounted && next.endingCameraCount === 6 ? 6 : 0
    const endingVisible = mounted && Boolean(catalogItem?.ending || endingCount)
    const autoCuts = next.performanceVersion?.startsWith('ending-001-')
    endingRow.hidden = !endingVisible
    endingRow.style.display = endingVisible ? '' : 'none'
    endingSelect.hidden = !endingCount
    endingSelect.style.display = endingCount ? '' : 'none'
    endingMode.hidden = Boolean(endingCount)
    endingMode.textContent = !endingVisible || endingCount ? '' : autoCuts ? '原版自动切镜'
      : next.endingCameraCount == null ? '重启游戏后启用 6 个机位' : '机位尚未就绪'
    endingLabel.textContent = endingCount ? '结局机位 · 单人' : '结局机位'
    if (endingCount && !endingSelect.options.length)
      endingSelect.replaceChildren(...Array.from({length:endingCount}, (_,i)=>new Option('机位 '+(i+1),String(i))))
    endingSelect.disabled = changing || !endingCount
    endingSelect.value = String(next.endingCameraIndex ?? 0)
    const mask = mounted ? (next.panoramaMask ?? 0) : 0
    panoramaRow.hidden = !mask
    panoramaRow.style.display = mask ? '' : 'none'
    const unit = next.exclusiveUnit || 0
    const choices = unit === 1 ? ['原曲自动', '花海咲季位', '藤田琴音位', '月村手毬位']
      : unit === 2 ? ['原曲自动', '花海佑芽位', '秦谷美铃位', '十王星南位']
      : unit === 3 ? ['原曲自动', '筱泽广位', '仓本千奈位']
      : unit === 4 ? ['原曲自动', '有村麻央位', '姬崎莉波位']
      : unit === 5 ? ['原曲自动', '葛城莉莉娅位', '紫云清夏位']
      : unit === 6 ? ['原曲自动', '有村麻央位', '雨夜燕位'] : panoramaNames
    const start = Number(next.exclusiveStart)
    const end = Number(next.exclusiveEnd)
    const timeRange = unit && Number.isFinite(start) && Number.isFinite(end) && end > start
      ? start.toFixed(2) + '–' + end.toFixed(2) + ' 秒' : ''
    const choiceKey = mask + '/' + unit + '/' + timeRange
    if (mask && panoramaSelect.dataset.mask !== choiceKey) {
      panoramaSelect.dataset.mask = choiceKey
      panoramaSelect.setAttribute('aria-label', unit ? '角色专属镜头' : '全景机位')
      panoramaSelect.replaceChildren(...choices.flatMap((name, i) => {
        if (i && !(mask & (1 << (i - 1)))) return []
        const option = new Option(name, String(i))
        if (i && timeRange) option.dataset.badge = timeRange
        return [option]
      }))
    }
    panoramaSelect.disabled = !mask || presetCamera.disabled || !presetCamera.checked
    panoramaSelect.value = String(next.panoramaChoice ?? 0)
    const selectedTime = panoramaSelect.selectedOptions[0]?.dataset.badge || ''
    if (timeTag.textContent !== selectedTime) timeTag.textContent = selectedTime
    timeTag.hidden = !selectedTime
    const title = unit ? '角色专属镜头' : '全景机位'
    if (panoramaLabel.textContent !== title) panoramaLabel.textContent = title
    const status = unit ? !next.panoramaChoice || panoramaSelect.disabled ? '' : next.panoramaActive
      ? '跟拍中' : next.time >= start && next.time < end ? '当前使用原曲' : '区间外使用原曲'
      : next.panoramaForced ? '原曲强制切镜中'
      : next.panoramaChoice && !next.panoramaActive && !panoramaSelect.disabled ? '机位未就绪 · 原曲自动' : ''
    exclusiveHint.hidden = !status
    if (exclusiveHint.textContent !== status) exclusiveHint.textContent = status
    const hasProportion = Boolean(next.actorProportion || next.actorFineTuning?.some(slot => slot?.proportion))
    heightWrap.hidden = hasProportion
    heightWrap.style.display = hasProportion ? "none" : "flex"
    nativeCameraHeight.disabled = changing || !next.cameraPresetReady || hasProportion
    nativeCameraHeight.checked = next.nativeCameraHeightEnabled === true
    const cameraSamples = next.cameraHeightPoseSamples
    const cameraDeltaY = (cameraSamples?.selected?.position?.[1] - cameraSamples?.authored?.position?.[1]) * 100
    nativeCameraHeightStatus.textContent = cameraSamples?.nativeHeightSource === "source"
      ? (cameraSamples.nativeHeightApplied && Number.isFinite(cameraDeltaY) ? `ΔY ${cameraDeltaY.toFixed(1)} cm` : '未应用')
      : ''
    nativeCameraHeightStatus.hidden = !nativeCameraHeightStatus.textContent
    liveZoom.disabled = changing || !next.cameraPresetReady
    liveZoom.checked = next.presetCameraUseLiveZoom !== false
    liveDepth.disabled = changing || !next.cameraPresetReady
    liveDepth.checked = next.presetCameraUseLiveDepth !== false
    const fineState=next.cameraFine
    const fineReady=!changing && !!fineState && presetCamera.checked && next.cameraPresetReady
    const depthReady=fineReady && liveDepth.checked && !endingCount
    for(const {input,target,base,scale} of lensInputs){
      input.disabled= !fineReady || (target==='cameraFocusM' && !depthReady) ||
        (target==='cameraBlur' && !(depthReady && fineState.stack))
      const value=Number(((fineState?.[target] ?? base/scale)*scale).toFixed(2))
      input.dataset.last=String(value)
      if(document.activeElement!==input && input.valueAsNumber!==value) input.value=String(value)
    }
    resetCamera.disabled=changing || !fineState || !next.cameraPresetReady
    fineHint.textContent=!fineReady?'开启场景预设镜头后可微调':endingCount?'结局机位不使用舞台景深':
      !liveDepth.checked?'开启原 Live 景深后可调焦点和虚化':!fineState.stack?'当前未连接景深渲染栈，虚化强度不可调':
      '高度正值向上，焦点正值移远 · 左右拖动，Shift 精调'
    letterbox.disabled = changing || !next.cameraPresetReady
    letterbox.checked = Boolean(next.presetCameraLetterboxRequested)
    isolateColliders.disabled = changing || !next.originalBackgroundCollidersReady || Boolean(next.automaticColliderIsolation)
    isolateColliders.checked = mounted && Boolean(next.automaticColliderIsolation || next.suppressOriginalColliders)

    const sumCam = byId('sum-cam')
    if (sumCam) {
      sumCam.textContent = presetCamera.checked ? '预设镜头 · 随出画' : '预设镜头已关'
      sumCam.classList.toggle('on', presetCamera.checked)
    }

    const examNotice = !examTracks ? '' : next.examMusicFailed
      ? (next.examMusicActive ? '配乐切换失败，已保留上一首。' : '游戏未能载入考试配乐，请检查游戏资源或切换曲目。')
      : next.examMusicPending ? '正在载入原版考试配乐…' : ''
    presetStatus.textContent = next.performanceError || examNotice ||
      (noPreset || next.presetActorsActive || next.presetCameraActive ? '' :
        '从当前摄影角色中选人，动作和镜头可分别启用。')

    repairPreset.hidden = !mounted || next.sourceKind !== 1 ||
      next.performanceError !== '演出预设加载失败。舞台场景仍可用。'
    presetStatusRow.hidden = !presetStatus.textContent && repairPreset.hidden
    repairPreset.disabled = changing || repairingPreset

    // Transport
    byId('transport-loop-row').hidden = !roar || next.loop === undefined
    loop.checked = Boolean(next.loop)
    loop.disabled = changing
    position.disabled = play.disabled = locked
    if (prevFrame) prevFrame.disabled = locked
    if (nextFrame) nextFrame.disabled = locked
    const clock = transportClock(next)
    const clockType = clock.music ? 'music' : 'stage'
    if (position.dataset.clock !== clockType) {
      position.dataset.clock = clockType
      position.title = clock.music ? '考试配乐进度 · 拖动只调整音乐，动作独立循环' : '舞台进度'
      position.setAttribute('aria-label', clock.music ? '考试配乐进度' : '舞台进度')
      updateTimeHint()
    }
    position.max = String(clock.duration)
    if (!dragging) position.value = String(clock.time)
    updateTime()
    if (fpsCam) fpsCam.textContent = formatFps(next.cameraFrameRate)
    if (fpsLiveLabel) fpsLiveLabel.textContent = next.liveFrameRateRendered ? 'Live 出画' : 'Live 更新'
    if (fpsLive) fpsLive.textContent = formatFps(next.liveFrameRate)
    play.title=meni&&next.meniFollow?'由 Motion 控制':next.playing?'暂停舞台':next.finalFrameHeld?'从头播放':'播放舞台'
    play.innerHTML=I(next.playing?'pause':'play',19)

    // Lighting & Tracks
    let enabledTracksCount = 0
    for (const item of trackInputs) {
      const available = roar && Boolean((next.availableStageTracks ?? 31) & (1 << item.track))
      const suppressed = available && Boolean(next.suppressedTracks & (1 << item.track))
      item.input.disabled = changing || !available || next.enabledTracks === undefined || suppressed
      item.input.checked = available && Boolean(next.enabledTracks & (1 << item.track))
      if (item.input.checked) ++enabledTracksCount
    }
    const sumTracks = byId('sum-tracks')
    if(sumTracks.parentElement!==trackLabel)trackLabel.append(sumTracks)
    if(byId('sum-lights').parentElement!==lightChipLabel)lightChipLabel.append(byId('sum-lights'))
    if (sumTracks) sumTracks.textContent = `${enabledTracksCount} 条轨道运行`

    let availLights = 0
    let onLights = 0
    lightGroupInputs.forEach((input, index) => {
      const bit = 1 << index
      const has = Boolean(next.availableLightingGroups & bit)
      input.parentElement.hidden = !has
      input.disabled = changing || !mounted || Boolean(next.preservePhotography)
      input.checked = Boolean(next.enabledLightingGroups & bit)
      if (has) {
        ++availLights
        if (input.checked) ++onLights
      }
    })
    lightChipBox.hidden = !availLights
    const sumLights = byId('sum-lights')
    if (sumLights) {
      sumLights.textContent = availLights ? `${onLights}/${availLights} 灯组开启` : '灯光组'
      sumLights.classList.toggle('on', onLights > 0)
    }

    const environment = accLighting.pillEls[0]
    const masked = mounted && next.preservePhotography
    const summary = masked ? '舞台灯效已屏蔽' : availLights ? `${onLights}/${availLights} 灯组开启` :
      roar && next.enabledTracks !== undefined ? `${enabledTracksCount} 条轨道运行` : '暂无可用灯组'
    if (environment.textContent !== summary) environment.textContent = summary
    environment.classList.toggle('on', !masked && (availLights ? onLights > 0 : enabledTracksCount > 0))

    preservePhotography.disabled = changing || !mounted || !next.photographyLightingReady
    preservePhotography.checked = mounted && Boolean(next.preservePhotography)

    // Subtitles & Volume
    const subRow = byId('transport-subtitles-row')
    if (subRow) subRow.hidden = !next.subtitlesReady
    if (stageSubtitles) {
      stageSubtitles.disabled = changing || !mounted || !next.subtitlesReady
      stageSubtitles.checked = Boolean(next.subtitlesEnabled)
    }
    if (subtitleOverlayRow && subtitleOverlay) {
      subtitleOverlayRow.hidden = !mounted || !next.subtitlesReady
      subtitleOverlay.disabled = changing || subtitleOverlayRow.hidden || !next.subtitlesEnabled
      subtitleOverlay.checked = Boolean(next.subtitleOverlayEnabled)
    }
    if (lyrics && lyricsJp && lyricsZh) {
      const rawJp = (next.currentSubtitle || '').trim()
      const jp = plainLyric(rawJp)
      const zh = rawJp ? plainLyric(next.currentSubtitleZh || lyricsDict[rawJp] || lyricsDict[jp] || '') : ''
      updateLyrics(jp, zh, mounted && next.subtitlesReady && next.subtitlesEnabled, sameStage)
    }

    const hasAudio = external ? !!next.external?.audioReady : roar && !!next.audioReady
    stageMute.disabled = stageVolume.disabled = changing || !hasAudio
    const volPct = external ? (next.external?.gain ?? 100) : Math.round(100 * (next.volume ?? 1))
    if(gainStage!==next.activeStageId){gainStage=next.activeStageId;audibleGain=100}
    if(external && volPct>0)audibleGain=volPct
    stageMute.checked = external ? volPct===0 : roar && Boolean(next.muted)
    if (document.activeElement !== stageVolume) {
      stageVolume.value = String(volPct)
      volLabel.textContent = `${volPct}%`
    }
    volumePanel.title = examTracks ? examNotice || (next.audioReady ? '原版考试配乐 · 按原曲循环点播放' : '未选择配乐') : external ? '' : roar
      ? next.audioReady ? (next.venueAudio ? '原版音源与舞台效果同步。' : '演出音源与舞台进度同步。')
        : (next.venueAudio ? '正在准备舞台音源。' : '当前舞台没有可播放的配套音源。')
      : '当前舞台未提供由 Stage 控制的歌曲音源'
    vocalVersion.title = fixedVocal ? metadata + ' · ' + vocalSync.title : next.vocalSwitchPending ? '正在切换演出音源' : '演出音源 · ' + volumePanel.title

    speaker.disabled=stageMute.disabled
    speaker.title=stageMute.checked?'取消静音':'歌曲静音'
    speaker.innerHTML=I(stageMute.checked?'mute':'sound',17)
  }

  return { render, feedback, manualActor:()=>manualEndingActor, endingBound, switchEndingSinger }
}
