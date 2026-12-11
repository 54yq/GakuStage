import { attachFreeCamera } from './free-camera.js'
import { createStageConsole, vocalCoverCharacter } from './stage-console.js'
import { enhanceSelects } from './custom-select.js'

const search = document.getElementById('stage-search')
const showAssetId = document.getElementById('stage-show-asset-id')
const locateActive = document.getElementById('stage-locate-active')
const muteSceneBgm = document.getElementById('stage-mute-scene-bgm')
const muteSceneBgmRow = document.getElementById('stage-mute-scene-bgm-row')
const list = document.getElementById('stage-list')
const description = document.getElementById('active-stage-desc')
const webview = window.chrome?.webview
const pending = new Map()
let nextId = 1_000_000
let stages = []
let available = null
let availabilityError = false
let availabilityRequest = null
let download = null
let category = 'ALL'
let activeStageId = ''
const selectedVersions = new Map()
const selectedCovers = new Map()
let performanceVersions = {}
let pendingStageId = ''
let busy = false
let statusPending = false
let generation = 0
let lastStatus = null

export function requestStage(method, params = {}, timeoutMs = 5000) {
  if (!webview) return Promise.reject(new Error('请在 GakuLoader 中打开面板。'))
  const id = nextId++
  return new Promise((resolve, reject) => {
    const timer = window.setTimeout(() => {
      pending.delete(id)
      reject(Object.assign(new Error('Stage 响应超时。'), { code: 'stage_response_timeout' }))
    }, timeoutMs)
    pending.set(id, { resolve, reject, timer })
    webview.postMessage({ v: 1, id, type: 'request', method, params })
  })
}

webview?.addEventListener('message', ({ data }) => {
  const waiter = data?.type === 'response' && pending.get(data.id)
  if (!waiter) return
  pending.delete(data.id)
  window.clearTimeout(waiter.timer)
  if (data.ok) waiter.resolve(data.result)
  else waiter.reject(new Error(data.error?.message || '舞台接入失败。'))
})

const stageConsole = createStageConsole({ requestStage, applyMountStatus, changeStage, repairCurrentStage })

function libraryFeedback(message) {
  description.hidden = !message
  description.textContent = message
}

const cacheRepair = document.getElementById('stage-cache-repair')
const cacheNotification = document.getElementById('stage-cache-report')
const cacheSummary = document.getElementById('stage-cache-summary')
const cacheActivity = document.getElementById('stage-cache-activity')
const cacheProgress = document.getElementById('stage-cache-progress')
const cachePercent = document.getElementById('stage-cache-percent')
const cacheLog = document.getElementById('stage-cache-details')
let cacheRepairRun = null
let mountNoticePhase = ''
let transfer = null

document.getElementById('stage-cache-close').addEventListener('click', () => {
  cacheNotification.hidden = true
})

function renderCacheNotice(summary, percent, activity = '', log = '', showProgress = true) {
  if (cacheSummary.textContent !== summary) cacheSummary.textContent = summary
  if (cacheActivity.textContent !== activity) cacheActivity.textContent = activity
  cacheActivity.hidden = !activity
  cacheProgress.parentElement.hidden = !showProgress
  if (percent === null) cacheProgress.removeAttribute('value')
  else cacheProgress.value = percent
  cachePercent.textContent = percent === null ? '' : percent + '%'

  cacheLog.hidden = !log
  if (cacheLog.textContent !== log) {
    const atEnd = cacheLog.scrollTop + cacheLog.clientHeight >= cacheLog.scrollHeight - 4
    cacheLog.textContent = log
    if (atEnd) cacheLog.scrollTop = cacheLog.scrollHeight
  }
}

