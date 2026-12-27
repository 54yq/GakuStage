const generic = new Map()
const ready = new Map()
const pending = new Map()
let revision

export function coverSrc(key) {
  return key?.startsWith('data:image/') ? key : ready.get(key) || ''
}

// Only send logical keys. The runtime owns the allowlist and all disk paths.
export function visibleCovers() {
  if (document.hidden) return []
  const dialog = document.querySelector('dialog.stageDetails[open]')
  const keys = new Set()
  for (const node of (dialog || document).querySelectorAll('[data-cover-key]')) {
    const key = node.dataset.coverKey
    if (!key || !/^[a-z0-9_-]+$/.test(key)) continue
    const rect = node.getBoundingClientRect()
    if (rect.width && rect.height && rect.bottom>0 && rect.top<innerHeight &&
        rect.right>0 && rect.left<innerWidth) keys.add(key)
  }
  return [...keys]
}

export function syncCovers(next, stages, refresh, version) {
  if (!next || !stages.length) return
  const current = version && version.database+'-'+version.revision
  if (current && revision !== current) {
    revision = current
    pending.clear()
  }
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
    const url = './covers/octo-'+hash+'.png'
    if (ready.get(key) === url || pending.get(key)?.url === url) continue
    const image = new Image()
    pending.set(key,{url,image})
    image.onload = () => {
      if (pending.get(key)?.image !== image) return
      pending.delete(key)
      ready.set(key,url)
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
