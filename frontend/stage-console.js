import { initSubtitleStyle } from './subtitle-style.js'
import { createTrackInspector } from "./track-inspector.js"
import { enhanceSelects } from "./custom-select.js"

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

const stageCharacters = {
  hski: '花海咲季', ttmr: '月村手毬', fktn: '藤田琴音', amao: '有村麻央',
  kcna: '仓本千奈', kllj: '葛城莉莉娅', ssmk: '紫云清夏', shro: '筱泽广',
  hume: '花海佑芽', jsna: '十王星南', hmsz: '秦谷美铃', atbm: '雨夜燕',
  hrnm: '姬崎莉波', hkne: '冰渡香名江', krnh: '贺阳燐羽', nasr: '老师（nasr）',
}

const byId = id => document.getElementById(id)

function makeAccordion(id, title, defaultOpen, pills = []) {
  const wrap = document.createElement('section')
  wrap.className = defaultOpen ? 'accordion open' : 'accordion'
  wrap.id = id
  const header = document.createElement('button')
  header.type = 'button'
  header.className = 'acc-header'
  const left = document.createElement('div')
  left.className = 'acc-left'
  const chevron = document.createElement('span')
  chevron.className = 'acc-chevron'
  chevron.textContent = '▶'
  const titleEl = document.createElement('span')
  titleEl.className = 'acc-title'
  titleEl.textContent = title
  left.append(chevron, titleEl)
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
  header.addEventListener('click', () => wrap.classList.toggle('open'))
  const body = document.createElement('div')
  body.className = 'acc-body'
  wrap.append(header, body)
  return { wrap, body, pillEls }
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

export function createStageConsole({ requestStage, applyMountStatus, changeStage, repairCurrentStage }) {
  const position = byId('transport-position')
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
  initSubtitleStyle(byId('stage-subtitle-style'), requestStage)
  const lyrics = byId('stage-subtitle-text')
  const lyricsJp = byId('stage-subtitle-jp')
  const lyricsZh = byId('stage-subtitle-zh')
  const unload = byId('console-unmount')
  const groupsHost = byId('console-groups')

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
  let wasMounted = false

  function feedback(message) {
    const element = byId('console-feedback')
    element.hidden = !message
    element.textContent = message
  }

  function command(method, params) {
    if (changing || !snapshot?.activeStageId) return
    const stageId = snapshot.activeStageId
    ++operating
    commands = commands.then(async () => {
      if (changing || snapshot.activeStageId !== stageId) return
      feedback('')
      try {
        const next = await requestStage(method, params)
        if (!changing && snapshot.activeStageId === stageId) applyMountStatus(next)
      } catch (error) {
        feedback(error.message)
      }
    }).finally(() => { --operating })
  }

  function transport(operation, fields) {
    if (!snapshot) return
    void command(snapshot.meni ? 'stage.meni.transport' : 'stage.native.transport', { operation, ...fields })
  }

  function settings(key, value, track) {
    void command('stage.console.settings', { key, value, ...(track === undefined ? {} : { track }) })
  }

  const STAGE_ICON_SVG = `<svg width="22" height="22" viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><polygon points="4.5,3.5 14.5,17.5 8.5,18.2 3.5,4.5" fill="url(#stageBeamL)"/><polygon points="19.5,3.5 9.5,17.5 15.5,18.2 20.5,4.5" fill="url(#stageBeamR)"/><circle cx="4.5" cy="3.8" r="1.35" fill="#93c5fd"/><circle cx="19.5" cy="3.8" r="1.35" fill="#d8b4fe"/><path d="M12 5.4L13.35 8.85L16.8 10.2L13.35 11.55L12 15L10.65 11.55L7.2 10.2L10.65 8.85L12 5.4Z" fill="url(#stageStar)"/><path d="M2.8 19.2C5.8 17.2 8.9 16.3 12 16.3C15.1 16.3 18.2 17.2 21.2 19.2" stroke="url(#stageArc)" stroke-width="2.1" stroke-linecap="round"/><ellipse cx="12" cy="19.8" rx="6.2" ry="1.2" fill="url(#stageArc)" opacity="0.32"/></svg>`

  // =========================================================================
  // 1. 演出与站位（接入后默认展开，未接入时收纳）
  // =========================================================================
  const accCast = makeAccordion('stage-performance', '演出与站位', false, [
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
  const slotBoxes = ['角色位 1', '角色位 2', '角色位 3'].map((name, slot) => {
    const box = document.createElement('div')
    box.className = 'sub-box'
    box.hidden = slot !== 0

    const topGrid = document.createElement('div')
    topGrid.className = 'grid-2'

    const actorField = document.createElement('label')
    actorField.className = 'field-stack'
    const select = document.createElement('select')
    select.id = `performance-actor-${slot}`
    select.addEventListener('change', () => {
      const actor = Number(select.value)
      const boundActor = snapshot?.presetCast?.[slot] ?? 0
      select.value = String(boundActor)
      if (actor !== boundActor) void command('stage.performance.set', { target: 'actor', slot, actor })
    })
    actorField.append('绑定摄影角色', select)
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
    topGrid.append(faceLabel)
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
    const hideUnbound = makeSwitch(switches, `performance-hide-unbound-${slot}`, '隐藏未接管角色',
      enabled => void command('stage.performance.set', { target: 'hideUnboundActors', enabled }))
    hideUnbound.checked = true
    const digitalEffect = slot === 1 ? makeSwitch(switches, 'performance-virtual-actor-effect', '数码特效',
      checked => void command('stage.performance.set', { target: 'virtualActorEffect', slot, enabled: checked })) : null
    if (digitalEffect) digitalEffect.closest('label').hidden = true
    const reset = document.createElement('button')
    reset.className = 'btn btn-outline btn-sm'
    reset.type = 'button'
    reset.textContent = '还原原站位'
    reset.addEventListener('click', () => send({ reset: true }))
    row.append(reset)
    placement.append(row)

    const reason = document.createElement('small')
    reason.className = 'muted'
    placement.append(reason)

    const fields = document.createElement('div')
    fields.className = 'grid-4'
    const inputs = [['x', 'X 左右 (m)'], ['y', 'Y 高度 (m)'], ['z', 'Z 前后 (m)'], ['yaw', '转向 (°)']].map(([key, title]) => {
      const field = document.createElement('label')
      field.className = 'field-stack'
      const input = document.createElement('input')
      input.type = 'number'
      input.id = `performance-placement-${slot}-${key}`
      input.min = key === 'yaw' ? '-360' : '-100'
      input.max = key === 'yaw' ? '360' : '100'
      input.step = key === 'yaw' ? '1' : '0.05'
      input.addEventListener('change', () => {
        if (Number.isFinite(input.valueAsNumber)) send({ [key]: input.valueAsNumber })
      })
      field.append(title, input)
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

  actorFine.append(fineGrid)
  slotBoxes[0].append(actorFine)

  function renderFineTuning() {
    const info = snapshot?.actorFineTuning?.[activeSlot]
    const hasActor = Boolean(snapshot?.presetCast?.[activeSlot])
    actorFine.hidden = !hasActor || !info
    actorFineSummary.textContent = `角色位 ${activeSlot + 1} · 人物表现微调`
    const proportion = info?.proportion
    propWrap.hidden = !proportion
    actorProportion.disabled = changing || !hasActor || !proportion
    actorProportion.checked = Boolean(proportion?.enabled)
    actorProportionStatus.textContent = proportion
      ? proportion.active ? `×${proportion.factor.toFixed(3)}` : '未应用'
      : ''
    freezeHead.disabled = stagePupils.disabled = changing || !hasActor || !info
    freezeHead.checked = Boolean(info?.freezePausedHead)
    stagePupils.checked = Boolean(info?.stagePupils)
    actorSweat.closest('label').hidden = !info?.actorSweatReady
    actorSweat.disabled = changing || !hasActor || !info?.actorSweatReady
    actorSweat.checked = Boolean(info?.actorSweatEnabled)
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

  const accHif = makeAccordion('hif-actor-track', '角色动作轨', true, [])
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

  const accVenue = makeAccordion('standalone-venue-marks', '摄影站位', true, [])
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
  const accCamera = makeAccordion('acc-camera', '镜头与光学', false, [
    { id: 'sum-cam', text: '预设镜头', on: false },
  ])

  const camTop = document.createElement('div')
  camTop.className = 'toolbar-row'
  const presetCamera = makeSwitch(camTop, 'performance-camera', '使用场景预设镜头',
    enabled => void command('stage.performance.set', { target: 'camera', enabled }))
  presetCamera.title = '开启时让 Stage 接管镜头。若镜头已交给 Motion，再开启即可取回。'

  accCamera.body.append(camTop)

  const camOptBox = document.createElement('div')
  camOptBox.className = 'sub-box'
  const camOptGrid = document.createElement('div')
  camOptGrid.className = 'grid-2'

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
  camOptGrid.append(heightWrap)

  const liveDepth = makeSwitch(camOptGrid, 'performance-camera-live-depth', '使用原 Live 景深',
    enabled => void command('stage.performance.set', { target: 'cameraDepth', enabled }))
  liveDepth.title = '关闭时停用舞台景深，保留摄影原有的对焦设置。'

  const liveZoom = makeSwitch(camOptGrid, 'performance-camera-live-zoom', '使用原 Live 镜头倍率',
    enabled => void command('stage.performance.set', { target: 'cameraZoom', enabled }))
  liveZoom.title = '开启时保留原 Live 的横向取景，摄影画幅在上下扩展。'

  const letterbox = makeSwitch(camOptGrid, 'performance-camera-letterbox', '显示上下黑边 (Letterbox)',
    enabled => void command('stage.performance.set', { target: 'cameraLetterbox', enabled }))
  letterbox.title = '使用原 Live 的宽幅显示区域。'

  camOptBox.append(camOptGrid)
  accCamera.body.append(camOptBox)

  const isolateColliders = makeSwitch(accCamera.body, 'performance-isolate-colliders', '隔离原摄影背景碰撞',
    enabled => settings('suppressOriginalColliders', enabled), true)

  groupsHost.append(accCamera.wrap)

  // =========================================================================
  // 3. 灯光与舞台环境（默认折叠）
  // =========================================================================
  const accLighting = makeAccordion('acc-lighting', '灯光与舞台环境', false, [
    { id: 'sum-lights', text: '灯光组', on: true },
    { id: 'sum-tracks', text: '原生轨道', on: false },
  ])

  const conflictBox = document.createElement('div')
  conflictBox.className = 'sub-box'
  const conflictLabel = document.createElement('div')
  conflictLabel.className = 'sub-label'
  conflictLabel.textContent = '光影冲突处理'
  const conflictGrid = document.createElement('div')
  conflictGrid.className = 'grid-2'
  conflictBox.append(conflictLabel)
  const preservePhotography = makeSwitch(conflictBox, 'preserve-photography', '屏蔽导入舞台自带的灯效',
    checked => settings('preservePhotography', checked))
  const suppressOriginalEnv = makeSwitch(conflictGrid, 'suppress-original-environment', '屏蔽原摄影场景的外部光（对场景）',
    checked => settings('suppressOriginalEnvironment', checked))
  const suppressOriginalActorLighting = makeSwitch(conflictGrid, 'suppress-original-actor-lighting',
    '屏蔽原摄影场景的外部光（对人物）', checked => settings('suppressOriginalActorLighting', checked))
  suppressOriginalEnv.checked = true
  suppressOriginalActorLighting.checked = true
  conflictBox.append(conflictGrid)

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
  groupsHost.append(accLighting.wrap)

  // =========================================================================
  // 4. 音频（默认折叠）
  // =========================================================================
  const accAudio = makeAccordion('stage-audio', '音频', false, [
    { id: 'sum-vol', text: '音量 100%', on: true },
  ])

  const audioStatus = document.createElement('p')
  audioStatus.className = 'muted'
  audioStatus.textContent = '当前舞台未提供由 Stage 控制的歌曲音源'
  accAudio.body.append(audioStatus)

  const vocalRow = document.createElement('div')
  vocalRow.className = 'grid-2'
  const vocalField = document.createElement('label')
  vocalField.className = 'field-stack'
  const vocalVersion = document.createElement('select')
  vocalVersion.id = 'performance-vocal-version'
  vocalVersion.addEventListener('change', () => void command('stage.performance.set',
    { target: 'vocalVersion', version: vocalVersion.value }))
  vocalField.append('演出音源版本', vocalVersion)
  vocalRow.append(vocalField)

  const autoVocalWrap = document.createElement('div')
  autoVocalWrap.style.display = 'flex'
  autoVocalWrap.style.alignItems = 'flex-end'
  autoVocalWrap.style.paddingBottom = '4px'
  const autoVocalActor = makeSwitch(autoVocalWrap, 'performance-auto-vocal-actor', '选人时自动切换音源',
    enabled => void command('stage.performance.set', { target: 'autoVocalActor', enabled }))
  vocalRow.append(autoVocalWrap)
  accAudio.body.append(vocalRow)

  const volBox = document.createElement('div')
  volBox.className = 'sub-box'
  const volRow = document.createElement('div')
  volRow.className = 'transport-row'
  const stageMute = makeSwitch(volRow, 'stage-mute', '歌曲静音', checked => settings('mute', checked))
  const stageVolume = document.createElement('input')
  stageVolume.id = 'stage-volume'
  stageVolume.type = 'range'
  stageVolume.className = 'timeline-range'
  stageVolume.min = '0'
  stageVolume.max = '100'
  stageVolume.step = '1'
  stageVolume.value = '100'
  stageVolume.disabled = true
  stageVolume.addEventListener('change', () => settings('volume', stageVolume.valueAsNumber / 100))
  const volLabel = document.createElement('span')
  volLabel.className = 'mono'
  volLabel.textContent = '100%'
  stageVolume.addEventListener('input', () => { volLabel.textContent = `${stageVolume.value}%` })
  volRow.append(stageVolume, volLabel)
  volBox.append(volRow)
  accAudio.body.append(volBox)
  groupsHost.append(accAudio.wrap)

  // =========================================================================
  // 5. 高级 · 原生轨道检查器（默认折叠）
  // =========================================================================
  const accInspector = makeAccordion('acc-inspector', '高级 · 原生轨道检查器', false, [
    { id: 'sum-inspector', text: '原生轨道', on: false },
  ])
  groupsHost.append(accInspector.wrap)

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

  position.addEventListener('pointerdown', () => { dragging = true })
  for (const event of ['pointerup', 'pointercancel', 'blur']) {
    position.addEventListener(event, () => { dragging = false })
  }
  position.addEventListener('change', () => {
    dragging = false
    transport('seek', { seconds: position.valueAsNumber })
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

  function toggleDock() {
    if (!snapshot || snapshot.mountStatus !== 1) return
    const dock = byId('console-dock')
    const btn = byId('dock-toggle')
    if (!dock) return
    const collapsed = dock.classList.toggle('collapsed')
    if (btn) btn.setAttribute('aria-expanded', String(!collapsed))
  }
  byId('dock-toggle')?.addEventListener('click', toggleDock)

  const download = byId('stage-download')
  download?.addEventListener('cancel', event => event.preventDefault())

  function render(next, catalogItem, busy, versions = []) {
    snapshot = next
    const downloadPercent = next.downloadPercent
    if (download && Number.isInteger(downloadPercent) && downloadPercent >= 0) {
      const meter = byId('stage-download-progress')
      if (downloadPercent === 0) meter.removeAttribute('value')
      else meter.value = downloadPercent
      byId('stage-download-percent').textContent = downloadPercent > 0 ? `${downloadPercent}%` : ''
      if (!download.open) download.showModal()
    } else if (download?.open) {
      download.close()
    }
    changing = busy || next.mountStatus === 2
    const mounted = next.mountStatus === 1
    const native = mounted && next.sourceKind === 1
    const hifStage = native && (Boolean(next.hifActor?.ready) ||
      next.activeStageId === 'env_3d_live_hifstage-00-00-noon')
    const endingStage = native && catalogItem?.category === '结局舞台'
    const standalone = native && (hifStage || endingStage || catalogItem?.category === '独立舞台')
    const roar = native && Boolean(next.nativeTimeline)
    const meni = mounted && next.sourceKind === 2 && Boolean(next.meni)
    const timeline = (roar || meni) && next.duration > 0
    const locked = changing

    inspector.render(next, roar && timeline, locked)
    accInspector.wrap.hidden = mounted ? !(roar && timeline) : false

    const name = native ? (catalogItem?.musicTitle ? `${catalogItem.musicTitle} · ${catalogItem.displayName}` : (catalogItem?.displayName ?? next.activeStageId)) :
      meni ? 'Meni Shuki Rush' : next.activeStageId?.replace(/\.(bundle|unity3d)$/i, '')
    const stageName = byId('console-stage-name')
    const stageTitle = mounted ? (name ?? '') :
      changing ? '正在切换舞台' : next.mountStatus === -1 ? '舞台接入失败' : '未接入舞台'
    if (stageName.textContent !== stageTitle) stageName.textContent = stageTitle
    byId('console-stage-source').textContent = mounted
      ? [endingStage ? '结局舞台' : standalone ? '独立舞台' : native ? '内部舞台' : '外部舞台', next.activeStageId || '', timeline ? '' : standalone ? '原生舞台环境' : '场景已接入，暂无时间轴'].filter(Boolean).join(' · ')
      : '从舞台库选择舞台并接入摄影。'

    const thumb = byId('console-thumb')
    if (thumb) {
      if (native && catalogItem?.id) {
        const vocalCh = vocalCoverCharacter(next.performanceVersion, next.performanceSinger)
        thumb.textContent = ''
        thumb.style.backgroundImage = vocalCh
          ? `url('./covers/${catalogItem.id}_${vocalCh}_jacket.webp'), url('./covers/${catalogItem.id}_jacket.webp'), linear-gradient(135deg, #3b82f6, #8b5cf6)`
          : `url('./covers/${catalogItem.id}_jacket.webp'), linear-gradient(135deg, #3b82f6, #8b5cf6)`
      } else if (mounted) {
        thumb.style.backgroundImage = ''
        thumb.textContent = (catalogItem?.musicTitle || name || '').slice(0, 2)
      } else {
        thumb.style.backgroundImage = ''
        thumb.innerHTML = STAGE_ICON_SVG
      }
    }

    unload.disabled = changing || !mounted
    byId('stage-transport').hidden = !timeline
    const dock = byId('console-dock')
    const dockBtn = byId('dock-toggle')
    if (dock) dock.classList.toggle('dock-disabled', !mounted)
    if (dockBtn) dockBtn.disabled = !mounted
    if (!mounted) {
      if (dock) dock.classList.remove('collapsed')
      if (dockBtn) dockBtn.setAttribute('aria-expanded', 'true')
      for (const acc of [accCast, accCamera, accLighting, accAudio, accInspector]) {
        acc.wrap.classList.remove('open')
      }
      wasMounted = false
    } else if (!wasMounted) {
      accCast.wrap.classList.add('open')
      accCamera.wrap.classList.add('open')
      accLighting.wrap.classList.add('open')
      accAudio.wrap.classList.add('open')
      wasMounted = true
    }
    accCast.wrap.hidden = standalone
    accCamera.wrap.hidden = hifStage || (standalone && !next.cameraPresetReady)
    accAudio.wrap.hidden = standalone && !next.venueAudio
    groupsHost.classList.toggle('console-idle', !mounted)

    const roster = next.performers ?? []
    const currentCast = next.presetCast ?? [0, 0]
    const selectedCount = currentCast.filter(Boolean).length
    renderHifActor(next, hifStage, roster, currentCast[0])
    renderVenueMarks(next, standalone && !hifStage, roster, currentCast)
    if (!mounted) {
      autoFilledStage = ''
    } else if (!standalone && !changing && next.activeStageId && autoFilledStage !== next.activeStageId && roster.length > 0) {
      const anySlotReady = cast.some((_, slot) => next.performanceActorSlots?.[slot] ?? (slot < 2 && next.actorPresetReady))
      if (anySlotReady) {
        autoFilledStage = next.activeStageId
        if (selectedCount === 0) triggerAutoFill(next)
      }
    }
    const sumCast = byId('sum-cast')
    if (sumCast) {
      sumCast.textContent = selectedCount ? `已选 ${selectedCount} 人` : '未选角色'
      sumCast.classList.toggle('on', selectedCount > 0)
    }

    const optionsKey = JSON.stringify([roster, currentCast])
    if (actorOptions !== optionsKey) {
      actorOptions = optionsKey
      cast.forEach((select, slot) => {
        select.replaceChildren(new Option('不使用动作预设', '0'))
        for (const actor of roster) {
          const occupiedSlot = currentCast.indexOf(actor.id)
          const label = actor.label ? `${actor.label} (${actor.id})` : `摄影角色 ${actor.id}`
          const option = new Option(label, String(actor.id))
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
          : vocal ? `跟随音源（${stageCharacters[vocal] ?? vocal}）` : '自动匹配摄影角色'
        select.replaceChildren(new Option(automatic, 'auto'), new Option('沿用该角色位原版表情', 'none'),
          ...choices.map(code => new Option(stageCharacters[code] ?? code, code)))
      }
      select.value = data?.selected ?? 'auto'
    })
    placements.forEach(({ follow: followLayout, hideUnbound, reset, fields, digitalEffect, reason, inputs }, slot) => {
      const info = next.performancePlacements?.[slot]
      const selected = Boolean(currentCast[slot])
      const editPlacement = selected && !changing && Boolean(info?.ready)
      fields.hidden = !selected
      reason.hidden = !selected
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
        !info.hasLayout ? '此角色位可按摄影原位置微调。' :
        catalogItem?.musicTitle === 'Roar' && slot === 1 && followLayout.checked
          ? '《Roar》的角色位 2 开场在舞台下方，会随原站位轴出现。' : ''
      for (const [key, input] of inputs) {
        input.disabled = !editPlacement
        if (document.activeElement !== input) input.value = String(Number((info?.[key] ?? 0).toFixed(2)))
      }
    })

    // Audio & vocal
    vocalRow.hidden = !roar || next.autoVocalActor === undefined
    const versionSignature = JSON.stringify(versions)
    if (vocalVersion.dataset.choices !== versionSignature) {
      vocalVersion.dataset.choices = versionSignature
      vocalVersion.replaceChildren(...(versions.length ? versions : [{ id: '', label: '自动匹配人物音源' }])
        .map(({ id, label }) => new Option(id === '' ? '自动匹配人物音源' : label, id)))
    }
    vocalVersion.value = next.performanceVersion ?? ''
    vocalVersion.disabled = changing || !next.audioReady || versions.length < 2
    autoVocalActor.checked = next.autoVocalActor !== false
    autoVocalActor.disabled = changing || !next.actorPresetReady

    renderFineTuning()

    // Camera & Optics
    presetCamera.disabled = changing || !next.cameraPresetReady || Boolean(next.presetCameraSuspended)
    presetCamera.checked = mounted && Boolean(next.presetCameraRequested)
    nativeCameraHeight.disabled = changing || !next.cameraPresetReady
    nativeCameraHeight.checked = next.nativeCameraHeightEnabled === true
    const cameraSamples = next.cameraHeightPoseSamples
    const cameraDeltaY = (cameraSamples?.selected?.position?.[1] - cameraSamples?.authored?.position?.[1]) * 100
    nativeCameraHeightStatus.textContent = cameraSamples?.nativeHeightSource === 'source'
      ? (cameraSamples.nativeHeightApplied && Number.isFinite(cameraDeltaY) ? `ΔY ${cameraDeltaY.toFixed(1)} cm` : '未应用')
      : ''
    nativeCameraHeightStatus.hidden = !nativeCameraHeightStatus.textContent
    liveZoom.disabled = changing || !next.cameraPresetReady
    liveZoom.checked = next.presetCameraUseLiveZoom !== false
    liveDepth.disabled = changing || !next.cameraPresetReady
    liveDepth.checked = next.presetCameraUseLiveDepth !== false
    letterbox.disabled = changing || !next.cameraPresetReady
    letterbox.checked = Boolean(next.presetCameraLetterboxRequested)
    isolateColliders.disabled = changing || !next.originalBackgroundCollidersReady
    isolateColliders.checked = mounted && Boolean(next.suppressOriginalColliders)

    const sumCam = byId('sum-cam')
    if (sumCam) {
      sumCam.textContent = presetCamera.checked ? '预设镜头 · 随出画' : '预设镜头已关'
      sumCam.classList.toggle('on', presetCamera.checked)
    }

    presetStatus.textContent = next.performanceError ||
      (next.presetActorsActive || next.presetCameraActive ? '已接管的预设跟随舞台时间轴' :
        next.actorPresetReady || next.cameraPresetReady ? '从当前摄影角色中选人，动作和镜头可分别启用。' :
        '当前舞台没有可用的演出动作或镜头预设。')

    repairPreset.hidden = !mounted || next.sourceKind !== 1 ||
      next.performanceError !== '演出预设加载失败。舞台场景仍可用。'
    repairPreset.disabled = changing || repairingPreset

    // Transport
    byId('transport-loop-row').hidden = !roar || next.loop === undefined
    loop.checked = Boolean(next.loop)
    loop.disabled = changing
    position.disabled = play.disabled = locked
    if (prevFrame) prevFrame.disabled = locked
    if (nextFrame) nextFrame.disabled = locked
    position.max = String(next.duration || 0)
    if (!dragging) position.value = String(next.time || 0)
    byId('transport-time').textContent = `${Number(position.value).toFixed(2)} / ${Number(next.duration).toFixed(1)} 秒`
    if (fpsCam) fpsCam.textContent = formatFps(next.cameraFrameRate)
    if (fpsLiveLabel) fpsLiveLabel.textContent = next.liveFrameRateRendered ? 'Live 出画' : 'Live 更新'
    if (fpsLive) fpsLive.textContent = formatFps(next.liveFrameRate)
    play.textContent = next.playing ? '⏸ 暂停舞台' :
      next.finalFrameHeld ? '▶ 从头播放' : '▶ 播放舞台'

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
    const sumLights = byId('sum-lights')
    if (sumLights) {
      sumLights.textContent = availLights ? `${onLights}/${availLights} 灯组开启` : '灯光组'
      sumLights.classList.toggle('on', onLights > 0)
    }

    preservePhotography.disabled = changing || !mounted || !next.photographyLightingReady
    preservePhotography.checked = mounted && Boolean(next.preservePhotography)
    suppressOriginalEnv.disabled = changing || !mounted || !next.originalEnvironmentLightingReady
    suppressOriginalEnv.checked = next.suppressOriginalEnvironment ?? true
    suppressOriginalActorLighting.disabled = changing || !mounted || !next.originalActorLightingReady
    suppressOriginalActorLighting.checked = next.suppressOriginalActorLighting ?? true

    // Subtitles & Volume
    const subRow = byId('transport-subtitles-row')
    if (subRow) subRow.hidden = !next.subtitlesReady
    if (stageSubtitles) {
      stageSubtitles.disabled = changing || !mounted || !next.subtitlesReady
      stageSubtitles.checked = Boolean(next.subtitlesEnabled)
    }
    if (subtitleOverlayRow && subtitleOverlay) {
      subtitleOverlayRow.hidden = !mounted || !next.subtitlesReady || !next.subtitlesEnabled
      subtitleOverlay.disabled = changing || subtitleOverlayRow.hidden
      subtitleOverlay.checked = Boolean(next.subtitleOverlayEnabled)
    }
    if (lyrics && lyricsJp && lyricsZh) {
      const rawJp = (next.currentSubtitle || '').trim()
      lyricsJp.textContent = rawJp || '…'
      const zh = rawJp ? (lyricsDict[rawJp] || '') : ''
      lyricsZh.textContent = zh || '无台词'
      lyricsZh.classList.toggle('empty', !zh)
      lyrics.hidden = !next.subtitlesReady || !next.subtitlesEnabled
    }

    stageMute.disabled = stageVolume.disabled = changing || !roar || !next.audioReady
    stageMute.checked = roar && Boolean(next.muted)
    const volPct = Math.round(100 * (next.volume ?? 1))
    if (document.activeElement !== stageVolume) {
      stageVolume.value = String(volPct)
      volLabel.textContent = `${volPct}%`
    }
    const sumVol = byId('sum-vol')
    if (sumVol) {
      sumVol.textContent = stageMute.checked ? '已静音' : `音量 ${volPct}%`
      sumVol.classList.toggle('on', !stageMute.checked && roar && Boolean(next.audioReady))
    }
    audioStatus.textContent = roar
      ? next.audioReady ? (next.venueAudio ? '原版音源与舞台效果同步。' : '演出音源与舞台进度同步。')
        : (next.venueAudio ? '正在准备舞台音源。' : '当前舞台没有可播放的配套音源。')
      : '当前舞台未提供由 Stage 控制的歌曲音源'

    enhanceSelects(groupsHost)
  }

  return { render, feedback }
}
