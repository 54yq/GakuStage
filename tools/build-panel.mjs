import { createRequire } from 'node:module'
import { fileURLToPath, pathToFileURL } from 'node:url'
import path from 'node:path'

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
const { copyFile, cp, readdir } = await import('node:fs/promises')
await copyFile(
  path.join(stage, 'frontend/native_live_stages.json'),
  path.join(outDir, 'native_live_stages.json'),
)
await copyFile(
  path.join(stage, 'frontend/lyrics_zh.json'),
  path.join(outDir, 'lyrics_zh.json'),
).catch(error => { if (error.code !== 'ENOENT') throw error })
await copyFile(path.join(stage, 'include/GakuMotion-LICENSE.txt'), path.join(outDir, 'GakuMotion-LICENSE.txt'))
if (!process.argv.includes('--skip-covers')) await cp(path.join(stage, 'frontend/covers'), path.join(outDir, 'covers'), { recursive: true }).catch(error => {
  if (error.code !== 'ENOENT') throw error
})

for (const trackDir of trackDirs) {
  const trackFiles = await readdir(trackDir).catch(error => {
    if (trackDir === trackDirs[0] && error.code === 'ENOENT') return []
    throw error
  })
  for (const file of trackFiles) {
    if (/^env_3d_live_[a-z0-9-]+\.tracks\.json$/.test(file)) {
      await copyFile(path.join(trackDir, file), path.join(outDir, file))
    }
  }
}
