import { loadTrackCatalog } from './track-catalog.js'
const categories = {
  direct: '有专属控制', group: '随组控制', readonly: '随原轴运行或仅供查看',
  empty: '没有可控内容', unavailable: '尚未接入',
}
const sourceState = { enabled: '原轨已启用', disabled: '原 Director 停用', removed: '未进入运行图' }

function add(parent, tag, text) {
  const node = document.createElement(tag)
  if (text !== undefined) node.textContent = text
  parent.append(node)
  return node
}

function selectOption(parent, value, title) {
  const option = add(parent, 'option', title)
  option.value = value
}

const formatTime = seconds => Number(seconds).toFixed(3) + ' 秒'
const sweatSlotIndex = row => Number(row.target?.match(/^VirtualActor_0([0-2])$/)?.[1])
const trackTitle = row => row.control === 'sweat' ?
  row.path.join(' / ') + ' · 出汗曲线 · 角色 ' + (sweatSlotIndex(row) + 1) : row.path.join(' / ')

function sampleSweat(curve, seconds) {
  const time = Math.max(curve[0][0], Math.min(seconds, curve.at(-1)[0]))
  const [start, a, b, c, weight] = curve.findLast(([keyTime]) => keyTime <= time)
  const dt = time - start
  return ((a * dt + b) * dt + c) * dt + weight
}