function transferProgress(status, total, completed) {
  const { activity, current, receivedBytes = 0, currentSize = 0 } = status
  if (activity === 'importing') {
    transfer = null
    return { percent: null, detail: '下载已校验，正在写入 Octo：' + current }
  }
  if (activity !== 'downloading' || !currentSize) {
    transfer = null
    return { percent: null, detail: '' }
  }
  const now = Date.now()
  if (transfer?.name !== current || transfer.bytes !== receivedBytes)
    transfer = { name: current, bytes: receivedBytes, changedAt: now }
  if (!receivedBytes) return { percent: null, detail: '正在等待下载服务器：' + current }
  const unit = currentSize >= 1048576 ? 1048576 : 1024
  const bytes = `${(receivedBytes / unit).toFixed(2)} / ${(currentSize / unit).toFixed(2)} ${unit === 1024 ? 'KB' : 'MB'}`
  if (now - transfer.changedAt > 4000)
    return { percent: null, detail: '等待继续接收：' + current + '（' + bytes + '）' }
  const fraction = Math.min(1, receivedBytes / currentSize)
  return { percent: total ? Math.min(99, Math.floor((completed + fraction) * 100 / total)) : null,
    detail: '正在下载：' + current + '（' + bytes + '）' }
}

function cacheFileList(names, status = {}) {
  const completed = (status.repaired ?? 0) + (status.failed?.length ?? 0)
  const failed = new Set(status.failed)
  return names.map((name, index) => {
    const step = failed.has(name) ? '补齐失败' : index < completed ? '已补齐'
      : status.working && status.current === name ? '正在补齐' : '待补齐'
    return step + '  ' + name
  }).join('\n')
}

function renderCacheReport(status) {
  if (status.error) {
    renderCacheNotice(status.error, null, '', cacheFileList(status.missing, status), false)
  } else if (!status.working) {
    const summary = status.missing.length
      ? `已补齐 ${status.repaired} 项，失败 ${status.failed.length} 项。`
      : `已检查 ${status.checked} 项，游戏缓存完整。`
    renderCacheNotice(summary, null, '', cacheFileList(status.missing, status), false)
  } else if (status.phase === 'repair') {
    const completed = status.repaired + status.failed.length
    const progress = transferProgress(status, status.missing.length, completed)
    renderCacheNotice('检查到文件缺失，正在下载文件', progress.percent, progress.detail,
      cacheFileList(status.missing, status))
  } else {
    const detail = status.searching ? `正在搜索其他缓存目录，已扫描 ${status.scanned} 个条目`
      : status.current ? '正在校验：' + status.current : '正在读取依赖清单'
    renderCacheNotice(status.total ? `正在检查游戏缓存（${status.checked}/${status.total}）` : '正在检查游戏缓存',
      null, detail, '', false)
  }
}

function renderMountCacheNotice(snapshot) {
  if (snapshot.downloadPercent < 0) {
    if (mountNoticePhase) {
      mountNoticePhase = 'loading'
      renderCacheNotice('正在重新检查并载入舞台', null, '', cacheLog.textContent, false)
    }
    return
  }
  const status = snapshot.mountOctoRepair
  const downloading = status?.phase === 'repair'
  const phase = downloading ? 'downloading' : 'checking'
  if (mountNoticePhase !== phase) cacheNotification.hidden = false
  mountNoticePhase = phase
  const message = '舞台资源加载失败，正在尝试修复'
  if (!downloading) {
    const checked = status?.total ? `（${status.checked}/${status.total}）` : ''
    const detail = status?.searching ? `已扫描 ${status.scanned} 个缓存目录条目`
      : status?.current ? '正在校验：' + status.current : '正在读取全部舞台的缓存清单'
    renderCacheNotice(message, null, '检查全部舞台缓存' + checked + ' · ' + detail, '', false)
    return
  }
  const completed = status.repaired + status.failed.length
  const progress = transferProgress(status, status.missing.length, completed)
  const detail = progress.detail || `发现 ${status.missing.length} 份缺件，正在准备下载`
  renderCacheNotice(message, progress.percent, detail, cacheFileList(status.missing, status))
}

