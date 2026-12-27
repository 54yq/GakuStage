import { createRequire } from 'node:module'
import { fileURLToPath, pathToFileURL } from 'node:url'
import path from 'node:path'
import { stageCharacters } from '../frontend/stage-characters.js'

const stage = fileURLToPath(new URL('../', import.meta.url))
const args = process.argv.slice(2).filter(arg => arg !== '--skip-covers')
const outDir = path.resolve(args[0] || path.join(stage, 'build/panel/GakuStage.UI'))
const trackDirs = [path.join(stage, 'data/native-track-catalogs')]
if (args[1]) trackDirs.push(path.resolve(args[1]))
const require = createRequire(path.join(stage, 'package.json'))
const { build } = await import(pathToFileURL(require.resolve('vite')).href)
const { default: react } = await import(pathToFileURL(require.resolve('@vitejs/plugin-react')).href)
await build({
  configFile: false,
  root: path.join(stage, 'frontend'),
  base: './',
  plugins: [react()],
  build: { outDir, emptyOutDir: true, target: 'chrome110' },
})
const { copyFile, readdir } = await import('node:fs/promises')
await copyFile(path.join(stage, 'frontend/version.txt'), path.join(outDir, 'version.txt'))
await copyFile(
  path.join(stage, 'frontend/native_live_stages.json'),
  path.join(outDir, 'native_live_stages.json'),
)
await copyFile(
  path.join(stage, 'frontend/lyrics_zh.json'),
  path.join(outDir, 'lyrics_zh.json'),
).catch(error => { if (error.code !== 'ENOENT') throw error })
await copyFile(path.join(stage, 'include/GakuMotion-LICENSE.txt'), path.join(outDir, 'GakuMotion-LICENSE.txt'))

const { readFile, writeFile } = await import('node:fs/promises')
const catalogFile = path.join(outDir,'native_live_stages.json')
const catalog = JSON.parse(await readFile(catalogFile))
catalog.endings = JSON.parse(await readFile(path.join(stage,'data/ending-cards.json')))
catalog.coverSingers = Object.keys(stageCharacters)
catalog.defaultCoverSingers = Object.fromEntries(catalog.stages.flatMap(s => {
  const label = s.coverOptions?.find(option => !option.id)?.label
  const singer = catalog.coverSingers.find(code => stageCharacters[code] === label)
  return singer ? [[s.id,singer]] : []
}))
catalog.coverSources = JSON.parse(await readFile(path.join(stage,'data/cover-sources.json')))
const art = JSON.parse(await readFile(path.join(stage,'frontend/stage-art.json')))
const required = new Set(Object.entries(art).flatMap(([id,s])=>(s.art||[]).map(k=>id+'_'+k)))
for (const card of catalog.endings) for (const v of card.endingChoices) required.add(v.thumbnailAssetId)
for (const key of required) {
  if (!/^img_general_(music_jacket_|live_music-)[a-z0-9_-]+$/.test(catalog.coverSources[key]||''))
    throw new Error('Missing Octo cover source: '+key)
}
if (required.size !== Object.keys(catalog.coverSources).length) throw new Error('Unused cover mappings')
const songIds = new Set(catalog.stages.map(s=>s.id))
for(const {endingChoices} of catalog.endings)for(const choice of endingChoices){
  if(!songIds.has(choice.artId))throw new Error('Missing Live for '+choice.version)
}
await writeFile(catalogFile,JSON.stringify(catalog,null,2))
await copyFile(path.join(stage,'data/ending-tracks.bin'),path.join(outDir,'ending-tracks.bin'))
const { gzipSync, gunzipSync } = await import('node:zlib')
const { createHash } = await import('node:crypto')
const tracks = new Map()
const headerSize = 16384
function addTrack(id, raw) {
  const doc = JSON.parse(raw)
  if (!/^env_3d_live_[a-z0-9_-]+$/.test(id) || doc.version !== 1 || doc.stage !== id || !Array.isArray(doc.tracks))
    throw new Error('Bad track catalog: ' + id)
  tracks.set(id, raw)
}
for (const trackDir of trackDirs) {
  const files = await readdir(trackDir).catch(error => {
    if (trackDir === trackDirs[0] && error.code === 'ENOENT') return []
    throw error
  })
  if (files.includes('tracks.bin')) {
    const data = await readFile(path.join(trackDir,'tracks.bin'))
    const index = JSON.parse(data.subarray(0,headerSize))
    if (index.version !== 1) throw new Error('Invalid track library')
    for (const [id,[start,len,sha]] of Object.entries(index.entries)) {
      const raw = gunzipSync(data.subarray(start,start+len))
      if (createHash('sha256').update(raw).digest('hex') !== sha) throw new Error(id)
      addTrack(id,raw)
    }
  }
  for (const file of files) {
    if (/^env_3d_live_[a-z0-9_-]+\.tracks\.json$/.test(file))
      addTrack(file.slice(0,-12),await readFile(path.join(trackDir,file)))
  }
  if (files.includes('native_performance_versions.json'))
    await copyFile(path.join(trackDir,'native_performance_versions.json'),path.join(outDir,'native_performance_versions.json'))
}
if (tracks.size) {
  const entries = {}
  const blocks = []
  let position = headerSize
  for (const id of [...tracks.keys()].sort()) {
    const raw = tracks.get(id)
    const block = gzipSync(raw,{level:9})
    entries[id]=[position,block.length,createHash('sha256').update(raw).digest('hex')]
    position+=block.length
    blocks.push(block)
  }
  const metadata=Buffer.from(JSON.stringify({version:1,entries}))
  if (metadata.length>headerSize) throw new Error('Track header overflow')
  const header=Buffer.alloc(headerSize,32)
  metadata.copy(header)
  await writeFile(path.join(outDir,'tracks.bin'),Buffer.concat([header,...blocks]))
  console.log('Packed tracks',tracks.size,position)
}
