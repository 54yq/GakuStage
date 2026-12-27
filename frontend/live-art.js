const generic = new Map()
const updates = new Map()
const additions = new Map()
let requested = {}
let catalog

export function coverUrl(key, extension = 'webp') {
  return updates.get(key) || './covers/'+key+'.'+extension
}

// Only promote a fully decoded image. Keep both the packaged fallback and
// the user's choice of generic art intact during asynchronous updates.
export function syncCovers(next, stages, refresh) {
  if (!next || !stages.length || (stages === catalog && JSON.stringify(next) === JSON.stringify(requested))) return
  catalog = stages
  requested = next
  for (const key of updates.keys()) if (!(key in next)) {
    updates.delete(key)
    const added = additions.get(key)
    if (added) {
      added.item.art = added.item.art.filter(name => name !== added.art)
      additions.delete(key)
    }
    refresh()
  }
  for (const [key, hash] of Object.entries(next)) {
    if (!/^[0-9a-f]{32}$/.test(hash) || !/^[a-z0-9_-]+$/.test(key)) continue
    const url = './covers/octo-'+hash+'.png'
    if (updates.get(key) === url) continue
    const image = new Image()
    image.onload = () => {
      if (requested[key] !== hash || catalog !== stages) return
      updates.set(key,url)
      const item = stages.find(x => key.startsWith(x.id+'_'))
      if (item) {
        const art = key.slice(item.id.length+1)
        item.art ??= []
        if (!item.art.includes(art)) {
          item.art = [...item.art,art]
          additions.set(key,{item,art})
        }
      }
      refresh()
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
  return {url:key ? coverUrl(id+'_'+key) : '', alternate, common}
}

export function toggleLiveArt(id, singer) {
  if (generic.get(id) === singer) generic.delete(id)
  else generic.set(id, singer)
}

export function resetLiveArt(id) {
  generic.delete(id)
}