function checkAndRepairGameCache() {
  cacheNotification.hidden = false
  if (cacheRepairRun) return cacheRepairRun
  cacheRepair.disabled = true
  const initial = { working: true, checked: 0, total: 0, repaired: 0, missing: [], failed: [] }
  renderCacheReport(initial)
  cacheRepairRun = (async () => {
    let status = await requestStage('stage.cache.repair')
    while (status.working) {
      renderCacheReport(status)
      await new Promise(resolve => window.setTimeout(resolve, 400))
      status = await requestStage('stage.cache.status')
    }
    renderCacheReport(status)
    return status
  })().catch(error => {
    renderCacheReport({ ...initial, working: false, error: error.message })
    throw error
  }).finally(() => {
    cacheRepair.disabled = false
    cacheRepairRun = null
  })
  return cacheRepairRun
}

cacheRepair.addEventListener('click', () => void checkAndRepairGameCache().catch(() => {}))

async function repairCurrentStage({ activeStageId: id, performanceVersion: version = '' }) {
  const epoch = generation
  const status = await checkAndRepairGameCache()
  if (status.error) throw new Error(status.error)
  if (status.failed.length)
    throw new Error('未能补齐游戏缓存：' + status.failed.join('、'))
  if (epoch !== generation || activeStageId !== id || lastStatus?.performanceVersion !== version)
    return
  if (!await changeStage('stage.mountNative', { id, version })) return
  if (lastStatus?.performanceError || !lastStatus?.nativeTimeline)
    throw new Error(lastStatus?.performanceError || '舞台已重新接入，但演出时间轴仍未就绪。')
}

export function currentStageStatus() { return lastStatus }

function stagePalette(item) {
  const tod = item.timeOfDay || ''
  if (tod.includes('夜')) {
    return {
      live: 'linear-gradient(125deg, #0f172a 0%, #1e3a8a 52%, #6366f1 100%)',
      jacket: 'linear-gradient(135deg, #1d4ed8, #818cf8)',
    }
  }
  if (tod.includes('傍晚') || tod.includes('夕')) {
    return {
      live: 'linear-gradient(125deg, #7c2d12 0%, #ea580c 52%, #fdba74 100%)',
      jacket: 'linear-gradient(135deg, #c2410c, #fb923c)',
    }
  }
  if (item.category === '角色个人曲舞台') {
    return {
      live: 'linear-gradient(125deg, #4c1d95 0%, #9333ea 52%, #f472b6 100%)',
      jacket: 'linear-gradient(135deg, #7e22ce, #ec4899)',
    }
  }
  return {
    live: 'linear-gradient(125deg, #1d4ed8 0%, #3b82f6 48%, #f43f5e 100%)',
    jacket: 'linear-gradient(135deg, #f43f5e, #fb923c)',
  }
}

function updateTopStatus(snapshot, item) {
  const pill = document.getElementById('top-active-pill')
  const text = document.getElementById('top-active-text')
  const navBadge = document.getElementById('nav-console-badge')
  const verEl = document.getElementById('stage-version')
  if (verEl && snapshot?.pluginVersion) {
    const checkBtn = document.getElementById('stage-check-update')
    if (checkBtn) checkBtn.hidden = false
    verEl.textContent = `v${snapshot.pluginVersion}`
    if (latestReleaseInfo) syncUpdateBadge(snapshot.pluginVersion)
  }
  const mounted = snapshot?.mountStatus === 1
  if (pill && text) {
    pill.classList.toggle('idle', !mounted)
    const label = mounted
      ? (item?.musicTitle || item?.displayName || snapshot.activeStageId || '已接入舞台')
      : snapshot?.mountStatus === 2 ? '正在切换舞台…' : '未接入舞台'
    text.textContent = mounted ? `已接入：${label}` : label
  }
  if (navBadge) navBadge.textContent = mounted ? '运行中' : '空闲'
}