export function createTrackInspector({ seek, settings, setSweat }) {
  const controlsGroup = document.getElementById('console-groups')
  const card = document.createElement('section')
  controlsGroup.before(card)
  card.id = 'stage-track-inspector'
  card.className = 'panel-card'
  card.hidden = true
  add(card, 'h2', '原生轨道')
  const coverage = add(card, 'p')
  coverage.id = 'track-coverage'
  const queryRow = add(card, 'div')
  queryRow.className = 'track-query'
  const search = add(queryRow, 'input')
  search.type = 'search'
  search.placeholder = '搜索轨道、类型、绑定或编号'
  search.setAttribute('aria-label', search.placeholder)
  const directory = add(queryRow, 'select')
  directory.setAttribute('aria-label', '原生时间轴')
  const category = add(queryRow, 'select')
  category.id = 'track-category'
  category.setAttribute('aria-label', '控制方式')
  selectOption(category, '', '全部控制方式')
  for (const [key, value] of Object.entries(categories)) selectOption(category, key, value)

  const columns = add(card, 'div')
  columns.className = 'track-columns'
  const list = add(columns, 'div')
  list.className = 'track-list'
  const detail = add(columns, 'div')
  detail.className = 'track-detail'
  const name = add(detail, 'h3')
  const info = add(detail, 'p')
  const action = add(detail, 'button')
  action.type = 'button'
  action.className = 'btn btn-outline'
  action.id = 'track-detail-control'
  const runtime = add(detail, 'p')
  runtime.id = 'track-runtime-status'
  const runTime = add(detail, 'p')
  const strip = add(detail, 'div')
  strip.className = 'track-strip'
  strip.setAttribute('aria-hidden', 'true')
  const plot = add(detail, 'canvas')
  plot.width = 960
  plot.height = 64
  plot.style.width = '100%'
  plot.style.display = 'block'
  plot.setAttribute('aria-label', '出汗权重随演出时间变化')
  const slider = add(detail, 'input')
  slider.type = 'range'
  slider.min = '0'
  slider.step = '0.001'
  slider.className = 'timeline-range'
  slider.id = 'track-detail-position'
  slider.setAttribute('aria-label', '所选轨道的演出进度')
  const cue = add(detail, 'p')
  cue.id = 'track-current-cue'
  const keyframes = add(detail, 'details')
  const keySummary = add(keyframes, 'summary')
  const keyList = add(keyframes, 'ul')

  let stageId = ''
  let rows = []
  let selected
  let snapshot
  let locked
  let preview

  function jumpToControl(id) {
    const control = document.getElementById(id)
    if (!control) return
    const section = control.closest('.accordion')
    if (section && !section.classList.contains('open')) {
      section.querySelector('.acc-header').click()
      // Resolve the destination before centering a control in a collapsed section.
      section.querySelector('.acc-reveal').getAnimations().forEach(animation => animation.finish())
    }
    control.scrollIntoView?.({ block: 'center' })
    control.focus()
  }

  const isGobo02 = row => stageId === 'env_3d_live_hski004-00-noon' &&
    row.path[0] === 'Gobo' && row.path[1] === 'Gobo_02' &&
    (row.path.length === 2 || row.path.length === 3 && row.path[2] === 'Animation Track')

  function updateStatus() {
    if (!selected || !snapshot) return
    const t = Math.min(preview ?? snapshot.time, snapshot.duration)
    const bit = selected.group === null ? 0 : 1 << selected.group
    const groupAvailable = Boolean(snapshot.availableStageTracks & bit)
    const groupEnabled = Boolean(snapshot.enabledTracks & bit)
    const groupBlocked = Boolean((snapshot.suppressedTracks | snapshot.failedStageTracks) & bit)
    const sweatSlot = sweatSlotIndex(selected)
    const sweat = snapshot.actorFineTuning?.[sweatSlot]
    const controls = {
      camera: ['镜头控制', 'performance-camera', snapshot.cameraPresetReady],
      audio: ['音频控制', 'stage-mute', snapshot.audioReady],
      actor: ['角色与站位', 'performance-actor-' + (Number(selected.path.at(-1)?.match(/^Actor_(\d+)$/)?.[1]) || 0), snapshot.actorPresetReady],
      sweat: [sweat?.actorSweatEnabled ? '关闭出汗曲线' : '开启出汗曲线', null, sweat?.actorSweatReady],
      subtitles: ['歌词控制', 'stage-subtitles', snapshot.subtitlesReady],
    }
    const direct = controls[selected.control]
    action.hidden = !direct && !bit
    action.disabled = locked || (direct ? !direct[2] : !groupAvailable || groupBlocked)
    action.textContent = direct ? direct[0] : groupEnabled ? '关闭所属组' : '启用所属组'
    action.onclick = () => {
      if (isGobo02(selected)) settings('gobo02Track', !snapshot.gobo02TrackEnabled)
      else if (selected.control === 'sweat') setSweat(sweatSlot, !sweat.actorSweatEnabled)
      else if (direct) jumpToControl(direct[1])
      else if (bit) settings('track', !groupEnabled, selected.group)
    }
    runtime.textContent = bit
      ? groupBlocked ? '所属组被屏蔽或求值失败' : !groupAvailable ? '当前会话未绑定所属组'
        : groupEnabled ? '所属组已开启' : '所属组已关闭'
      : direct && !direct[2] ? '当前会话的控制尚未绑定' : ''
    if (isGobo02(selected)) {
      action.hidden = false
      action.disabled = locked || !snapshot.gobo02TrackAvailable
      action.textContent = snapshot.gobo02TrackEnabled ? '关闭 Gobo_02 子轨' : '启用 Gobo_02 子轨'
      runtime.textContent = !snapshot.gobo02TrackAvailable ? '当前会话未绑定 Gobo_02 子轨' :
        !snapshot.gobo02TrackEnabled ? 'Gobo_02 已关闭 · 接入本曲时默认关闭' :
        !(snapshot.enabledTracks & (1 << 4)) ? 'Gobo_02 已启用 · 所属组已关闭' :
        snapshot.goboActorRangeGuardSuppressed ? 'Gobo_02 已启用 · 人物在照射范围外' : 'Gobo_02 已启用'
    }
    if (selected.path.at(-1) === 'Actor_00' && snapshot.actorPropsFailed > 0) {
      runtime.textContent = '角色动作可选择 · 道具绑定失败 ' + snapshot.actorPropsFailed + ' 个'
    }
    if (selected.path.includes('CRI')) {
      const movie = snapshot.backgroundMovies?.[snapshot.backgroundActivePlayer]
      if (movie) runtime.textContent += ' · ' + movie.name +
        ' · 影片帧 ' + movie.frame + ' / 预期 ' + snapshot.backgroundExpectedFrame

      runtime.textContent += snapshot.backgroundCameraBound
        ? ' · 背景画布已绑定' : ' · 背景画布状态 ' + (snapshot.backgroundStatus || '未读回')
    }
    slider.max = String(snapshot.duration)
    slider.value = String(t)
    slider.disabled = locked || snapshot.duration <= 0
    runTime.textContent = formatTime(t) + ' / ' + formatTime(snapshot.duration)
    const clips = selected.clips.filter(([start, end]) => start <= t && t < end)
    if (selected.control === 'sweat') {
      const curve = selected.sweatCurve
      const lastKey = selected.keys.findLast(([start]) => start <= t)
      const authored = curve?.length ? '原曲权重 ' + sampleSweat(curve, t).toFixed(3) :
        lastKey ? '上一关键帧权重 ' + lastKey[1].toFixed(3) : '还未到首个关键帧'
      const observed = sweat?.actorSweatValue
      cue.textContent = authored + (preview !== undefined ? '' :
        !sweat?.actorSweatReady ? ' · 当前会话未绑定' : !sweat.actorSweatEnabled ? ' · 已关闭' :
        observed >= 0 ? ' · 角色读回 ' + observed.toFixed(3) : ' · 未读回角色权重')
    } else {
      cue.textContent = clips.length ? clips.map(([start, end, type]) => type + ' · ' + formatTime(start) + ' – ' + formatTime(end)).join(' / ')
        : selected.infiniteClip ? '原生无限动画' : selected.clips.length ? '当前时间没有片段' : ''
    }
  }

  function showTrack(row) {
    selected = row
    detail.hidden = false
    name.textContent = trackTitle(row)
    info.textContent = [categories[row.status], isGobo02(row) ? '' : sourceState[row.state], row.adapted ? '由 Stage 路由或采样' : '',
      row.target ? '绑定 ' + row.target : '',
      row.target !== row.installedTarget && row.installedTarget ? '实装绑定 ' + row.installedTarget : '', row.devices.length ? '设备 ' + row.devices.join('、') : '',
      row.type, 'PathID ' + row.id.split(':').at(-1)].filter(Boolean).join(' · ')
    strip.replaceChildren()
    keyList.replaceChildren()
    keyframes.open = row.keys.length > 0
    const duration = snapshot.duration || 1
    const curve = row.sweatCurve
    plot.style.display = curve?.length ? 'block' : 'none'
    if (curve?.length) {
      const context = plot.getContext('2d')
      context.clearRect(0, 0, plot.width, plot.height)
      context.strokeStyle = getComputedStyle(plot).color
      context.lineWidth = 2
      context.beginPath()
      // Include both sides of each authored key, even if a pulse is narrower than a pixel.
      const times = Array.from({ length: plot.width }, (_, x) => x * duration / (plot.width - 1))
      for (const [time] of curve) {
        if (time > 0 && time <= duration) times.push(Math.max(0, time - 1e-8), time)
      }
      for (const time of times.sort((a, b) => a - b)) {
        const weight = Math.min(1, Math.max(0, sampleSweat(curve, time)))
        context.lineTo(time * (plot.width - 1) / duration, 2 + (1 - weight) * (plot.height - 4))
      }
      context.stroke()
    }
    const item = (time, label, end = time) => {
      const mark = add(strip, 'span')
      mark.style.left = Math.min(100, time * 100 / duration) + '%'
      mark.style.width = Math.max(0.25, (end - time) * 100 / duration) + '%'
      const li = add(keyList, 'li')
      const jump = add(li, 'button', formatTime(time) + ' · ' + label)
      jump.type = 'button'
      jump.className = 'btn btn-outline'
      jump.onclick = () => { if (!locked) seek(time) }
    }
    for (const [start, end, type] of row.clips) item(start, type + ' 至 ' + formatTime(end), end)
    for (const [time, value] of row.keys) item(time, '出汗权重 ' + value.toFixed(2))
    for (const time of row.markers) item(time, '标记')
    keyframes.hidden = !keyList.childElementCount
    keySummary.textContent = row.keys.length ? '原始关键帧 · ' + row.keys.length : '片段与标记 · ' + keyList.childElementCount
    updateStatus()
  }

  function renderList() {
    const term = search.value.trim().toLowerCase()
    const filtered = rows.filter(row => (!directory.value || directory.value === row.path[0]) &&
      (!category.value || category.value === row.status) &&
      (!term || [row.id, trackTitle(row), row.target, row.type, ...row.devices].join(' ').toLowerCase().includes(term)))
    list.replaceChildren()
    const counts = rows.reduce((totals, row) => {
      totals[row.state] = (totals[row.state] || 0) + 1
      return totals
    }, {})
    coverage.textContent = rows.length + ' 条源轨 · 原轨启用 ' + (counts.enabled || 0) +
      ' · 原 Director 停用 ' + (counts.disabled || 0) + ' · 未进入运行图 ' +
      (counts.removed || 0) + ' · 当前筛选 ' + filtered.length + ' 条'
    if (!filtered.length) {
      detail.hidden = true
      selected = undefined
      return
    }
    const pick = filtered.includes(selected) ? selected : filtered[0]
    for (const row of filtered) {
      const button = add(list, 'button', trackTitle(row) + ' · ' + categories[row.status])
      button.type = 'button'
      button.className = 'track-list-row'
      button.dataset.trackId = row.id
      button.setAttribute('aria-pressed', String(row === pick))
      button.onclick = () => {
        list.querySelector('[aria-pressed="true"]')?.setAttribute('aria-pressed', 'false')
        button.setAttribute('aria-pressed', 'true')
        showTrack(row)
      }
    }
    showTrack(pick)
  }

  search.addEventListener('input', renderList)
  directory.addEventListener('change', renderList)
  category.addEventListener('change', renderList)
  slider.addEventListener('input', () => { preview = slider.valueAsNumber; updateStatus() })
  slider.addEventListener('change', () => { const time = slider.valueAsNumber; preview = undefined; seek(time) })

  let loading
  function open(id) {
    loading?.abort()
    loading = new AbortController()
    const { signal } = loading
    rows = []
    selected = undefined
    preview = undefined
    search.value = category.value = ''
    directory.replaceChildren()
    list.replaceChildren()
    detail.hidden = true
    if (!id) return
    coverage.textContent = '正在读取原生轨道'
    loadTrackCatalog(id, signal)
      .then(catalog => {
        if (signal.aborted || stageId !== id) return
        if (catalog.stage !== id || catalog.version !== 1 || !Array.isArray(catalog.tracks))
          throw new Error('轨道清单与当前舞台不匹配')
        rows = catalog.tracks.map(row => isGobo02(row) ? { ...row, status: 'direct' } : row)
        selectOption(directory, '', '全部时间轴')
        for (const group of new Set(rows.map(row => row.path[0]))) selectOption(directory, group, group)
        renderList()
      })
      .catch(error => { if (!signal.aborted && stageId === id) coverage.textContent = error.message })
  }

  return {
    render(next, show, disabled, timelineId) {
      snapshot = next
      locked = disabled
      card.hidden = !show
      const id = show ? (timelineId || next.activeStageId) : ''
      if (id !== stageId) { stageId = id; open(id) }
      updateStatus()
    },
  }
}
