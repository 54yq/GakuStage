export const stageCharacters = {
  hski: '花海咲季', ttmr: '月村手毬', fktn: '藤田琴音', amao: '有村麻央',
  kcna: '仓本千奈', kllj: '葛城莉莉娅', ssmk: '紫云清夏', shro: '筱泽广',
  hume: '花海佑芽', jsna: '十王星南', hmsz: '秦谷美铃', atbm: '雨夜燕',
  hrnm: '姬崎莉波', hkne: '冰渡香名江', krnh: '贺阳燐羽', nasr: '根绪亚纱里',
}

export function characterName(label) {
  const code = label.match(/(?:^|[^a-z0-9])chr_([a-z]{4})(?![a-z])/i)?.[1]
    ?? label.match(/^([a-z]{4})(?=$|[-_ .(])/i)?.[1]
  return stageCharacters[code?.toLowerCase()] || ''
}

// Keep user-given names, never use a model path or a Unity component as a fallback.
function readableName(text) {
  if (!text || /[\\/|_]|\.\w+$|^[-\d]+$|\b(?:CampusActorController|GakuActors)\b/i.test(text)) return ''
  return text
}

export function performerName(label) {
  const raw = (label ?? '').trim()
  // Actors appends a signed Unity instance ID. Keep separators inside the model name.
  const external = /^External_([^/\\\r\n]+)_-?\d+$/.exec(raw)
  if (external) return external[1].trim()
  const head = raw.split('|', 1)[0].trim()
  return characterName(head) || (/\p{Script=Han}/u.test(head) && readableName(head)) || ''
}

export function performerOptions(performers) {
  const counts = new Map()
  const people = performers.map(({ id, label = '' }) => {
    // GakuActors labels identify the face. The costume can belong to someone else.
    const [, ...fields] = (label ?? '').split('|').map(part => part.trim())
    const preset = readableName(fields.find(field => field.startsWith('preset:'))?.slice(7).trim())
    const name = performerName(label) || preset || '摄影角色'
    counts.set(name, (counts.get(name) || 0) + 1)
    return { id, name, preset }
  })
  const labels = people.map(({ name, preset }) => {
    if (counts.get(name) === 1 || !preset || preset === name) return name
    return preset.startsWith(name + ' · ') ? preset : name + ' · ' + preset
  })
  const reserved = new Set()
  const numbered = new Map([['摄影角色', 0]])
  for (const label of labels) {
    if (reserved.has(label)) numbered.set(label, 0)
    reserved.add(label)
  }
  return people.map(({ id }, index) => {
    const base = labels[index]
    if (!numbered.has(base)) return { id, label: base }
    let n = numbered.get(base) + 1
    while (reserved.has(base + ' ' + n)) n++
    numbered.set(base, n)
    return { id, label: base + ' ' + n }
  })
}

export function faceName(code, index) {
  if (code === 'cmmn') return '共用表情'
  return characterName(code) || (index >= 0 ? '表情方案 ' + (index + 1) : '当前表情')
}