function applyMountStatus(snapshot) {
  const vocalChanged = snapshot.performanceSinger !== lastStatus?.performanceSinger ||
    snapshot.performanceVersion !== lastStatus?.performanceVersion
  lastStatus = snapshot
  const previous = activeStageId
  activeStageId = snapshot.sourceKind === 1 && snapshot.mountStatus === 1 ? snapshot.activeStageId : ''
  if (locateActive) locateActive.hidden = !activeStageId
  if (muteSceneBgm && snapshot.muteSceneBgm !== undefined) {
    muteSceneBgm.checked = Boolean(snapshot.muteSceneBgm)
  }
  if (muteSceneBgmRow) {
    muteSceneBgmRow.title = snapshot.sceneBgmTakenOver
      ? '已从其他插件接管场景背景音乐'
      : '默认开启；若检测到其他插件已接管将自动尝试接管'
  }
  const item = stages.find(stage => stage.id === activeStageId)
  updateTopStatus(snapshot, item)
  stageConsole.render(snapshot, item, busy, performanceVersions[activeStageId] ?? [])
  document.dispatchEvent(new CustomEvent('stage-status', { detail: snapshot }))
  if (previous !== activeStageId || (activeStageId && vocalChanged)) renderStages()
}

async function settledStatus(snapshot, showCacheNotice) {
  let timeouts = 0
  while (snapshot.mountStatus === 2) {
    if (!showCacheNotice || snapshot.checkingOctoCache || snapshot.downloadPercent >= 0 ||
        lastStatus?.checkingOctoCache || lastStatus?.downloadPercent >= 0) {
      if (showCacheNotice && !timeouts) renderMountCacheNotice(snapshot)
      applyMountStatus(snapshot)
    } else if (!timeouts && mountNoticePhase) {
      renderMountCacheNotice(snapshot)
    }
    await new Promise(resolve => window.setTimeout(resolve, 300))
    try {
      snapshot = await requestStage('stage.status')
      timeouts = 0
    } catch (error) {
      if (error.code !== 'stage_response_timeout') throw error
      if (++timeouts >= 3) throw new Error('无法读取舞台接入状态。')
      if (showCacheNotice && mountNoticePhase) renderCacheNotice(cacheSummary.textContent, null,
        '游戏暂时未返回进度，正在等待状态更新。', cacheLog.textContent, false)
    }
  }
  return snapshot
}

export async function changeStage(method, params = {}, beforeMount) {
  if (busy) return false
  const unloading = method === 'stage.unmount'
  const showCacheNotice = method === 'stage.mountNative'
  busy = true
  ++generation
  pendingStageId = params.id ?? (unloading ? activeStageId : '')
  libraryFeedback('')
  stageConsole.feedback('')
  if (lastStatus) applyMountStatus(lastStatus)
  renderStages()
  try {
    if (showCacheNotice) {
      if (cacheRepairRun) await cacheRepairRun
      cacheRepair.disabled = true
      mountNoticePhase = ''
      transfer = null
      await Promise.race([
        new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))),
        new Promise(resolve => window.setTimeout(resolve, 50)),
      ])
    }
    if (beforeMount) await beforeMount()
    const result = await settledStatus(await requestStage(method, params), showCacheNotice)
    applyMountStatus(result)
    if (result.mountStatus !== (unloading ? 0 : 1)) {
      throw new Error(unloading ? '卸载未完成，详细原因见 GakuLoader 日志。'
        : '舞台未能显示，详细原因见 GakuLoader 日志。')
    }
    if (showCacheNotice && mountNoticePhase) {
      const status = result.mountOctoRepair
      if (status?.error || status?.failed.length) {
        const summary = status.error || `舞台已接入，另有 ${status.failed.length} 项缓存补齐失败。`
        renderCacheNotice(summary, null, '', cacheFileList(status.missing, status), false)
      } else {
        cacheNotification.hidden = true
      }
    }
    showStagePage(unloading ? 'library' : 'console')
    return true
  } catch (error) {
    if (showCacheNotice) {
      cacheNotification.hidden = false
      renderCacheNotice(error.message, null, '', cacheLog.textContent, false)
    } else {
      libraryFeedback(error.message)
      stageConsole.feedback(error.message)
    }
    return false
  } finally {
    busy = false
    if (showCacheNotice) cacheRepair.disabled = Boolean(cacheRepairRun)
    pendingStageId = ''
    if (lastStatus) applyMountStatus(lastStatus)
    renderStages()
    refreshMountedCard()
  }
}

