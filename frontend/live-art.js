const generic = new Map()

export function liveArt(item, singer, kind = 'live') {
  const {id, art = []} = item
  const personal = singer && (art.includes(singer+'_'+kind) ? kind :
    art.includes(singer+'_live') ? 'live' : '')
  const standard = art.includes(kind) ? kind : art.includes('live') ? 'live' : ''
  const alternate = Boolean(personal && standard)
  const common = alternate && generic.get(id) === singer
  const key = personal && !common ? singer+'_'+personal : standard
  return {url:key ? './covers/'+id+'_'+key+'.webp' : '', alternate, common}
}

export function toggleLiveArt(id, singer) {
  if (generic.get(id) === singer) generic.delete(id)
  else generic.set(id, singer)
}

export function resetLiveArt(id) {
  generic.delete(id)
}
