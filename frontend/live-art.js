const generic = new Map()
const ready = new Map()
const pending = new Map()
let revision
let indexed = false
let flushTimer
const storageKey = 'stage.coverIndex.v1'
const validKey = /^[a-z0-9_-]{1,119}$/
const validDigest = /^[0-9a-f]{32}$/
const localUrl = hash => './covers/octo-'+hash+'.png'

export function needCoverIndex() { return !indexed }

// Remember only content IDs, never image bytes or arbitrary URLs.
function saveIndex() {
  clearTimeout(flushTimer)
  flushTimer = undefined
  if (!revision) return
  try {
    const entries = Object.fromEntries([...ready].map(([key,url])=>[key,url.slice(-36,-4)]))
    localStorage.setItem(storageKey, JSON.stringify({revision,entries}))
  } catch {} // Storage may be disabled in WebView.
}

function remember() {
  if (revision && !flushTimer) flushTimer = setTimeout(saveIndex, 200)
}

function restore(entries) {
  for (const [key,hash] of Object.entries(entries || {})) {
    if (validKey.test(key) && typeof hash==='string' && validDigest.test(hash))
      ready.set(key,localUrl(hash))
  }
}

// A cached mapping can paint the first catalog render, even when stage.status
// is stalled. The first authoritative revision supersedes this preview.
function preview(saved) {
  if (!/^[1-9][0-9]{0,9}-[1-9][0-9]{0,9}$/.test(saved?.revision) ||
      (revision && saved.revision !== revision) || indexed) return
  revision = saved.revision
  for (const [key,hash] of Object.entries(saved.entries || {})) {
    if (!ready.has(key) && validKey.test(key) && typeof hash==='string' && validDigest.test(hash))
      ready.set(key,localUrl(hash))
  }
}

if (typeof window !== 'undefined') {
  try { preview(JSON.parse(localStorage.getItem(storageKey))) } catch {}
  window.addEventListener('pagehide', () => { if (flushTimer) saveIndex() })
  // WebView storage may be empty after changing the panel origin.
  if (window.chrome?.webview) {
    fetch('./stage-cover-index.json', {cache:'no-store'}).then(r=>r.ok?r.json():null)
      .then(cached=>{ if (cached) { preview(cached); paintCached() } }).catch(()=>{})
  }
}

function paintCached() {
  for (const img of document.querySelectorAll('img[data-cover-key]')) {
    const url = ready.get(img.dataset.coverKey)
    if (url) {
      if (img.getAttribute('src')!==url) img.src=url
      img.style.opacity=''
    } else {
      img.style.opacity='0'
      img.removeAttribute('src')
    }
  }
}

// A user may clear the disk cache while the panel is closed.
if (typeof document!=='undefined') document.addEventListener('error', event => {
  const img=event.target, key=img.dataset?.coverKey
  if (!key || !ready.has(key) || img.getAttribute('src')!==ready.get(key)) return
  ready.delete(key)
  img.style.opacity='0'
  img.removeAttribute('src')
  remember()
},true)

export function coverSrc(key) {
  return key?.startsWith('data:image/') ? key : ready.get(key) || ''
}

// Only send logical keys. The runtime owns the allowlist and all disk paths.
export function pageCovers() {
  if (document.hidden) return []
  const dialog = document.querySelector('dialog.stageDetails[open]')
  const focus = new Set(), visible = new Set(), rest = new Set()
  for (const node of document.querySelectorAll('[data-cover-key]')) {
    const key = node.dataset.coverKey
    if (!key || ready.has(key) || pending.has(key) || !/^[a-z0-9_-]+$/.test(key)) continue
    const rect = node.getBoundingClientRect()
    if (!rect.width || !rect.height) continue
    if (dialog?.contains(node)) focus.add(key)
    else if (rect.bottom>0 && rect.top<innerHeight && rect.right>0 && rect.left<innerWidth)
      visible.add(key)
    else if (node.closest('#cards')) rest.add(key)
  }
  // Match the native queue limit. Completed keys leave room for later cards.
  return [...new Set([...focus,...visible,...rest])].slice(0,160)
}

export function syncCovers(next, stages, refresh, version, index) {
  const current = version && version.database+'-'+version.revision
  let repaint=false
  if (current && revision !== current) {
    clearTimeout(flushTimer)
    flushTimer=undefined
    revision = current
    indexed=false
    ready.clear()
    pending.clear()
    // Do not carry entries from a previous database into a new revision.
    remember()
    repaint=true
  }
  if (current && index && !indexed) {
    restore(index)
    indexed=true
    repaint=true
    saveIndex()
  }
  if (repaint) paintCached()
  if (!next || !stages.length) return
  for (const [key, hash] of Object.entries(next)) {
    if (!/^[a-z0-9_-]+$/.test(key)) continue
    if (hash === 'available') {
      const item = stages.find(x => key.startsWith(x.id+'_'))
      if (item) {
        const art = key.slice(item.id.length+1)
        if (!item.art?.includes(art)) {
          item.art = [...(item.art || []),art]
          refresh()
        }
      }
      continue
    }
    if (!/^[0-9a-f]{32}$/.test(hash)) continue
    const url = localUrl(hash)
    if (ready.get(key) === url || pending.get(key)?.url === url) continue
    const image = new Image()
    pending.set(key,{url,image})
    image.onload = () => {
      if (pending.get(key)?.image !== image) return
      pending.delete(key)
      ready.set(key,url)
      remember()
      // Do not rebuild the grid on each download or disturb an open detail dialog.
      for (const img of document.querySelectorAll('img[data-cover-key="'+key+'"]')) {
        img.src = url
        img.style.opacity = ''
      }
    }
    image.onerror = () => {
      setTimeout(()=>{if(pending.get(key)?.image===image)pending.delete(key)},5000)
    }
    image.src = url
  }
}

export function liveArt(item, singer, kind = 'live') {
  const {id, art = []} = item
  const personal = singer && (art.includes(singer+'_'+kind) ? kind :
    art.includes(singer+'_live') ? 'live' : '')
  const standard = art.includes(kind) ? kind : art.includes('live') ? 'live' : ''
  const alternate = Boolean(personal && standard)
  const common = alternate && generic.get(id) === singer
  const key = personal && !common ? singer+'_'+personal : standard
  return {key:key ? id+'_'+key : '', alternate, common}
}

export function toggleLiveArt(id, singer) {
  if (generic.get(id) === singer) generic.delete(id)
  else generic.set(id, singer)
}

export function resetLiveArt(id) {
  generic.delete(id)
}