function refreshMountedCard() {
  if (!webview || busy || statusPending) return
  statusPending = true
  const epoch = generation
  requestStage('stage.status').then(snapshot => {
    if (epoch === generation && !busy) applyMountStatus(snapshot)
  }).catch(() => {}).finally(() => { statusPending = false })
}

async function downloadStage(item) {
  if (download?.status === 'working') return
  download = { id: item.id, status: 'working', done: 0, total: 0 }
  renderStages()
  try {
    download = await requestStage('stage.native.download', { id: item.id })
    while (download.status === 'working') {
      renderStages()
      await new Promise(resolve => window.setTimeout(resolve, 500))
      download = await requestStage('stage.native.downloadStatus')
    }
    if (download.status !== 'ready') throw new Error(download.message || '舞台下载失败。')
    if (!available) available = new Set()
    available.add(item.id)
    libraryFeedback(`${item.displayName}已下载，可以接入当前摄影。`)
  } catch (error) {
    libraryFeedback(error.message)
  } finally {
    download = null
    renderStages()
  }
}

function applyCardCovers(item, ch, backdrop, jacket, palette, primaryTitle, sharedJacket = false) {
  backdrop.style.backgroundImage = ch
    ? `url('./covers/${item.id}_${ch}_live.webp'), url('./covers/${item.id}_live.webp'), ${palette.live}`
    : `url('./covers/${item.id}_live.webp'), ${palette.live}`

  jacket.replaceChildren(document.createTextNode(primaryTitle.slice(0, 4)))
  if (item.musicId) {
    const img = document.createElement('img')
    img.alt = primaryTitle
    img.loading = 'lazy'
    if (ch && !sharedJacket) {
      img.src = `./covers/${item.id}_${ch}_jacket.webp`
      img.onerror = () => {
        img.onerror = () => img.remove()
        img.src = `./covers/${item.id}_jacket.webp`
      }
    } else {
      img.src = `./covers/${item.id}_jacket.webp`
      img.onerror = () => img.remove()
    }
    jacket.append(img)
  }
}

function renderStages() {
  const needle = search.value.trim().toLowerCase()
  const filtered = stages.filter(item =>
    (category === 'ALL' || item.category === category) &&
    [item.displayName, item.id, item.association, item.musicTitle, item.musicId].some(value => value?.toLowerCase().includes(needle)),
  )
  const mounted = stages.find(item => item.id === activeStageId)
  if (mounted && !filtered.includes(mounted)) filtered.unshift(mounted)
  const scroll = list.scrollTop
  list.replaceChildren()
  for (const item of filtered) {
    const isMounted = item.id === activeStageId
    const isPending = item.id === pendingStageId
    const prepared = available?.has(item.id) ?? false
    const progress = download?.id === item.id && download.status === 'working' ? download : null
    const palette = stagePalette(item)
    const primaryTitle = item.musicTitle || item.displayName
    const subTitle = item.musicTitle ? item.displayName : (item.association || '通用/活动舞台')

    const card = document.createElement('article')
    card.className = isMounted ? 'stage-item active' : 'stage-item'

    const versions = performanceVersions[item.id] ?? []
    const wantedVersion = isMounted ? lastStatus?.performanceVersion : selectedVersions.get(item.id)
    const activeVersion = versions.some(v => v.id === wantedVersion) ? wantedVersion : (versions[0]?.id ?? '')

    // 16:9 Live Backdrop + Square Music Jacket Overlay
    const hero = document.createElement('div')
    hero.className = 'cover-hero'
    const backdrop = document.createElement('div')
    backdrop.className = 'cover-backdrop'
    const scrim = document.createElement('div')
    scrim.className = 'cover-scrim'

    const badges = document.createElement('div')
    badges.className = 'cover-badges'
    const todBadge = document.createElement('span')
    todBadge.className = 'mini-tag'
    todBadge.textContent = item.timeOfDay || '舞台'
    const stateBadge = document.createElement('span')
    stateBadge.className = isMounted ? 'mini-tag mounted' : prepared ? 'mini-tag ready' : 'mini-tag'
    stateBadge.textContent = item.referenceOnly ? '待核对版本' : isMounted ? '已接入' : prepared ? '已就绪' : !available ? (availabilityError ? '状态未确认' : '读取中') : '需下载'
    badges.append(todBadge, stateBadge)

    const fg = document.createElement('div')
    fg.className = 'cover-fg'
    const jacket = document.createElement('div')
    jacket.className = item.musicId ? 'jacket-thumb' : 'jacket-thumb fallback'
    jacket.style.background = palette.jacket
    const coverCharacter = vocalCoverCharacter(activeVersion, isMounted ? lastStatus?.performanceSinger : '')
    const coverOptions = item.coverOptions ?? []
    const renderCover = () => {
      const cover = coverOptions.length > 1 ? (selectedCovers.get(item.id) ?? '') : coverCharacter
      applyCardCovers(item, cover, backdrop, jacket, palette, primaryTitle, coverOptions.length > 1)
    }
    renderCover()

    const titles = document.createElement('div')
    titles.className = 'cover-titles'
    const title = document.createElement('h3')
    title.className = 'stage-title'
    title.textContent = primaryTitle
    const sub = document.createElement('p')
    sub.className = 'stage-sub'
    sub.textContent = subTitle
    titles.append(title, sub)
    fg.append(jacket, titles)
    hero.append(backdrop, scrim, badges, fg)

    const body = document.createElement('div')
    body.className = 'card-body'
    const key = document.createElement('p')
    key.className = 'stage-id'
    key.textContent = item.id

    let versionPicker
    if (versions.length > 1) {
      versionPicker = document.createElement('label')
      versionPicker.className = 'stage-option'
      const select = document.createElement('select')
      for (const version of versions) {
        const label = version.id === '' ? '自动匹配人物音源' : version.label
        select.add(new Option(label, version.id))
      }
      select.value = activeVersion
      select.disabled = busy || isMounted
      select.addEventListener('change', () => {
        selectedVersions.set(item.id, select.value)
        applyCardCovers(item, vocalCoverCharacter(select.value), backdrop, jacket, palette, primaryTitle)
      })
      versionPicker.append('演出音源', select)
    }

    const button = document.createElement('button')
    button.type = 'button'
    button.className = isMounted ? 'btn btn-mount mounted' : 'btn btn-mount'
    button.textContent = isPending ? (isMounted ? '正在卸载…' : '正在接入…')
      : isMounted ? '卸载并还原原背景'
      : progress
      ? (progress.total ? `正在准备 ${progress.done}/${progress.total}` : '正在准备…')
      : available ? (prepared ? '接入当前摄影' : '下载舞台')
      : availabilityError ? '重新读取' : '读取本地状态…'
    button.disabled = busy || !webview || !isMounted && ((!available && !availabilityError) || Boolean(progress) || (!prepared && Boolean(download)))
    button.addEventListener('click', () => {
      if (isMounted) void changeStage('stage.unmount')
      else if (!available) loadAvailability()
      else if (prepared) void changeStage('stage.mountNative', { id: item.id, version: versionPicker?.querySelector('select').value ?? versions[0]?.id ?? '' })
      else void downloadStage(item)
    })

    body.append(key)
    if (versionPicker) body.append(versionPicker)
    if (coverOptions.length > 1) {
      const picker = document.createElement('label')
      picker.className = 'stage-option'
      const select = document.createElement('select')
      for (const cover of coverOptions) select.add(new Option(cover.label, cover.id))
      select.value = selectedCovers.get(item.id) ?? ''
      select.addEventListener('change', () => {
        selectedCovers.set(item.id, select.value)
        renderCover()
      })
      picker.append('封面', select)
      body.append(picker)
    }
    if (!item.referenceOnly) body.append(button)
    card.append(hero, body)
    list.append(card)
  }
  enhanceSelects(list)
  list.scrollTop = scroll
}

const stagePageKey = 'gakustage.activePage'

export function showStagePage(page) {
  const tabs = Array.from(document.querySelectorAll('[data-page]'))
  if (!tabs.some(tab => tab.dataset.page === page)) return
  for (const tab of tabs) {
    const selected = tab.dataset.page === page
    tab.classList.toggle('active', selected)
    if (selected) tab.setAttribute('aria-current', 'page')
    else tab.removeAttribute('aria-current')
    document.getElementById(`${tab.dataset.page}-page`).hidden = !selected
  }
  try { window.sessionStorage.setItem(stagePageKey, page) } catch {}
  window.scrollTo({ top: 0, behavior: 'instant' })
}

try {
  const previousPage = window.sessionStorage.getItem(stagePageKey)
  if (previousPage) showStagePage(previousPage)
} catch {}

document.querySelectorAll('[data-page]').forEach(tab => {
  tab.addEventListener('click', () => showStagePage(tab.dataset.page))
})
document.getElementById('top-active-pill')?.addEventListener('click', () => showStagePage('console'))
document.getElementById('page-reload')?.addEventListener('click', () => window.location.reload())

document.querySelectorAll('[data-library]').forEach(tab => {
  tab.addEventListener('click', () => {
    for (const current of document.querySelectorAll('[data-library]')) {
      const selected = current === tab
      current.classList.toggle('active', selected)
      current.setAttribute('aria-pressed', String(selected))
      document.getElementById(`${current.dataset.library}-page`).hidden = !selected
    }
    if (tab.dataset.library === 'internal') loadAvailability()
  })
})
if (webview) document.getElementById('host-badge').hidden = true
search.addEventListener('input', renderStages)
showAssetId?.addEventListener('change', () => {
  list.classList.toggle('show-asset-ids', showAssetId.checked)
})
locateActive?.addEventListener('click', () => {
  const card = list.querySelector('.stage-item.active')
  if (!card) return
  card.scrollIntoView({ behavior: 'smooth', block: 'center' })
  card.classList.remove('locate-pulse')
  void card.offsetWidth
  card.classList.add('locate-pulse')
})
muteSceneBgm?.addEventListener('change', () => {
  if (!webview) return
  const enabled = muteSceneBgm.checked
  requestStage('stage.console.settings', { key: 'muteSceneBgm', value: enabled })
    .then(next => applyMountStatus(next))
    .catch(error => {
      muteSceneBgm.checked = !enabled
      libraryFeedback(error.message)
    })
})
document.getElementById('category-tabs').addEventListener('click', event => {
  const button = event.target.closest('[data-category]')
  if (!button) return
  category = button.dataset.category
  for (const filter of document.querySelectorAll('[data-category]')) filter.classList.toggle('active', filter === button)
  renderStages()
})
fetch('./native_performance_versions.json').then(response => response.ok ? response.json() : {})
  .then(versions => {
    performanceVersions = versions
    if (lastStatus) applyMountStatus(lastStatus)
    renderStages()
  }).catch(() => {})
fetch('./native_live_stages.json').then(response => {
  if (!response.ok) throw new Error('无法读取内部舞台目录。')
  return response.json()
}).then(data => {
  stages = data.stages
  const navLibBadge = document.getElementById('nav-lib-badge')
  if (navLibBadge) navLibBadge.textContent = String(stages.length)
  if (lastStatus) applyMountStatus(lastStatus)
  for (const [id, name] of Object.entries({
    'cnt-all': 'ALL',
    'cnt-all-live': '全员 Live 舞台',
    'cnt-solo': '角色个人曲舞台',
    'cnt-unit': '组合曲舞台',
    'cnt-standalone': '独立舞台',
    'cnt-ending': '结局舞台',
  })) {
    document.getElementById(id).textContent = String(name === 'ALL' ? stages.length : stages.filter(item => item.category === name).length)
  }
  renderStages()
}).catch(error => { libraryFeedback(error.message) })

function loadAvailability() {
  if (!webview || availabilityRequest) return
  availabilityError = false
  availabilityRequest = (async () => {
    const timeouts = [1200, 2500, 5000]
    for (const [attempt, timeout] of timeouts.entries()) {
      try {
        const result = await requestStage('stage.native.available', {}, timeout)
        if (!Array.isArray(result.ids)) throw new Error('无法读取已安装舞台')
        available = new Set(result.ids)
        libraryFeedback('')
        return
      } catch (error) {
        if (attempt === timeouts.length - 1) {
          availabilityError = true
          libraryFeedback(error.message.replace(/[。.!！]+$/, '') + '。可以点击重新读取。')
          return
        }
        await new Promise(resolve => window.setTimeout(resolve, 250))
      }
    }
  })().finally(() => {
    availabilityRequest = null
    renderStages()
  })
  renderStages()
}

attachFreeCamera(webview ? requestStage : null)

let latestReleaseInfo = null

function parseSemver(tag) {
  return String(tag || '').replace(/^v/i, '').split('.').map(n => Number.parseInt(n, 10) || 0)
}

function isNewerVersion(latest, current) {
  const a = parseSemver(latest)
  const b = parseSemver(current)
  const len = Math.max(a.length, b.length)
  for (let i = 0; i < len; ++i) {
    if ((a[i] || 0) !== (b[i] || 0)) return (a[i] || 0) > (b[i] || 0)
  }
  return false
}

function syncUpdateBadge(currentVer) {
  const badge = document.getElementById('stage-update-badge')
  const checkBtn = document.getElementById('stage-check-update')
  if (!badge || !latestReleaseInfo) return
  if (isNewerVersion(latestReleaseInfo.tag, currentVer)) {
    badge.textContent = `发现新版本 ${latestReleaseInfo.tag} ↗`
    badge.href = latestReleaseInfo.url || 'https://github.com/54yq/GakuStage/releases/latest'
    badge.hidden = false
    if (checkBtn) checkBtn.hidden = true
  } else {
    badge.hidden = true
    if (checkBtn) checkBtn.hidden = false
  }
}

let checkResetTimer = 0
async function checkLatestRelease(manual = false) {
  const checkBtn = document.getElementById('stage-check-update')
  if (manual && checkBtn) {
    window.clearTimeout(checkResetTimer)
    checkBtn.disabled = true
    checkBtn.textContent = '检查中…'
  }
  try {
    const controller = new AbortController()
    const timer = window.setTimeout(() => controller.abort(), 6000)
    const res = await fetch('https://api.github.com/repos/54yq/GakuStage/releases/latest', {
      headers: { Accept: 'application/vnd.github+json' },
      signal: controller.signal,
    })
    window.clearTimeout(timer)
    if (!res.ok) throw new Error(`HTTP ${res.status}`)
    const data = await res.json()
    if (!data?.tag_name) throw new Error('no tag')
    latestReleaseInfo = { tag: data.tag_name, url: data.html_url }
    const currentVer = lastStatus?.pluginVersion
    if (!currentVer) return
    syncUpdateBadge(currentVer)
    if (manual && checkBtn && !isNewerVersion(data.tag_name, currentVer)) {
      checkBtn.disabled = false
      checkBtn.textContent = '已是最新'
      checkResetTimer = window.setTimeout(() => { checkBtn.textContent = '检查更新' }, 3000)
    }
  } catch {
    if (manual && checkBtn) {
      checkBtn.disabled = false
      checkBtn.textContent = '检查失败'
      checkResetTimer = window.setTimeout(() => { checkBtn.textContent = '检查更新' }, 3000)
    }
  }
}

document.getElementById('stage-check-update')?.addEventListener('click', () => void checkLatestRelease(true))
void checkLatestRelease(false)

if (webview) {
  loadAvailability()
  refreshMountedCard()
  window.setInterval(refreshMountedCard, 300)
}
